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
            m_out += indent + ( last ? "`-" : "|-" );

            if ( const auto* literal = dyn_cast< IntegerLiteral >( stmt ) )
            {
                head( "IntegerLiteral", stmt );
                m_out += ' ';
                m_painter.paint_into( m_out, std::format( "'{}'", literal->get_type().as_string() ), type_style );
                std::format_to( std::back_inserter( m_out ), " {}\n", literal->get_value() );
            }
            else if ( const auto* ret = dyn_cast< ReturnStmt >( stmt ) )
            {
                head( "ReturnStmt", stmt );
                m_out += '\n';
                this->stmt( ret->get_value(), indent + ( last ? "  " : "| " ), true );
            }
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
