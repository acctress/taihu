module;

#include <xiao-object/module.hpp>
#include <xiao/ir/builder.hpp>
#include <xiao/ir/module.hpp>
#include <xiao/isa/host.hpp>

export module taihu.codegen;
import std;
import taihu.ast;

export namespace taihu::codegen
{
    [[nodiscard]] std::expected< void, std::string > write_object( std::span< const ast::FunctionDecl > functions,
                                                                   const std::filesystem::path&         path );
    [[nodiscard]] std::string dump_ir( std::span< const ast::FunctionDecl > functions );
}

namespace taihu::codegen
{
    using namespace xiao::ir;
    using namespace xiao::object;

    ValueRef lower( IRBuilder& builder, const ast::Expr* expr )
    {
        const auto* lit = ast::cast< ast::IntegerLiteral >( expr );
        return builder.i32const( static_cast< std::int32_t >( lit->get_value() ) );
    }

    void lower( IRBuilder& builder, const ast::FunctionDecl& function )
    {
        builder.switch_to_block( builder.add_block() );

        for ( const auto* stmt : function.body )
            if ( const auto* ret = ast::dyn_cast< ast::ReturnStmt >( stmt ) )
            {
                builder.ret( lower( builder, ret->get_value() ) );
                return;
            }

        builder.ret( builder.i32const( 0 ) );
    }

    IRFunction& lower( IRModule& ir, const ast::FunctionDecl& function )
    {
        auto& fn = *ir.get( ir.declare( function.name->text, Type::i32 ) );

        IRBuilder builder { fn };
        lower( builder, function );
        builder.finalise();
        return fn;
    }

    std::string dump_ir( const std::span< const ast::FunctionDecl > functions )
    {
        IRModule ir;
        for ( const auto& function : functions ) lower( ir, function );

        std::string out;
        ir.fmt( std::back_inserter( out ) );
        return out;
    }

    std::expected< void, std::string > write_object( std::span< const ast::FunctionDecl > functions, const std::filesystem::path& path )
    {
        IRModule     ir;
        ObjectModule object {
            ObjectBuilder { xiao::isa::lookup_host(), path.stem().string() }
        };

        const xiao::module::Signature signature { .ret = Type::i32 };

        for ( const auto& function : functions )
        {
            const auto id = object.declare_function( function.name->text, xiao::module::Linkage::Export, signature );
            if ( !id ) return std::unexpected( std::format( "cannot declare `{}`", function.name->text ) );

            auto& fn = lower( ir, function );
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