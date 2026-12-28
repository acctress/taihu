export module taihu.ast:decl;
import std;
import taihu.support;
import :stmt;

export namespace taihu::ast
{
    struct FunctionDecl
    {
        const support::Symbol*     name {};
        std::vector< const Stmt* > body;
    };
} // namespace taihu::ast
