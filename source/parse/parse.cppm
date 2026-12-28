export module taihu.parse;
import std;
import taihu.support;
import taihu.lex;
import taihu.pp;
import taihu.ast;
import taihu.sema;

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
        sema::Sema                 m_sema;
        const support::Symbol*     m_int {};
        const support::Symbol*     m_void {};
        const support::Symbol*     m_return {};
        lex::Token                 m_token {};
        support::SourceRange       m_previous {};

        void               advance();
        [[nodiscard]] bool at( const support::Symbol* kw ) const;
        [[nodiscard]] bool at_name() const;
        bool               expect( lex::TokenKind kind, std::string_view text );
        bool               expect( const support::Symbol* kw );

        std::optional< ast::FunctionDecl > function();
        const ast::Stmt*                   statement();
        const ast::Expr*                   expression();
        const ast::Expr*                   binary( int min );
        const ast::Expr*                   unary();
        const ast::Expr*                   primary();
        const ast::Expr*                   number();
    };

    [[nodiscard]] std::optional< ast::UnaryOp > unary_op( const lex::TokenKind kind ) noexcept
    {
        using enum lex::TokenKind;
        switch ( kind )
        {
            case plus: return ast::UnaryOp::plus;
            case minus: return ast::UnaryOp::minus;
            case tilde: return ast::UnaryOp::bit_not;
            case exclaim: return ast::UnaryOp::logical_not;
            default: return std::nullopt;
        }
    }

    [[nodiscard]] ast::BinaryOp binary_op( const lex::TokenKind kind ) noexcept
    {
        using enum lex::TokenKind;
        switch ( kind )
        {
            case star: return ast::BinaryOp::mul;
            case slash: return ast::BinaryOp::div;
            case percent: return ast::BinaryOp::rem;
            case plus: return ast::BinaryOp::add;
            case minus: return ast::BinaryOp::sub;
            case less_less: return ast::BinaryOp::shl;
            case greater_greater: return ast::BinaryOp::shr;
            case less: return ast::BinaryOp::lt;
            case greater: return ast::BinaryOp::gt;
            case less_equal: return ast::BinaryOp::le;
            case greater_equal: return ast::BinaryOp::ge;
            case equal_equal: return ast::BinaryOp::eq;
            case exclaim_equal: return ast::BinaryOp::ne;
            case amp: return ast::BinaryOp::bit_and;
            case caret: return ast::BinaryOp::bit_xor;
            case pipe: return ast::BinaryOp::bit_or;
            case amp_amp: return ast::BinaryOp::logical_and;
            case pipe_pipe: return ast::BinaryOp::logical_or;
            default: std::unreachable();
        }
    }

    Parser::Parser( pp::Preprocessor& preprocessor, ast::ASTCtx& ctx, support::DiagnosticEngine& diags, support::Interner& interner ) :
        m_preprocessor { preprocessor },
        m_ctx { ctx },
        m_diags { diags },
        m_sema { ctx },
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
    {
        m_previous = m_token.range();
        m_token    = m_preprocessor.next();
    }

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

        m_diags.report( support::DiagnosticId::expected_token, text )
            .primary( m_previous, std::format( "expected `{}` after this", text ) )
            .secondary( m_token.range(), "found this instead" );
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

        return m_ctx.create< ast::ReturnStmt >( support::SourceRange { begin, end }, m_sema.convert( value, m_ctx.int_ty ) );
    }

    const ast::Expr* Parser::expression()
    {
        const auto* condition = binary( 1 );
        if ( !condition || !m_token.is( lex::TokenKind::question ) ) return condition;
        advance();

        const auto* yes = expression();
        if ( !yes || !expect( lex::TokenKind::colon, ":" ) ) return nullptr;

        const auto* no = expression();
        return no ? m_sema.conditional( condition, yes, no ) : nullptr;
    }

    const ast::Expr* Parser::binary( const int min )
    {
        const auto* lhs = unary();
        while ( lhs )
        {
            const auto kind  = m_token.kind;
            const auto level = pp::precedence( kind );
            if ( level == 0 || level < min ) break;
            advance();

            const auto* rhs = binary( level + 1 );
            lhs             = rhs ? m_sema.binary( binary_op( kind ), lhs, rhs ) : nullptr;
        }
        return lhs;
    }

    const ast::Expr* Parser::unary()
    {
        const auto op = unary_op( m_token.kind );
        if ( !op ) return primary();

        const auto begin = m_token.location;
        advance();

        const auto* operand = unary();
        return operand ? m_sema.unary( begin, *op, operand ) : nullptr;
    }

    const ast::Expr* Parser::primary()
    {
        if ( m_token.is( lex::TokenKind::pp_number ) ) return number();

        if ( m_token.is( lex::TokenKind::l_paren ) )
        {
            advance();
            const auto* inner = expression();
            return inner && expect( lex::TokenKind::r_paren, ")" ) ? inner : nullptr;
        }

        m_diags.report( support::DiagnosticId::expected_expression ).primary( m_token.range(), "found this instead" );
        return nullptr;
    }

    const ast::Expr* Parser::number()
    {
        using support::DiagnosticId;

        const auto range = m_token.range();

        const auto                  spelling = m_preprocessor.cleaned( m_token );
        const lex::NumericLitParser literal { spelling, range, m_diags };
        if ( literal.had_err ) return nullptr;

        if ( literal.is_floating_lit() )
        {
            m_diags.report( DiagnosticId::unsupported_literal, "floating constants" ).primary( range );
            return nullptr;
        }

        const auto value = literal.get_int_value();
        const auto* result = value ? m_sema.integer( range, *value, literal ) : nullptr;

        if ( !result )
        {
            m_diags.report( DiagnosticId::integer_too_large, spelling ).primary( range );
            return nullptr;
        }

        advance();
        return result;
    }
} // namespace taihu::parse
