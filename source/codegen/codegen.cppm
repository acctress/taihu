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
        std::string          m_symbol;
        xiao::jit::JITModule m_module;
        int ( *m_main )() {};
    };
} // namespace taihu::codegen

namespace taihu::codegen
{
    using namespace xiao::ir;
    using namespace xiao::object;

    using xiao::module::Linkage;
    using xiao::module::Module;

    [[nodiscard]] Type ir_type( const ast::ASTCtx& ctx, const ast::QualType type )
    {
        switch ( ctx.get_type_size( type ) )
        {
            case 0: return Type::unit;
            case 8: return Type::i8;
            case 16: return Type::i16;
            case 32: return Type::i32;
            default: return Type::i64;
        }
    }

    [[nodiscard]] xiao::module::Signature signature( const ast::ASTCtx& ctx, const ast::Prototype& prototype )
    {
        xiao::module::Signature signature { .ret = ir_type( ctx, prototype.result ) };
        for ( const auto param : prototype.params ) signature.params.emplace_back( ir_type( ctx, param ) );
        return signature;
    }

    [[nodiscard]] std::expected< xiao::module::FuncId, std::string > declare( Module& module, const ast::ASTCtx& ctx,
                                                                              const ast::Prototype& prototype, const Linkage linkage )
    {
        const auto id = module.declare_function( prototype.name->text, linkage, signature( ctx, prototype ) );
        if ( !id ) return std::unexpected( std::format( "`{}` has a different type in another file", prototype.name->text ) );
        return *id;
    }

    class FunctionLowering
    {
    public:
        FunctionLowering( const ast::ASTCtx& ctx, Module& module, IRBuilder& ir ) :
            m_ctx { ctx },
            m_module { module },
            m_ir { ir },
            m_builder { ir }
        {
        }

        [[nodiscard]] std::expected< void, std::string > function( const ast::FunctionDecl& function )
        {
            const auto& [ name, range, result, params ] = *function.prototype;

            const auto types = params
                             | std::views::transform(
                                   [ & ]( const ast::QualType param )
                                   {
                                       return type( param );
                                   } )
                             | std::ranges::to< std::vector >();
            m_builder.switch_to_block( m_builder.add_block( types ) );

            for ( const auto* local : function.locals )
            {
                const auto var = m_builder.declare_var( type( local->type ) );
                const auto i   = local->index;
                m_builder.def_var( var, i < types.size() ? m_ir.param( static_cast< std::uint16_t >( i ) )
                                                         : m_ir.iconst( type( local->type ), 0 ) );
                m_locals.push_back( var );
            }

            block( function.body );
            if ( !m_closed && result->is_void_type() ) m_ir.ret();
            else if ( !m_closed )
                m_ir.ret( m_ir.iconst( type( result ), 0 ) );

            m_builder.seal_all_blocks();
            return m_status;
        }

    private:
        using Target = std::optional< BlockRef >;

        struct LoopTargets
        {
            Target next;
            Target exit;
        };

        const ast::ASTCtx&                                   m_ctx;
        Module&                                              m_module;
        IRBuilder&                                           m_ir;
        xiao::frontend::FunctionBuilder                      m_builder;
        std::vector< xiao::frontend::Variable >              m_locals;
        std::unordered_map< const ast::Prototype*, FuncRef > m_callees;
        std::expected< void, std::string >                   m_status;
        LoopTargets*                                         m_loop {};
        bool                                                 m_closed {};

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
                if ( ret->get_value() ) m_ir.ret( expr( ret->get_value() ) );
                else
                    m_ir.ret();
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
        { return ir_type( m_ctx, type ); }

        ValueRef expr( const ast::Expr* expr )
        {
            if ( const auto* literal = ast::dyn_cast< ast::IntegerLiteral >( expr ) )
                return m_ir.iconst( type( literal->get_type() ), literal->get_value() );
            if ( const auto* cast = ast::dyn_cast< ast::CastExpr >( expr ) )
                return convert( this->expr( cast->get_operand() ), cast->get_operand()->get_type(), cast->get_type() );
            if ( const auto* ref = ast::dyn_cast< ast::DeclRefExpr >( expr ) )
                return m_builder.use_var( m_locals[ ref->get_decl()->index ] );
            if ( const auto* assign = ast::dyn_cast< ast::AssignExpr >( expr ) ) return this->assign( assign );
            if ( const auto* call = ast::dyn_cast< ast::CallExpr >( expr ) ) return this->call( call );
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

        ValueRef call( const ast::CallExpr* call )
        {
            std::vector< ValueRef > args;
            for ( const auto* arg : call->get_args() ) args.push_back( expr( arg ) );

            const auto* callee = call->get_callee();
            auto        found  = m_callees.find( callee );
            if ( found == m_callees.end() )
            {
                const auto id = declare( m_module, m_ctx, *callee, Linkage::Import );
                if ( !id )
                {
                    m_status = std::unexpected( id.error() );
                    return callee->result->is_void_type() ? ValueRef {} : m_ir.iconst( type( callee->result ), 0 );
                }
                found = m_callees.emplace( callee, m_module.declare_func_in_func( *id, m_ir ) ).first;
            }
            return m_ir.call( found->second, args );
        }

        [[nodiscard]] ValueRef convert( const ValueRef value, const ast::QualType from, const ast::QualType to ) const
        {
            if ( to->is_void_type() ) return {};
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
            const auto count     = result == Type::unit ? 0uz : 1uz;
            const auto end       = m_builder.add_block( { &result, count } );

            m_builder.brif( is_true( condition ), yes_block, {}, no_block, {} );
            m_builder.seal_block( yes_block );
            m_builder.seal_block( no_block );

            m_builder.switch_to_block( yes_block );
            const auto yes_value = yes();
            m_builder.br( end, { &yes_value, count } );

            m_builder.switch_to_block( no_block );
            const auto no_value = no();
            m_builder.br( end, { &no_value, count } );
            m_builder.seal_block( end );

            m_builder.switch_to_block( end );
            return count ? m_ir.block_param( end, 0 ) : ValueRef {};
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

    [[nodiscard]] std::expected< void, std::string > declare_all( Module& module, const ast::ASTCtx& ctx,
                                                                  const std::span< const ast::FunctionDecl > functions )
    {
        for ( const auto& function : functions )
            if ( const auto id = declare( module, ctx, *function.prototype, Linkage::Export ); !id ) return std::unexpected( id.error() );
        return {};
    }

    [[nodiscard]] std::expected< IRFunction*, std::string > lower( const ast::ASTCtx& ctx, Module& module, IRModule& ir,
                                                                   const ast::FunctionDecl& function )
    {
        const auto [ params, ret, cc, variadic ] = signature( ctx, *function.prototype );
        auto* fn                                 = ir.get( ir.declare( function.name->text, ret, params ) );

        IRBuilder  builder { *fn };
        const auto lowered = FunctionLowering { ctx, module, builder }.function( function );
        builder.finalise();
        if ( !lowered ) return std::unexpected( lowered.error() );
        return fn;
    }

    xiao::codegen::Flags flags( const OptLevel level )
    { return { .opt_level = level == OptLevel::O1 ? xiao::codegen::OptLevel::O1 : xiao::codegen::OptLevel::O0 }; }

    std::string dump_ir( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions, const OptLevel level )
    {
        ObjectModule object {
            ObjectBuilder { xiao::isa::lookup_host( flags( level ) ), "dump" }
        };
        if ( const auto declared = declare_all( object, ctx, functions ); !declared ) return declared.error();

        IRModule ir;
        for ( const auto& function : functions )
        {
            const auto fn = lower( ctx, object, ir, function );
            if ( !fn ) return fn.error();
            ( void ) xiao::opt::optimise( **fn, flags( level ) );
        }

        std::string out;
        ir.fmt( std::back_inserter( out ),
                [ & ]( const ExternalName name )
                {
                    return object.declarations().get( xiao::module::FuncId { name.index } ).name;
                } );
        return out;
    }

    std::expected< void, std::string > define( Module& module, const ast::ASTCtx& ctx,
                                               const std::span< const ast::FunctionDecl > functions )
    {
        if ( auto declared = declare_all( module, ctx, functions ); !declared ) return declared;

        IRModule ir;
        for ( const auto& function : functions )
        {
            const auto fn = lower( ctx, module, ir, function );
            if ( !fn ) return std::unexpected( fn.error() );

            const auto id = declare( module, ctx, *function.prototype, Linkage::Export );
            if ( xiao::codegen::Context context { **fn }; !module.define_function( *id, context ) )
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

    Jit::Jit( const OptLevel level ) :
        m_module { std::move( xiao::jit::JITBuilder { xiao::isa::lookup_host( flags( level ) ) }.symbol_lookup_fn(
            [ this ]( const std::string_view name ) -> const void*
            {
                m_symbol = name;
                return nullptr;
            } ) ) }
    {
    }

    std::expected< void, std::string > Jit::add( const ast::ASTCtx& ctx, const std::span< const ast::FunctionDecl > functions )
    { return define( m_module, ctx, functions ); }

    std::expected< void, std::string > Jit::load()
    {
        const auto main = m_module.declarations().get_name( "main" );
        if ( !main ) return std::unexpected( "the program has no `main` function" );
        if ( const auto loaded = m_module.finalise_definitions(); !loaded )
            return std::unexpected( loaded.error() == xiao::module::ModuleError::SymbolNotFound
                                        ? std::format( "`{}` is called but not defined", m_symbol )
                                        : "cannot load the program into memory" );

        m_main = m_module.get_finalised_function< int() >( std::get< xiao::module::FuncId >( *main ) );
        return {};
    }

    int Jit::run() const
    { return m_main(); }

} // namespace taihu::codegen