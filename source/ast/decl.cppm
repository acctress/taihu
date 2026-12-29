export module taihu.ast:decl;
import std;
import taihu.support;
import :stmt;
import :type;

export namespace taihu::ast
{
    struct VarDecl
    {
        const support::Symbol* name {};
        support::SourceRange   range {};
        QualType               type;
        std::size_t            index {};
    };

    struct Prototype
    {
        const support::Symbol*      name {};
        support::SourceRange        range {};
        QualType                    result;
        std::span< const QualType > params;

        [[nodiscard]] std::string as_string() const
        {
            const auto types = params | std::views::transform( &QualType::as_string ) | std::ranges::to< std::vector >();
            const auto list  = types | std::views::join_with( std::string_view { ", " } ) | std::ranges::to< std::string >();
            return std::format( "{} ({})", result.as_string(), list.empty() ? "void" : list );
        }
    };

    struct FunctionDecl
    {
        const support::Symbol*        name {};
        const Prototype*              prototype {};
        std::vector< const Stmt* >    body;
        std::vector< const VarDecl* > locals;
    };
} // namespace taihu::ast
