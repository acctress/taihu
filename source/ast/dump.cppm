export module taihu.ast:dump;
import std;
import taihu.support;
import :casting;
import :stmt;
import :expr;
import :decl;

export namespace taihu::ast
{
    [[nodiscard]] std::string dump( std::span< const FunctionDecl > functions, const support::SourceManager& sources,
                                    const support::Painter& painter );
}

namespace taihu::ast
{
    inline constexpr support::Style kind_style { .fg = support::Color::rgb( 255, 190, 140 ), .bold = true };
    inline constexpr support::Style location_style { .fg = support::Color::rgb( 170, 165, 195 ) };
    inline constexpr support::Style type_style { .fg = support::Color::rgb( 170, 230, 175 ) };

    class Dumper
    {
    public:
        Dumper( const support::SourceManager& sources, const support::Painter& painter ) : m_sources { sources }, m_painter { painter } { }

        void function( const FunctionDecl& function )
        {
            m_painter.paint_into( m_out, "FunctionDecl", kind_style );
            std::format_to( std::back_inserter( m_out ), " {}\n", function.name->text );
            for ( std::size_t i {}; i < function.body.size(); ++i ) stmt( function.body[ i ], "", i + 1 == function.body.size() );
        }

        [[nodiscard]] std::string finish()
        { return std::move( m_out ); }

    private:
        const support::SourceManager& m_sources;
        const support::Painter&       m_painter;
        std::string                   m_out;

        void stmt( const Stmt* stmt, const std::string& indent, const bool last )
        {
            m_out            += indent + ( last ? "`-" : "|-" );
            const auto below  = indent + ( last ? "  " : "| " );

            if ( const auto* literal = dyn_cast< IntegerLiteral >( stmt ) )
                typed( "IntegerLiteral", literal, std::format( " {}", literal->get_value() ) );
            else if ( const auto* unary = dyn_cast< UnaryOperator >( stmt ) )
            {
                typed( "UnaryOperator", unary, std::format( " '{}'", unary->get_op() ) );
                this->stmt( unary->get_operand(), below, true );
            }
            else if ( const auto* binary = dyn_cast< BinaryOperator >( stmt ) )
            {
                typed( "BinaryOperator", binary, std::format( " '{}'", binary->get_op() ) );
                this->stmt( binary->get_lhs(), below, false );
                this->stmt( binary->get_rhs(), below, true );
            }
            else if ( const auto* conditional = dyn_cast< ConditionalOperator >( stmt ) )
            {
                typed( "ConditionalOperator", conditional );
                this->stmt( conditional->get_condition(), below, false );
                this->stmt( conditional->get_yes(), below, false );
                this->stmt( conditional->get_no(), below, true );
            }
            else if ( const auto* implicit = dyn_cast< ImplicitCastExpr >( stmt ) )
            {
                typed( "ImplicitCastExpr", implicit );
                this->stmt( implicit->get_operand(), below, true );
            }
            else if ( const auto* ret = dyn_cast< ReturnStmt >( stmt ) )
            {
                head( "ReturnStmt", stmt );
                m_out += '\n';
                this->stmt( ret->get_value(), below, true );
            }
        }

        void typed( const std::string_view kind, const Expr* expr, const std::string_view detail = {} )
        {
            head( kind, expr );
            m_out += ' ';
            m_painter.paint_into( m_out, std::format( "'{}'", expr->get_type().as_string() ), type_style );
            m_out += detail;
            m_out += '\n';
        }

        void head( const std::string_view kind, const Stmt* stmt )
        {
            const auto [ line, column ] = m_sources.line_column( m_sources.file_location( stmt->get_source_range().begin ) );
            m_painter.paint_into( m_out, kind, kind_style );
            m_out += ' ';
            m_painter.paint_into( m_out, std::format( "<{}:{}>", line, column ), location_style );
        }
    };

    std::string dump( const std::span< const FunctionDecl > functions, const support::SourceManager& sources,
                      const support::Painter& painter )
    {
        Dumper dumper { sources, painter };
        for ( const auto& function : functions ) dumper.function( function );
        return dumper.finish();
    }
} // namespace taihu::ast
