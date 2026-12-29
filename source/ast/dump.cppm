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
            std::format_to( std::back_inserter( m_out ), " {} ", function.name->text );
            m_painter.paint_into( m_out, std::format( "'{}'", function.prototype->as_string() ), type_style );
            m_out += '\n';
            block( function.body, "" );
        }

        [[nodiscard]] std::string finish()
        { return std::move( m_out ); }

    private:
        const support::SourceManager& m_sources;
        const support::Painter&       m_painter;
        std::string                   m_out;

        void block( const std::span< const Stmt* const > body, const std::string& indent )
        {
            for ( std::size_t i {}; i < body.size(); ++i ) stmt( body[ i ], indent, i + 1 == body.size() );
        }

        void stmt( const Stmt* stmt, const std::string& indent, const bool last )
        {
            m_out            += indent + ( last ? "`-" : "|-" );
            const auto below  = indent + ( last ? "  " : "| " );

            if ( !stmt )
            {
                m_out += "(none)\n";
                return;
            }

            if ( const auto* literal = dyn_cast< IntegerLiteral >( stmt ) )
                typed( "IntegerLiteral", literal,
                       literal->get_type()->is_signed_int_type() ? std::format( " {}", static_cast< std::int64_t >( literal->get_value() ) )
                                                                 : std::format( " {}", literal->get_value() ) );
            else if ( const auto* ref = dyn_cast< DeclRefExpr >( stmt ) )
                typed( "DeclRefExpr", ref, std::format( " {}", ref->get_decl()->name->text ) );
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
            else if ( const auto* cast = dyn_cast< CastExpr >( stmt ) )
            {
                typed( isa< ImplicitCastExpr >( cast ) ? "ImplicitCastExpr" : "ExplicitCastExpr", cast );
                this->stmt( cast->get_operand(), below, true );
            }
            else if ( const auto* assign = dyn_cast< AssignExpr >( stmt ) )
            {
                typed( "AssignExpr", assign, assign->gives_old_value() ? " old value" : "" );
                this->stmt( assign->get_target(), below, false );
                this->stmt( assign->get_value(), below, true );
            }
            else if ( const auto* call = dyn_cast< CallExpr >( stmt ) )
            {
                typed( "CallExpr", call, std::format( " {}", call->get_callee()->name->text ) );
                for ( const auto* arg : call->get_args() ) this->stmt( arg, below, arg == call->get_args().back() );
            }
            else if ( const auto* decl = dyn_cast< DeclStmt >( stmt ) )
            {
                head( "DeclStmt", stmt );
                m_out += ' ';
                m_painter.paint_into( m_out, std::format( "'{}'", decl->get_decl()->type.as_string() ), type_style );
                std::format_to( std::back_inserter( m_out ), " {}\n", decl->get_decl()->name->text );
                if ( decl->get_init() ) this->stmt( decl->get_init(), below, true );
            }
            else if ( const auto* compound = dyn_cast< CompoundStmt >( stmt ) )
            {
                head( "CompoundStmt", stmt );
                m_out += '\n';
                block( compound->get_body(), below );
            }
            else if ( isa< NullStmt >( stmt ) )
            {
                head( "NullStmt", stmt );
                m_out += '\n';
            }
            else if ( const auto* branch = dyn_cast< IfStmt >( stmt ) )
            {
                head( "IfStmt", stmt );
                m_out += '\n';
                this->stmt( branch->get_condition(), below, false );
                this->stmt( branch->get_yes(), below, !branch->get_no() );
                if ( branch->get_no() ) this->stmt( branch->get_no(), below, true );
            }
            else if ( const auto* loop = dyn_cast< LoopStmt >( stmt ) )
            {
                const auto& [ init, condition, step, body ] = loop->get_parts();
                head( support::enum_name( loop->get_kind() ), stmt );
                m_out += '\n';
                if ( loop->get_kind() == Loop::for_loop ) this->stmt( init, below, false );
                this->stmt( condition, below, false );
                if ( loop->get_kind() == Loop::for_loop ) this->stmt( step, below, false );
                this->stmt( body, below, true );
            }
            else if ( const auto* jump = dyn_cast< JumpStmt >( stmt ) )
            {
                head( support::enum_name( jump->get_kind() ), stmt );
                m_out += '\n';
            }
            else if ( const auto* ret = dyn_cast< ReturnStmt >( stmt ) )
            {
                head( "ReturnStmt", stmt );
                m_out += '\n';
                if ( ret->get_value() ) this->stmt( ret->get_value(), below, true );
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
