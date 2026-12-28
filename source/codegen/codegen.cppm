module;

#include <xiao-frontend/builder.hpp>
#include <xiao-object/module.hpp>
#include <xiao/ir/builder.hpp>
#include <xiao/ir/module.hpp>
#include <xiao/isa/host.hpp>

export module taihu.codegen;
import std;
import taihu.ast;

export namespace taihu::codegen
{
    enum class OptLevel : std::uint8_t
    {
        O0,
        O1
    };

    [[nodiscard]] std::expected< void, std::string > write_object( const ast::ASTCtx& ctx, std::span< const ast::FunctionDecl > functions,
                                                                   const std::filesystem::path& path, OptLevel level );
    [[nodiscard]] std::string dump_ir( const ast::ASTCtx& ctx, std::span< const ast::FunctionDecl > functions, OptLevel level );
}

namespace taihu::codegen
{
    using namespace xiao::ir;
    using namespace xiao::object;

    class FunctionLowering
    {
    public:
        FunctionLowering( const ast::ASTCtx& ctx, IRBuilder& ir ) : m_ctx { ctx }, m_ir { ir }, m_builder { ir } { }

        void function( const ast::FunctionDecl& function )
        {
            m_builder.switch_to_block( m_builder.add_block() );
            body( function );
            m_builder.seal_all_blocks();
        }

    private:
        const ast::ASTCtx&              m_ctx;
        IRBuilder&                      m_ir;
        xiao::frontend::FunctionBuilder m_builder;

        void body( const ast::FunctionDecl& function )
        {
            for ( const auto* stmt : function.body )
                if ( const auto* ret = ast::dyn_cast< ast::ReturnStmt >( stmt ) )
                {
                    m_ir.ret( expr( ret->get_value() ) );
                    return;
                }

            m_ir.ret( m_ir.i32const( 0 ) );
        }

        [[nodiscard]] Type type( const ast::QualType type ) const
        {
            switch ( m_ctx.get_type_size( type ) )
            {
                case 8: return Type::i8;
                case 16: return Type::i16;
                case 32: return Type::i32;
                default: return Type::i64;
            }
        }

        ValueRef expr( const ast::Expr* expr )
        {
            if ( const auto* literal = ast::dyn_cast< ast::IntegerLiteral >( expr ) )
                return m_ir.iconst( type( literal->get_type() ), literal->get_value() );
            if ( const auto* cast = ast::dyn_cast< ast::ImplicitCastExpr >( expr ) )
                return convert( this->expr( cast->get_operand() ), cast->get_operand()->get_type(), cast->get_type() );
            if ( const auto* op = ast::dyn_cast< ast::UnaryOperator >( expr ) ) return unary( op );
            if ( const auto* op = ast::dyn_cast< ast::BinaryOperator >( expr ) ) return binary( op );

            const auto* op = ast::cast< ast::ConditionalOperator >( expr );
            return choose(
                op->get_condition(), type( op->get_type() ),
                [ & ]
                {
                    return this->expr( op->get_yes() );
                },
                [ & ]
                {
                    return this->expr( op->get_no() );
                } );
        }

        ValueRef convert( const ValueRef value, const ast::QualType from, const ast::QualType to ) const
        {
            const auto before = m_ctx.get_type_size( from );
            const auto after  = m_ctx.get_type_size( to );
            if ( before == after ) return value;
            if ( before > after ) return m_ir.ireduce( type( to ), value );
            return from->is_signed_int_type() ? m_ir.sextend( type( to ), value ) : m_ir.uextend( type( to ), value );
        }

        ValueRef is_true( const ast::Expr* expr )
        { return m_ir.icmp_imm( ICmpCC::ne, this->expr( expr ), 0 ); }

        ValueRef to_int( const ValueRef flag ) const
        { return m_ir.uextend( type( m_ctx.int_ty ), flag ); }

        template < typename Yes, typename No >
        ValueRef choose( const ast::Expr* condition, const Type result, Yes&& yes, No&& no )
        {
            const auto yes_block = m_builder.add_block();
            const auto no_block  = m_builder.add_block();
            const auto end       = m_builder.add_block( { &result, 1 } );

            m_builder.brif( is_true( condition ), yes_block, {}, no_block, {} );

            m_builder.switch_to_block( yes_block );
            const auto yes_value = yes();
            m_builder.br( end, { &yes_value, 1 } );

            m_builder.switch_to_block( no_block );
            const auto no_value = no();
            m_builder.br( end, { &no_value, 1 } );

            m_builder.switch_to_block( end );
            return m_ir.block_param( end, 0 );
        }

        ValueRef unary( const ast::UnaryOperator* op )
        {
            const auto operand = expr( op->get_operand() );
            switch ( op->get_op() )
            {
                case ast::UnaryOp::minus: return m_ir.ineg( operand );
                case ast::UnaryOp::bit_not: return m_ir.bnot( operand );
                case ast::UnaryOp::logical_not: return to_int( m_ir.icmp_imm( ICmpCC::eq, operand, 0 ) );
                default: return operand;
            }
        }

        ValueRef binary( const ast::BinaryOperator* op )
        {
            using enum ast::BinaryOp;

            const auto rhs_flag = [ & ]
            {
                return to_int( is_true( op->get_rhs() ) );
            };
            const auto constant = [ & ]( const std::int32_t value )
            {
                return [ this, value ]
                {
                    return m_ir.i32const( value );
                };
            };

            if ( op->get_op() == logical_and ) return choose( op->get_lhs(), Type::i32, rhs_flag, constant( 0 ) );
            if ( op->get_op() == logical_or ) return choose( op->get_lhs(), Type::i32, constant( 1 ), rhs_flag );

            const auto a         = expr( op->get_lhs() );
            const auto b         = expr( op->get_rhs() );
            const bool is_signed = op->get_lhs()->get_type()->is_signed_int_type();

            const auto compare = [ & ]( const ICmpCC when_signed, const ICmpCC when_unsigned )
            {
                return to_int( m_ir.icmp( is_signed ? when_signed : when_unsigned, a, b ) );
            };

            switch ( op->get_op() )
            {
                case mul: return m_ir.imul( a, b );
                case div: return is_signed ? m_ir.idiv( a, b ) : m_ir.udiv( a, b );
                case rem: return is_signed ? m_ir.srem( a, b ) : m_ir.urem( a, b );
                case add: return m_ir.iadd( a, b );
                case sub: return m_ir.isub( a, b );
                case shl: return m_ir.ishl( a, b );
                case shr: return is_signed ? m_ir.sshr( a, b ) : m_ir.ushr( a, b );
                case lt: return compare( ICmpCC::slt, ICmpCC::ult );
                case gt: return compare( ICmpCC::sgt, ICmpCC::ugt );
                case le: return compare( ICmpCC::sle, ICmpCC::ule );
                case ge: return compare( ICmpCC::sge, ICmpCC::uge );
                case eq: return compare( ICmpCC::eq, ICmpCC::eq );
                case ne: return compare( ICmpCC::ne, ICmpCC::ne );
                case bit_and: return m_ir.band( a, b );
                case bit_xor: return m_ir.bxor( a, b );
                case bit_or: return m_ir.bor( a, b );
                default: std::unreachable();
            }
        }
    };

    IRFunction& lower( const ast::ASTCtx& ctx, IRModule& ir, const ast::FunctionDecl& function )
    {
        auto& fn = *ir.get( ir.declare( function.name->text, Type::i32 ) );

        IRBuilder builder { fn };
        FunctionLowering { ctx, builder }.function( function );
        builder.finalise();
        return fn;
    }

    xiao::codegen::Flags flags( const OptLevel level )
    { return { .opt_level = level == OptLevel::O1 ? xiao::codegen::OptLevel::O1 : xiao::codegen::OptLevel::O0 }; }

    std::string dump_ir( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions, const OptLevel level )
    {
        IRModule ir;
        for ( const auto& function : functions ) ( void ) xiao::opt::optimise( lower( ctx, ir, function ), flags( level ) );

        std::string out;
        ir.fmt( std::back_inserter( out ) );
        return out;
    }

    std::expected< void, std::string > write_object( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions,
                                                     const std::filesystem::path& path, const OptLevel level )
    {
        IRModule     ir;
        ObjectModule object {
            ObjectBuilder { xiao::isa::lookup_host( flags( level ) ), path.stem().string() }
        };

        const xiao::module::Signature signature { .ret = Type::i32 };

        for ( const auto& function : functions )
        {
            const auto id = object.declare_function( function.name->text, xiao::module::Linkage::Export, signature );
            if ( !id ) return std::unexpected( std::format( "cannot declare `{}`", function.name->text ) );

            auto& fn = lower( ctx, ir, function );
            if ( xiao::codegen::Context context { fn }; !object.define_function( *id, context ) )
            {
                auto message = std::format( "cannot define `{}`", function.name->text );
                if ( context.error() )
                    for ( const auto& reason : context.error()->messages ) message += "\n  " + reason;
                return std::unexpected( std::move( message ) );
            }
        }

        const auto product = std::move( object ).finish();
        if ( !product ) return std::unexpected( "cannot finish the object file" );
        if ( !product->write( path ) ) return std::unexpected( std::format( "cannot write `{}`", path.generic_string() ) );
        return {};
    }

} // namespace taihu::codegen