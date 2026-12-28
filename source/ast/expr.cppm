export module taihu.ast:expr;
import std;
import taihu.support;
import :stmt;
import :type;

export namespace taihu::ast
{
    enum class UnaryOp : std::uint8_t
    {
        plus,
        minus,
        bit_not,
        logical_not,
        count
    };

    enum class BinaryOp : std::uint8_t
    {
        mul,
        div,
        rem,
        add,
        sub,
        shl,
        shr,
        lt,
        gt,
        le,
        ge,
        eq,
        ne,
        bit_and,
        bit_xor,
        bit_or,
        logical_and,
        logical_or,
        count
    };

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

    class UnaryOperator : public Expr
    {
    public:
        UnaryOperator( const support::SourceRange range, const UnaryOp op, const Expr* operand, const QualType type ) noexcept :
            Expr { StmtClass::unary_operator, range, type },
            m_op { op },
            m_operand { operand }
        {
        }

        [[nodiscard]] UnaryOp get_op() const noexcept
        { return m_op; }

        [[nodiscard]] const Expr* get_operand() const noexcept
        { return m_operand; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::unary_operator; }

    private:
        UnaryOp     m_op {};
        const Expr* m_operand { nullptr };
    };

    class BinaryOperator : public Expr
    {
    public:
        BinaryOperator( const support::SourceRange range, const BinaryOp op, const Expr* lhs, const Expr* rhs,
                        const QualType type ) noexcept :
            Expr { StmtClass::binary_operator, range, type },
            m_op { op },
            m_lhs { lhs },
            m_rhs { rhs }
        {
        }

        [[nodiscard]] BinaryOp get_op() const noexcept
        { return m_op; }

        [[nodiscard]] const Expr* get_lhs() const noexcept
        { return m_lhs; }

        [[nodiscard]] const Expr* get_rhs() const noexcept
        { return m_rhs; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::binary_operator; }

    private:
        BinaryOp    m_op {};
        const Expr* m_lhs { nullptr };
        const Expr* m_rhs { nullptr };
    };

    class ConditionalOperator : public Expr
    {
    public:
        ConditionalOperator( const support::SourceRange range, const Expr* condition, const Expr* yes, const Expr* no,
                             const QualType type ) noexcept :
            Expr { StmtClass::conditional_operator, range, type },
            m_condition { condition },
            m_yes { yes },
            m_no { no }
        {
        }

        [[nodiscard]] const Expr* get_condition() const noexcept
        { return m_condition; }

        [[nodiscard]] const Expr* get_yes() const noexcept
        { return m_yes; }

        [[nodiscard]] const Expr* get_no() const noexcept
        { return m_no; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::conditional_operator; }

    private:
        const Expr* m_condition {};
        const Expr* m_yes {};
        const Expr* m_no {};
    };

    class ImplicitCastExpr : public Expr
    {
    public:
        ImplicitCastExpr( const Expr* operand, const QualType type ) noexcept :
            Expr { StmtClass::implicit_cast_expr, operand->get_source_range(), type },
            m_operand { operand }
        {
        }

        [[nodiscard]] const Expr* get_operand() const noexcept
        { return m_operand; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::implicit_cast_expr; }

    private:
        const Expr* m_operand { nullptr };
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

export namespace taihu::support
{
    template <>
    struct EnumNames< ast::UnaryOp >
    {
        static constexpr std::array names { "+", "-", "~", "!" };
    };

    template <>
    struct EnumNames< ast::BinaryOp >
    {
        static constexpr std::array names { "*",  "/",  "%",  "+",  "-", "<<", ">>", "<",  ">",
                                            "<=", ">=", "==", "!=", "&", "^",  "|",  "&&", "||" };
    };

    static_assert( EnumNames< ast::UnaryOp >::names.size() == static_cast< std::size_t >( ast::UnaryOp::count ) );
    static_assert( EnumNames< ast::BinaryOp >::names.size() == static_cast< std::size_t >( ast::BinaryOp::count ) );
} // namespace taihu::support
