export module taihu.parse;
import std;
import taihu.support;
import taihu.lex;
import taihu.pp;
import taihu.ast;

export namespace taihu::parse
{
    class Parser
    {
    public:
        Parser( pp::Preprocessor& preprocessor, ast::ASTCtx& ctx, support::DiagnosticEngine& diags, support::Interner& interner );

        [[nodiscard]] std::vector< ast::FunctionDecl > parse();

    private:
        pp::Preprocessor&          m_preprocessor;
        ast::ASTCtx&               m_ctx;
        support::DiagnosticEngine& m_diags;
        const support::Symbol*     m_int {};
        const support::Symbol*     m_void {};
        const support::Symbol*     m_return {};
        lex::Token                 m_token {};

        void               advance();
        [[nodiscard]] bool at( const support::Symbol* kw ) const;
        [[nodiscard]] bool at_name() const;
        bool               expect( lex::TokenKind kind, std::string_view text );
        bool               expect( const support::Symbol* kw );

        std::optional< ast::FunctionDecl > function();
        const ast::Stmt*                   statement();
        const ast::Expr*                   expression();
    };

    Parser::Parser( pp::Preprocessor& preprocessor, ast::ASTCtx& ctx, support::DiagnosticEngine& diags, support::Interner& interner ) :
        m_preprocessor { preprocessor },
        m_ctx { ctx },
        m_diags { diags },
        m_int { interner.intern( "int" ) },
        m_void { interner.intern( "void" ) },
        m_return { interner.intern( "return" ) }
    { advance(); }

    std::vector< ast::FunctionDecl > Parser::parse()
    {
        std::vector< ast::FunctionDecl > functions;
        while ( !m_token.is( lex::TokenKind::eof ) )
        {
            auto fn = function();
            if ( !fn ) break;
            functions.push_back( std::move( *fn ) );
        }

        return functions;
    }

    void Parser::advance()
    { m_token = m_preprocessor.next(); }

    bool Parser::at( const support::Symbol* kw ) const
    { return m_token.is( lex::TokenKind::identifier ) && m_token.symbol == kw; }

    bool Parser::at_name() const
    { return m_token.is( lex::TokenKind::identifier ) && !at( m_int ) && !at( m_void ) && !at( m_return ); }

    bool Parser::expect( const lex::TokenKind kind, std::string_view text )
    {
        if ( m_token.is( kind ) )
        {
            advance();
            return true;
        }

        m_diags.report( support::DiagnosticId::expected_token, text ).primary( m_token.range(), "found this instead" );
        return false;
    }

    bool Parser::expect( const support::Symbol* kw )
    {
        if ( at( kw ) )
        {
            advance();
            return true;
        }

        m_diags.report( support::DiagnosticId::expected_token, kw->text ).primary( m_token.range(), "found this instead" );
        return false;
    }

    std::optional< ast::FunctionDecl > Parser::function()
    {
        using lex::TokenKind;

        if ( !expect( m_int ) ) return std::nullopt;

        if ( !at_name() )
        {
            m_diags.report( support::DiagnosticId::expected_name ).primary( m_token.range(), "found this instead" );
            return std::nullopt;
        }

        ast::FunctionDecl function { .name = m_token.symbol };
        advance();

        if ( !expect( TokenKind::l_paren, "(" ) ) return std::nullopt;
        if ( at( m_void ) ) advance();
        if ( !expect( TokenKind::r_paren, ")" ) || !expect( TokenKind::l_brace, "{" ) ) return std::nullopt;

        while ( !m_token.is( TokenKind::r_brace ) )
        {
            const auto* parsed = statement();
            if ( !parsed ) return std::nullopt;
            function.body.push_back( parsed );
        }

        advance();
        return function;
    }

    const ast::Stmt* Parser::statement()
    {
        const auto begin = m_token.location;
        if ( !expect( m_return ) ) return nullptr;

        const auto* value = expression();
        const auto  end   = m_token.range().end;
        if ( !value || !expect( lex::TokenKind::semi, ";" ) ) return nullptr;

        return m_ctx.create< ast::ReturnStmt >( support::SourceRange { begin, end }, value );
    }

    const ast::Expr* Parser::expression()
    {
        using support::DiagnosticId;

        const auto range = m_token.range();
        if ( !m_token.is( lex::TokenKind::pp_number ) )
        {
            m_diags.report( DiagnosticId::expected_expression ).primary( range, "found this instead" );
            return nullptr;
        }

        const auto                  spelling = m_preprocessor.cleaned( m_token );
        const lex::NumericLitParser literal { spelling, range, m_diags };
        if ( literal.had_err ) return nullptr;

        if ( literal.is_floating_lit() )
        {
            m_diags.report( DiagnosticId::unsupported_literal, "floating constants" ).primary( range );
            return nullptr;
        }

        const auto value = literal.get_int_value();
        if ( !value )
        {
            m_diags.report( DiagnosticId::integer_too_large, spelling ).primary( range );
            return nullptr;
        }

        advance();
        return m_ctx.create< ast::IntegerLiteral >( range, *value, m_ctx.int_ty );
    }
} // namespace taihu::parse
