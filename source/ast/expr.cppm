export module taihu.ast:expr;
import std;
import taihu.support;
import :stmt;
import :type;

export namespace taihu::ast
{
    class Expr : public Stmt
    {
    public:
        [[nodiscard]] QualType get_type() const noexcept
        { return m_type; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() <= StmtClass::implicit_cast_expr; }

    protected:
        Expr( const StmtClass clazz, const support::SourceRange& range, const QualType type ) : Stmt { clazz, range }, m_type { type } { }

    private:
        QualType m_type;
    };

    class IntegerLiteral : public Expr
    {
    public:
        IntegerLiteral( const support::SourceRange range, const std::uint64_t value, const QualType type ) noexcept :
            Expr { StmtClass::integer_literal, range, type },
            m_value { value }
        {
        }

        [[nodiscard]] std::uint64_t get_value() const noexcept
        { return m_value; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::integer_literal; }

    private:
        std::uint64_t m_value {};
    };

    class ReturnStmt : public Stmt
    {
    public:
        ReturnStmt( const support::SourceRange range, const Expr* value ) noexcept :
            Stmt { StmtClass::return_stmt, range },
            m_value { value }
        {
        }

        [[nodiscard]] const Expr* get_value() const noexcept
        { return m_value; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::return_stmt; }

    private:
        const Expr* m_value { nullptr };
    };
} // namespace taihu::ast
