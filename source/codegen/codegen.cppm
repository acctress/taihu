module;

#include <xiao-frontend/builder.hpp>
#include <xiao-jit/module.hpp>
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

    class Jit
    {
    public:
        explicit Jit( OptLevel level );

        [[nodiscard]] std::expected< void, std::string > add( const ast::ASTCtx& ctx, std::span< const ast::FunctionDecl > functions );
        [[nodiscard]] std::expected< void, std::string > load();
        [[nodiscard]] int                                run() const;

    private:
        xiao::jit::JITModule m_module;
        int ( *m_main )() {};
    };
} // namespace taihu::codegen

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

            for ( const auto* local : function.locals )
            {
                const auto var = m_builder.declare_var( type( local->type ) );
                m_builder.def_var( var, m_ir.iconst( type( local->type ), 0 ) );
                m_locals.push_back( var );
            }

            block( function.body );
            if ( !m_closed ) m_ir.ret( m_ir.i32const( 0 ) );

            m_builder.seal_all_blocks();
        }

    private:
        using Target = std::optional< BlockRef >;

        struct LoopTargets
        {
            Target next;
            Target exit;
        };

        const ast::ASTCtx&                      m_ctx;
        IRBuilder&                              m_ir;
        xiao::frontend::FunctionBuilder         m_builder;
        std::vector< xiao::frontend::Variable > m_locals;
        LoopTargets*                            m_loop {};
        bool                                    m_closed {};

        void block( const std::span< const ast::Stmt* const > body )
        {
            for ( const auto* stmt : body )
            {
                if ( m_closed ) return;
                this->stmt( stmt );
            }
        }

        BlockRef reach( Target& target )
        {
            if ( !target ) target = m_builder.add_block();
            return *target;
        }

        void jump( Target& target )
        {
            if ( m_closed ) return;
            m_builder.br( reach( target ) );
            m_closed = true;
        }

        void land( const Target& target )
        {
            if ( !target ) return;
            m_builder.seal_block( *target );
            m_builder.switch_to_block( *target );
            m_closed = false;
        }

        void branch( const ast::IfStmt* branch )
        {
            Target yes;
            Target no;
            Target end;

            auto& otherwise = branch->get_no() ? no : end;
            m_builder.brif( is_true( branch->get_condition() ), reach( yes ), {}, reach( otherwise ), {} );

            land( yes );
            stmt( branch->get_yes() );
            jump( end );

            if ( branch->get_no() )
            {
                land( no );
                stmt( branch->get_no() );
                jump( end );
            }
            land( end );
        }

        void loop( const ast::LoopStmt* loop )
        {
            const auto& [ init, condition, step, body ] = loop->get_parts();
            const bool tests_last                       = loop->get_kind() == ast::Loop::do_loop;

            if ( init ) stmt( init );

            const auto  head = m_builder.add_block();
            LoopTargets targets;
            m_builder.br( head );
            m_builder.switch_to_block( head );

            if ( condition && !tests_last )
            {
                Target inside;
                m_builder.brif( is_true( condition ), reach( inside ), {}, reach( targets.exit ), {} );
                land( inside );
            }

            auto* const outer = std::exchange( m_loop, &targets );
            stmt( body );
            m_loop = outer;

            jump( targets.next );
            land( targets.next );
            if ( !m_closed )
            {
                if ( step ) ( void ) expr( step );
                if ( tests_last ) m_builder.brif( is_true( condition ), head, {}, reach( targets.exit ), {} );
                else
                    m_builder.br( head );
                m_closed = true;
            }

            m_builder.seal_block( head );
            land( targets.exit );
        }

        void stmt( const ast::Stmt* stmt )
        {
            if ( const auto* ret = ast::dyn_cast< ast::ReturnStmt >( stmt ) )
            {
                m_ir.ret( expr( ret->get_value() ) );
                m_closed = true;
            }
            else if ( const auto* branch = ast::dyn_cast< ast::IfStmt >( stmt ) )
                this->branch( branch );
            else if ( const auto* loop = ast::dyn_cast< ast::LoopStmt >( stmt ) )
                this->loop( loop );
            else if ( const auto* jump = ast::dyn_cast< ast::JumpStmt >( stmt ) )
                this->jump( jump->get_kind() == ast::Jump::break_jump ? m_loop->exit : m_loop->next );
            else if ( const auto* compound = ast::dyn_cast< ast::CompoundStmt >( stmt ) )
                block( compound->get_body() );
            else if ( const auto* decl = ast::dyn_cast< ast::DeclStmt >( stmt ) )
            {
                if ( decl->get_init() ) m_builder.def_var( m_locals[ decl->get_decl()->index ], expr( decl->get_init() ) );
            }
            else if ( const auto* value = ast::dyn_cast< ast::Expr >( stmt ) )
                ( void ) expr( value );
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
            if ( const auto* cast = ast::dyn_cast< ast::CastExpr >( expr ) )
                return convert( this->expr( cast->get_operand() ), cast->get_operand()->get_type(), cast->get_type() );
            if ( const auto* ref = ast::dyn_cast< ast::DeclRefExpr >( expr ) )
                return m_builder.use_var( m_locals[ ref->get_decl()->index ] );
            if ( const auto* assign = ast::dyn_cast< ast::AssignExpr >( expr ) ) return this->assign( assign );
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

        ValueRef assign( const ast::AssignExpr* assign )
        {
            const auto var   = m_locals[ assign->get_target()->get_decl()->index ];
            const auto old   = assign->gives_old_value() ? m_builder.use_var( var ) : ValueRef {};
            const auto value = expr( assign->get_value() );
            m_builder.def_var( var, value );
            return assign->gives_old_value() ? old : value;
        }

        [[nodiscard]] ValueRef convert( const ValueRef value, const ast::QualType from, const ast::QualType to ) const
        {
            if ( to.get_type_ptr() == m_ctx.bool_ty.get_type_ptr() ) return m_ir.icmp_imm( ICmpCC::ne, value, 0 );

            const auto before = m_ctx.get_type_size( from );
            const auto after  = m_ctx.get_type_size( to );
            if ( before == after ) return value;
            if ( before > after ) return m_ir.ireduce( type( to ), value );
            return from->is_signed_int_type() ? m_ir.sextend( type( to ), value ) : m_ir.uextend( type( to ), value );
        }

        ValueRef is_true( const ast::Expr* expr )
        { return m_ir.icmp_imm( ICmpCC::ne, this->expr( expr ), 0 ); }

        [[nodiscard]] ValueRef to_int( const ValueRef flag ) const
        { return m_ir.uextend( type( m_ctx.int_ty ), flag ); }

        template < typename Yes, typename No >
        ValueRef choose( const ast::Expr* condition, const Type result, Yes&& yes, No&& no )
        {
            const auto yes_block = m_builder.add_block();
            const auto no_block  = m_builder.add_block();
            const auto end       = m_builder.add_block( { &result, 1 } );

            m_builder.brif( is_true( condition ), yes_block, {}, no_block, {} );
            m_builder.seal_block( yes_block );
            m_builder.seal_block( no_block );

            m_builder.switch_to_block( yes_block );
            const auto yes_value = yes();
            m_builder.br( end, { &yes_value, 1 } );

            m_builder.switch_to_block( no_block );
            const auto no_value = no();
            m_builder.br( end, { &no_value, 1 } );
            m_builder.seal_block( end );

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
                case comma: return b;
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

    std::expected< void, std::string > define( xiao::module::Module& module, const ast::ASTCtx& ctx,
                                               const std::span< const ast::FunctionDecl > functions )
    {
        IRModule                      ir;
        const xiao::module::Signature signature { .ret = Type::i32 };

        for ( const auto& function : functions )
        {
            const auto id = module.declare_function( function.name->text, xiao::module::Linkage::Export, signature );
            if ( !id ) return std::unexpected( std::format( "cannot declare `{}`", function.name->text ) );

            auto& fn = lower( ctx, ir, function );
            if ( xiao::codegen::Context context { fn }; !module.define_function( *id, context ) )
            {
                auto message = std::format( "cannot define `{}`", function.name->text );
                if ( context.error() )
                    for ( const auto& reason : context.error()->messages ) message += "\n  " + reason;
                return std::unexpected( std::move( message ) );
            }
        }
        return {};
    }

    std::expected< void, std::string > write_object( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions,
                                                     const std::filesystem::path& path, const OptLevel level )
    {
        ObjectModule object {
            ObjectBuilder { xiao::isa::lookup_host( flags( level ) ), path.stem().string() }
        };

        if ( auto defined = define( object, ctx, functions ); !defined ) return defined;

        const auto product = std::move( object ).finish();
        if ( !product ) return std::unexpected( "cannot finish the object file" );
        if ( !product->write( path ) ) return std::unexpected( std::format( "cannot write `{}`", path.generic_string() ) );
        return {};
    }

    Jit::Jit( const OptLevel level ) : m_module { xiao::jit::JITBuilder { xiao::isa::lookup_host( flags( level ) ) } } { }

    std::expected< void, std::string > Jit::add( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions )
    { return define( m_module, ctx, functions ); }

    std::expected< void, std::string > Jit::load()
    {
        const auto main = m_module.declarations().get_name( "main" );
        if ( !main ) return std::unexpected( "the program has no `main` function" );
        if ( !m_module.finalise_definitions() ) return std::unexpected( "cannot load the program into memory" );

        m_main = m_module.get_finalised_function< int() >( std::get< xiao::module::FuncId >( *main ) );
        return {};
    }

    int Jit::run() const
    { return m_main(); }

} // namespace taihu::codegen