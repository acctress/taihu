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

    struct FunctionDecl
    {
        const support::Symbol*        name {};
        std::vector< const Stmt* >    body;
        std::vector< const VarDecl* > locals;
    };
} // namespace taihu::ast
