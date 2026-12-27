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
            implicit_cast_expr,
            count
        };

        Stmt( const Stmt& )             = delete;
        Stmt& operator= ( const Stmt& ) = delete;

        [[nodiscard]] StmtClass get_stmt_class() const noexcept
        { return m_class; }

        [[nodiscard]] std::string_view         get_stmt_class_name() const noexcept;
        [[nodiscard]] std::span< Stmt* const > children() const noexcept;
        [[nodiscard]] support::SourceLocation  get_begin_loc() const noexcept;
        [[nodiscard]] support::SourceLocation  get_end_loc() const noexcept;

        [[nodiscard]] support::SourceRange get_source_range() const noexcept
        { return { get_begin_loc(), get_end_loc() }; }

    protected:
        explicit Stmt( const StmtClass clazz ) noexcept : m_class { clazz } { }

    private:
        StmtClass m_class {};
    };
} // namespace taihu::ast