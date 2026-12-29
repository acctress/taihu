export module taihu.ast:stmt;
import std;
import taihu.support;

export namespace taihu::ast
{
    class Stmt
    {
    public:
        enum class StmtClass : std::uint8_t
        {
            integer_literal,
            floating_literal,
            character_literal,
            string_literal,
            paren_expr,
            unary_operator,
            binary_operator,
            conditional_operator,
            array_subscript_expr,
            decl_ref_expr,
            assign_expr,
            call_expr,
            explicit_cast_expr,
            implicit_cast_expr,
            return_stmt,
            decl_stmt,
            compound_stmt,
            null_stmt,
            if_stmt,
            loop_stmt,
            jump_stmt,
            count
        };

        Stmt( const Stmt& )             = delete;
        Stmt& operator= ( const Stmt& ) = delete;

        [[nodiscard]] StmtClass get_stmt_class() const noexcept
        { return m_class; }

        [[nodiscard]] support::SourceRange get_source_range() const noexcept
        { return m_range; }

    protected:
        explicit Stmt( const StmtClass clazz, const support::SourceRange range ) noexcept : m_class { clazz }, m_range { range } { }

    private:
        StmtClass            m_class {};
        support::SourceRange m_range;
    };
} // namespace taihu::ast