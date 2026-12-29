export module taihu.ast:expr;
import std;
import taihu.support;
import :stmt;
import :type;
import :decl;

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
        comma,
        count
    };

    enum class Loop : std::uint8_t
    {
        while_loop,
        do_loop,
        for_loop,
        count
    };

    enum class Jump : std::uint8_t
    {
        break_jump,
        continue_jump,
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

    class CastExpr : public Expr
    {
    public:
        [[nodiscard]] const Expr* get_operand() const noexcept
        { return m_operand; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::explicit_cast_expr || stmt->get_stmt_class() == StmtClass::implicit_cast_expr; }

    protected:
        CastExpr( const StmtClass clazz, const support::SourceRange range, const Expr* operand, const QualType type ) noexcept :
            Expr { clazz, range, type },
            m_operand { operand }
        {
        }

    private:
        const Expr* m_operand { nullptr };
    };

    class ImplicitCastExpr : public CastExpr
    {
    public:
        ImplicitCastExpr( const Expr* operand, const QualType type ) noexcept :
            CastExpr { StmtClass::implicit_cast_expr, operand->get_source_range(), operand, type }
        {
        }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::implicit_cast_expr; }
    };

    class ExplicitCastExpr : public CastExpr
    {
    public:
        ExplicitCastExpr( const support::SourceRange range, const Expr* operand, const QualType type ) noexcept :
            CastExpr { StmtClass::explicit_cast_expr, range, operand, type }
        {
        }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::explicit_cast_expr; }
    };

    class DeclRefExpr : public Expr
    {
    public:
        DeclRefExpr( const support::SourceRange range, const VarDecl* decl ) noexcept :
            Expr { StmtClass::decl_ref_expr, range, decl->type.get_unqualified_type() },
            m_decl { decl }
        {
        }

        [[nodiscard]] const VarDecl* get_decl() const noexcept
        { return m_decl; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::decl_ref_expr; }

    private:
        const VarDecl* m_decl { nullptr };
    };

    class AssignExpr : public Expr
    {
    public:
        AssignExpr( const support::SourceRange range, const DeclRefExpr* target, const Expr* value, const bool gives_old_val ) noexcept :
            Expr { StmtClass::assign_expr, range, target->get_type() },
            m_target { target },
            m_value { value },
            m_gives_old_val { gives_old_val }
        {
        }

        [[nodiscard]] const DeclRefExpr* get_target() const noexcept
        { return m_target; }

        [[nodiscard]] const Expr* get_value() const noexcept
        { return m_value; }

        [[nodiscard]] bool gives_old_value() const noexcept
        { return m_gives_old_val; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::assign_expr; }

    private:
        const DeclRefExpr* m_target { nullptr };
        const Expr*        m_value { nullptr };
        bool               m_gives_old_val {};
    };

    class CallExpr : public Expr
    {
    public:
        CallExpr( const support::SourceRange range, const Prototype* callee, const std::span< const Expr* const > args ) noexcept :
            Expr { StmtClass::call_expr, range, callee->result },
            m_callee { callee },
            m_args { args }
        {
        }

        [[nodiscard]] const Prototype* get_callee() const noexcept
        { return m_callee; }

        [[nodiscard]] std::span< const Expr* const > get_args() const noexcept
        { return m_args; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::call_expr; }

    private:
        const Prototype*               m_callee { nullptr };
        std::span< const Expr* const > m_args;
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

    class DeclStmt : public Stmt
    {
    public:
        DeclStmt( const VarDecl* decl, const Expr* init ) noexcept :
            Stmt { StmtClass::decl_stmt, decl->range },
            m_decl { decl },
            m_init { init }
        {
        }

        [[nodiscard]] const VarDecl* get_decl() const noexcept
        { return m_decl; }

        [[nodiscard]] const Expr* get_init() const noexcept
        { return m_init; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::decl_stmt; }

    private:
        const VarDecl* m_decl { nullptr };
        const Expr*    m_init { nullptr };
    };

    class CompoundStmt : public Stmt
    {
    public:
        CompoundStmt( const support::SourceRange range, const std::span< const Stmt* const > body ) noexcept :
            Stmt { StmtClass::compound_stmt, range },
            m_body { body }
        {
        }

        [[nodiscard]] std::span< const Stmt* const > get_body() const noexcept
        { return m_body; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::compound_stmt; }

    private:
        std::span< const Stmt* const > m_body;
    };

    class NullStmt : public Stmt
    {
    public:
        explicit NullStmt( const support::SourceRange range ) noexcept : Stmt { StmtClass::null_stmt, range } { }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::null_stmt; }
    };

    class IfStmt : public Stmt
    {
    public:
        IfStmt( const support::SourceRange range, const Expr* condition, const Stmt* yes, const Stmt* no ) noexcept :
            Stmt { StmtClass::if_stmt, range },
            m_condition { condition },
            m_yes { yes },
            m_no { no }
        {
        }

        [[nodiscard]] const Expr* get_condition() const noexcept
        { return m_condition; }

        [[nodiscard]] const Stmt* get_yes() const noexcept
        { return m_yes; }

        [[nodiscard]] const Stmt* get_no() const noexcept
        { return m_no; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::if_stmt; }

    private:
        const Expr* m_condition { nullptr };
        const Stmt* m_yes { nullptr };
        const Stmt* m_no { nullptr };
    };

    struct LoopParts
    {
        const Stmt* init {};
        const Expr* condition {};
        const Expr* step {};
        const Stmt* body {};
    };

    class LoopStmt : public Stmt
    {
    public:
        LoopStmt( const support::SourceRange range, const Loop kind, const LoopParts& parts ) noexcept :
            Stmt { StmtClass::loop_stmt, range },
            m_kind { kind },
            m_parts { parts }
        {
        }

        [[nodiscard]] Loop get_kind() const noexcept
        { return m_kind; }

        [[nodiscard]] const LoopParts& get_parts() const noexcept
        { return m_parts; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::loop_stmt; }

    private:
        Loop      m_kind {};
        LoopParts m_parts;
    };

    class JumpStmt : public Stmt
    {
    public:
        JumpStmt( const support::SourceRange range, const Jump kind ) noexcept : Stmt { StmtClass::jump_stmt, range }, m_kind { kind } { }

        [[nodiscard]] Jump get_kind() const noexcept
        { return m_kind; }

        static bool classof( const Stmt* stmt ) noexcept
        { return stmt->get_stmt_class() == StmtClass::jump_stmt; }

    private:
        Jump m_kind {};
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
        static constexpr std::array names {
            "*", "/", "%", "+", "-", "<<", ">>", "<", ">", "<=", ">=", "==", "!=", "&", "^", "|", "&&", "||", "," };
    };

    template <>
    struct EnumNames< ast::Loop >
    {
        static constexpr std::array names { "WhileStmt", "DoStmt", "ForStmt" };
    };

    template <>
    struct EnumNames< ast::Jump >
    {
        static constexpr std::array names { "BreakStmt", "ContinueStmt" };
    };

    static_assert( EnumNames< ast::UnaryOp >::names.size() == static_cast< std::size_t >( ast::UnaryOp::count ) );
    static_assert( EnumNames< ast::BinaryOp >::names.size() == static_cast< std::size_t >( ast::BinaryOp::count ) );
    static_assert( EnumNames< ast::Loop >::names.size() == static_cast< std::size_t >( ast::Loop::count ) );
    static_assert( EnumNames< ast::Jump >::names.size() == static_cast< std::size_t >( ast::Jump::count ) );
} // namespace taihu::support
