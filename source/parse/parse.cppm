export module taihu.parse;
export import :keyword;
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
        Keywords                   m_keywords;
        lex::Token                 m_token {};
        Keyword                    m_keyword {};
        support::SourceRange       m_previous {};
        std::size_t                m_loops {};

        void               advance();
        [[nodiscard]] bool at_name() const;
        [[nodiscard]] bool at_type() const;
        bool               accept( lex::TokenKind kind );
        bool               expect( lex::TokenKind kind, std::string_view text );
        bool               expect( Keyword keyword );
        bool               expect_name();

        bool                           function( std::vector< ast::FunctionDecl >& functions );
        bool                           parameters();
        bool                           block( std::vector< const ast::Stmt* >& body );
        bool                           declaration( std::vector< const ast::Stmt* >& body );
        std::optional< ast::QualType > type();
        const ast::CompoundStmt*       compound( support::SourceLocation begin, std::span< const ast::Stmt* const > body );
        const ast::Stmt*               statement();
        const ast::Stmt*               if_statement();
        const ast::Stmt*               while_loop();
        const ast::Stmt*               do_loop();
        const ast::Stmt*               for_loop();
        const ast::Stmt*               loop_body();
        const ast::Stmt*               jump( ast::Jump kind );
        const ast::Stmt*               return_statement();
        const ast::Expr*               condition();
        const ast::Expr*               expression();
        const ast::Expr*               assignment();
        const ast::Expr*               conditional();
        const ast::Expr*               binary( int min );
        const ast::Expr*               unary();
        const ast::Expr*               parenthesised();
        const ast::Expr*               postfix( const ast::Expr* expr );
        const ast::Expr*               primary();
        const ast::Expr*               call( const lex::Token& name );
        const ast::Expr*               number();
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

    [[nodiscard]] std::optional< ast::BinaryOp > compound_op( const lex::TokenKind kind ) noexcept
    {
        using enum lex::TokenKind;
        switch ( kind )
        {
            case star_equal: return ast::BinaryOp::mul;
            case slash_equal: return ast::BinaryOp::div;
            case percent_equal: return ast::BinaryOp::rem;
            case plus_equal: return ast::BinaryOp::add;
            case minus_equal: return ast::BinaryOp::sub;
            case less_less_equal: return ast::BinaryOp::shl;
            case greater_greater_equal: return ast::BinaryOp::shr;
            case amp_equal: return ast::BinaryOp::bit_and;
            case caret_equal: return ast::BinaryOp::bit_xor;
            case pipe_equal: return ast::BinaryOp::bit_or;
            default: return std::nullopt;
        }
    }

    [[nodiscard]] std::optional< ast::BinaryOp > step_op( const lex::TokenKind kind ) noexcept
    {
        if ( kind == lex::TokenKind::plus_plus ) return ast::BinaryOp::add;
        if ( kind == lex::TokenKind::minus_minus ) return ast::BinaryOp::sub;
        return std::nullopt;
    }

    Parser::Parser( pp::Preprocessor& preprocessor, ast::ASTCtx& ctx, support::DiagnosticEngine& diags, support::Interner& interner ) :
        m_preprocessor { preprocessor },
        m_ctx { ctx },
        m_diags { diags },
        m_sema { ctx, diags },
        m_keywords { interner }
    { advance(); }

    std::vector< ast::FunctionDecl > Parser::parse()
    {
        std::vector< ast::FunctionDecl > functions;
        while ( !m_token.is( lex::TokenKind::eof ) )
            if ( !function( functions ) ) break;

        return functions;
    }

    void Parser::advance()
    {
        m_previous = m_token.range();
        m_token    = m_preprocessor.next();
        m_keyword  = m_token.is( lex::TokenKind::identifier ) ? m_keywords.find( m_token.symbol ) : Keyword::none;
    }

    bool Parser::at_name() const
    { return m_token.is( lex::TokenKind::identifier ) && m_keyword == Keyword::none; }

    bool Parser::at_type() const
    { return m_keyword >= Keyword::const_ && m_keyword <= Keyword::void_; }

    bool Parser::accept( const lex::TokenKind kind )
    {
        if ( !m_token.is( kind ) ) return false;
        advance();
        return true;
    }

    bool Parser::expect( const lex::TokenKind kind, std::string_view text )
    {
        if ( accept( kind ) ) return true;

        m_diags.report( support::DiagnosticId::expected_token, text )
            .primary( m_previous, std::format( "expected `{}` after this", text ) )
            .secondary( m_token.range(), "found this instead" );
        return false;
    }

    bool Parser::expect( const Keyword keyword )
    {
        if ( m_keyword == keyword )
        {
            advance();
            return true;
        }

        m_diags.report( support::DiagnosticId::expected_token, support::enum_name( keyword ) )
            .primary( m_token.range(), "found this instead" );
        return false;
    }

    bool Parser::expect_name()
    {
        if ( at_name() ) return true;

        m_diags.report( support::DiagnosticId::expected_name ).primary( m_token.range(), "found this instead" );
        return false;
    }

    bool Parser::function( std::vector< ast::FunctionDecl >& functions )
    {
        const auto result = type();
        if ( !result || !expect_name() ) return false;

        const auto name = m_token;
        advance();

        m_sema.enter_scope();
        if ( !expect( lex::TokenKind::l_paren, "(" ) || !parameters() ) return false;

        const bool        defines = accept( lex::TokenKind::l_brace );
        ast::FunctionDecl function { .name = name.symbol, .prototype = m_sema.function( name.symbol, name.range(), *result, defines ) };
        if ( !function.prototype || ( defines && !block( function.body ) ) ) return false;

        m_sema.leave_scope();
        function.locals = m_sema.take_locals();
        if ( !defines ) return expect( lex::TokenKind::semi, ";" );

        functions.push_back( std::move( function ) );
        return true;
    }

    bool Parser::parameters()
    {
        if ( accept( lex::TokenKind::r_paren ) ) return true;

        for ( bool first = true; first || accept( lex::TokenKind::comma ); first = false )
        {
            const auto begin    = m_token.location;
            const auto declared = type();
            if ( !declared ) return false;
            const bool plain_void = ( *declared )->is_void_type() && declared->get_cvr_quals() == 0;
            if ( first && plain_void && accept( lex::TokenKind::r_paren ) ) return true;

            const auto* name = at_name() ? m_token.symbol : nullptr;
            if ( name ) advance();
            if ( !m_sema.declare( name, { begin, m_previous.end }, *declared ) ) return false;
        }
        return expect( lex::TokenKind::r_paren, ")" );
    }

    bool Parser::block( std::vector< const ast::Stmt* >& body )
    {
        while ( !m_token.is( lex::TokenKind::r_brace ) && !m_token.is( lex::TokenKind::eof ) )
        {
            if ( at_type() )
            {
                if ( !declaration( body ) ) return false;
                continue;
            }

            const auto* parsed = statement();
            if ( !parsed ) return false;
            body.push_back( parsed );
        }
        return expect( lex::TokenKind::r_brace, "}" );
    }

    bool Parser::declaration( std::vector< const ast::Stmt* >& body )
    {
        const auto declared = type();
        if ( !declared ) return false;

        do
        {
            if ( !expect_name() ) return false;

            const auto* decl = m_sema.declare( m_token.symbol, m_token.range(), *declared );
            if ( !decl ) return false;
            advance();

            const ast::Expr* init {};
            if ( accept( lex::TokenKind::equal ) )
            {
                init = assignment();
                if ( !init ) return false;
                init = m_sema.convert( init, declared->get_unqualified_type() );
                if ( !init ) return false;
            }
            body.push_back( m_ctx.create< ast::DeclStmt >( decl, init ) );
        } while ( accept( lex::TokenKind::comma ) );

        return expect( lex::TokenKind::semi, ";" );
    }

    std::optional< ast::QualType > Parser::type()
    {
        constexpr auto t_bool     = 1ull << 0;
        constexpr auto t_char     = 1ull << 8;
        constexpr auto t_short    = 1ull << 16;
        constexpr auto t_int      = 1ull << 24;
        constexpr auto t_long     = 1ull << 32;
        constexpr auto t_signed   = 1ull << 40;
        constexpr auto t_unsigned = 1ull << 48;
        constexpr auto t_void     = 1ull << 56;

        if ( !at_type() )
        {
            m_diags.report( support::DiagnosticId::expected_type ).primary( m_token.range(), "found this instead" );
            return std::nullopt;
        }

        const auto    begin = m_token.location;
        std::uint64_t words {};
        bool          is_const {};

        for ( ; at_type(); advance() ) switch ( m_keyword )
            {
                case Keyword::const_: is_const = true; break;
                case Keyword::bool_:
                case Keyword::old_bool: words += t_bool; break;
                case Keyword::char_: words += t_char; break;
                case Keyword::short_: words += t_short; break;
                case Keyword::int_: words += t_int; break;
                case Keyword::long_: words += t_long; break;
                case Keyword::signed_: words += t_signed; break;
                case Keyword::void_: words += t_void; break;
                default: words += t_unsigned; break;
            }

        const auto named = [ & ]() -> ast::QualType
        {
            switch ( words )
            {
                case t_void: return m_ctx.void_ty;
                case t_bool: return m_ctx.bool_ty;
                case t_char: return m_ctx.char_ty;
                case t_signed + t_char: return m_ctx.signed_char_ty;
                case t_unsigned + t_char: return m_ctx.unsigned_char_ty;
                case t_short:
                case t_short + t_int:
                case t_signed + t_short:
                case t_signed + t_short + t_int: return m_ctx.short_ty;
                case t_unsigned + t_short:
                case t_unsigned + t_short + t_int: return m_ctx.unsigned_short_ty;
                case t_int:
                case t_signed:
                case t_signed + t_int: return m_ctx.int_ty;
                case t_unsigned:
                case t_unsigned + t_int: return m_ctx.unsigned_int_ty;
                case t_long:
                case t_long + t_int:
                case t_signed + t_long:
                case t_signed + t_long + t_int: return m_ctx.long_ty;
                case t_unsigned + t_long:
                case t_unsigned + t_long + t_int: return m_ctx.unsigned_long_ty;
                case 2 * t_long:
                case 2 * t_long + t_int:
                case t_signed + 2 * t_long:
                case t_signed + 2 * t_long + t_int: return m_ctx.long_long_ty;
                case t_unsigned + 2 * t_long:
                case t_unsigned + 2 * t_long + t_int: return m_ctx.unsigned_long_long_ty;
                default: return {};
            }
        }();

        if ( named.is_null() )
        {
            m_diags.report( support::DiagnosticId::invalid_type ).primary( { begin, m_previous.end } );
            return std::nullopt;
        }
        return is_const ? named.with_const() : named;
    }

    const ast::CompoundStmt* Parser::compound( const support::SourceLocation begin, const std::span< const ast::Stmt* const > body )
    {
        const auto stored = m_ctx.allocate_array< const ast::Stmt* >( body.size() );
        std::ranges::copy( body, stored.begin() );
        return m_ctx.create< ast::CompoundStmt >( support::SourceRange { begin, m_previous.end }, stored );
    }

    const ast::Stmt* Parser::statement()
    {
        const auto begin = m_token.location;

        switch ( m_keyword )
        {
            case Keyword::if_: return if_statement();
            case Keyword::while_: return while_loop();
            case Keyword::do_: return do_loop();
            case Keyword::for_: return for_loop();
            case Keyword::break_: return jump( ast::Jump::break_jump );
            case Keyword::continue_: return jump( ast::Jump::continue_jump );
            case Keyword::return_: return return_statement();
            default: break;
        }

        if ( accept( lex::TokenKind::semi ) ) return m_ctx.create< ast::NullStmt >( m_previous );

        if ( accept( lex::TokenKind::l_brace ) )
        {
            std::vector< const ast::Stmt* > body;
            m_sema.enter_scope();
            if ( !block( body ) ) return nullptr;
            m_sema.leave_scope();
            return compound( begin, body );
        }

        const auto* value = expression();
        return value && expect( lex::TokenKind::semi, ";" ) ? value : nullptr;
    }

    const ast::Stmt* Parser::return_statement()
    {
        const auto begin = m_token.location;
        advance();

        const ast::Expr* value {};
        if ( !accept( lex::TokenKind::semi ) )
        {
            value = expression();
            if ( !value || !expect( lex::TokenKind::semi, ";" ) ) return nullptr;
        }
        return m_sema.returns( { begin, m_previous.end }, value );
    }

    const ast::Stmt* Parser::if_statement()
    {
        const auto begin = m_token.location;
        advance();

        const auto* test = condition();
        if ( !test ) return nullptr;

        const auto* yes = statement();
        if ( !yes ) return nullptr;

        const ast::Stmt* no {};
        if ( m_keyword == Keyword::else_ )
        {
            advance();
            no = statement();
            if ( !no ) return nullptr;
        }
        return m_ctx.create< ast::IfStmt >( support::SourceRange { begin, m_previous.end }, test, yes, no );
    }

    const ast::Stmt* Parser::while_loop()
    {
        const auto begin = m_token.location;
        advance();

        const auto* test = condition();
        if ( !test ) return nullptr;

        const auto* body = loop_body();
        if ( !body ) return nullptr;

        const support::SourceRange range { begin, m_previous.end };
        return m_ctx.create< ast::LoopStmt >( range, ast::Loop::while_loop, ast::LoopParts { .condition = test, .body = body } );
    }

    const ast::Stmt* Parser::do_loop()
    {
        const auto begin = m_token.location;
        advance();

        const auto* body = loop_body();
        if ( !body || !expect( Keyword::while_ ) ) return nullptr;

        const auto* test = condition();
        if ( !test || !expect( lex::TokenKind::semi, ";" ) ) return nullptr;

        const support::SourceRange range { begin, m_previous.end };
        return m_ctx.create< ast::LoopStmt >( range, ast::Loop::do_loop, ast::LoopParts { .condition = test, .body = body } );
    }

    const ast::Stmt* Parser::for_loop()
    {
        const auto begin = m_token.location;
        advance();
        if ( !expect( lex::TokenKind::l_paren, "(" ) ) return nullptr;

        m_sema.enter_scope();
        ast::LoopParts parts;

        if ( at_type() )
        {
            const auto                      first = m_token.location;
            std::vector< const ast::Stmt* > declared;
            if ( !declaration( declared ) ) return nullptr;
            parts.init = compound( first, declared );
        }
        else if ( !accept( lex::TokenKind::semi ) )
        {
            parts.init = expression();
            if ( !parts.init || !expect( lex::TokenKind::semi, ";" ) ) return nullptr;
        }

        if ( !accept( lex::TokenKind::semi ) )
        {
            parts.condition = expression();
            if ( !parts.condition || !m_sema.has_value( parts.condition ) || !expect( lex::TokenKind::semi, ";" ) ) return nullptr;
        }

        if ( !accept( lex::TokenKind::r_paren ) )
        {
            parts.step = expression();
            if ( !parts.step || !expect( lex::TokenKind::r_paren, ")" ) ) return nullptr;
        }

        parts.body = loop_body();
        if ( !parts.body ) return nullptr;

        m_sema.leave_scope();
        return m_ctx.create< ast::LoopStmt >( support::SourceRange { begin, m_previous.end }, ast::Loop::for_loop, parts );
    }

    const ast::Stmt* Parser::loop_body()
    {
        ++m_loops;
        const auto* body = statement();
        --m_loops;
        return body;
    }

    const ast::Stmt* Parser::jump( const ast::Jump kind )
    {
        const auto word = m_token;
        advance();

        if ( m_loops == 0 )
        {
            m_diags.report( support::DiagnosticId::outside_loop, word.symbol->text ).primary( word.range() );
            return nullptr;
        }
        return expect( lex::TokenKind::semi, ";" ) ? m_ctx.create< ast::JumpStmt >( word.range(), kind ) : nullptr;
    }

    const ast::Expr* Parser::condition()
    {
        if ( !expect( lex::TokenKind::l_paren, "(" ) ) return nullptr;

        const auto* test = expression();
        return test && m_sema.has_value( test ) && expect( lex::TokenKind::r_paren, ")" ) ? test : nullptr;
    }

    const ast::Expr* Parser::expression()
    {
        const auto* value = assignment();
        while ( value && accept( lex::TokenKind::comma ) )
        {
            const auto* next = assignment();
            value            = next ? m_sema.binary( ast::BinaryOp::comma, value, next ) : nullptr;
        }
        return value;
    }

    const ast::Expr* Parser::assignment()
    {
        const auto* target = conditional();
        if ( !target ) return nullptr;

        const auto kind = m_token.kind;
        const auto op   = compound_op( kind );
        if ( !op && kind != lex::TokenKind::equal ) return target;
        advance();

        const auto* value = assignment();
        if ( !value ) return nullptr;

        const support::SourceRange range { target->get_source_range().begin, value->get_source_range().end };
        return m_sema.assign( range, target, op ? m_sema.binary( *op, target, value ) : value );
    }



    const ast::Expr* Parser::conditional()
    {
        const auto* condition = binary( 1 );
        if ( !condition || !m_token.is( lex::TokenKind::question ) ) return condition;
        advance();

        const auto* yes = expression();
        if ( !yes || !expect( lex::TokenKind::colon, ":" ) ) return nullptr;

        const auto* no = conditional();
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
        const auto op   = unary_op( m_token.kind );
        const auto step = step_op( m_token.kind );
        if ( m_token.is( lex::TokenKind::l_paren ) ) return parenthesised();
        if ( !op && !step ) return postfix( primary() );

        const auto begin = m_token.location;
        advance();

        const auto* operand = unary();
        if ( !operand ) return nullptr;
        return op ? m_sema.unary( begin, *op, operand ) : m_sema.step( { begin, operand->get_source_range().end }, *step, operand, false );
    }

    const ast::Expr* Parser::parenthesised()
    {
        const auto begin = m_token.location;
        advance();

        if ( !at_type() )
        {
            const auto* inner = expression();
            return inner && expect( lex::TokenKind::r_paren, ")" ) ? postfix( inner ) : nullptr;
        }

        const auto target = type();
        if ( !target || !expect( lex::TokenKind::r_paren, ")" ) ) return nullptr;

        const auto* operand = unary();
        return operand ? m_sema.cast( begin, *target, operand ) : nullptr;
    }

    const ast::Expr* Parser::postfix( const ast::Expr* expr )
    {
        while ( expr )
        {
            const auto step = step_op( m_token.kind );
            if ( !step ) break;
            advance();
            expr = m_sema.step( { expr->get_source_range().begin, m_previous.end }, *step, expr, true );
        }
        return expr;
    }

    const ast::Expr* Parser::primary()
    {
        if ( m_token.is( lex::TokenKind::pp_number ) ) return number();

        if ( at_name() )
        {
            const auto name = m_token;
            advance();
            return accept( lex::TokenKind::l_paren ) ? call( name ) : m_sema.name( name.symbol, name.range() );
        }

        if ( m_token.is( lex::TokenKind::char_constant ) )
        {
            const auto token = m_token;
            advance();
            return m_sema.character( token.range(), m_preprocessor.cleaned( token ), token.encoding );
        }

        if ( m_keyword == Keyword::true_ || m_keyword == Keyword::false_ )
        {
            const std::uint64_t value = m_keyword == Keyword::true_;
            advance();
            return m_ctx.create< ast::IntegerLiteral >( m_previous, value, m_ctx.bool_ty );
        }

        m_diags.report( support::DiagnosticId::expected_expression ).primary( m_token.range(), "found this instead" );
        return nullptr;
    }

    const ast::Expr* Parser::call( const lex::Token& name )
    {
        std::vector< const ast::Expr* > args;
        if ( !accept( lex::TokenKind::r_paren ) )
        {
            do
            {
                args.push_back( assignment() );
                if ( !args.back() ) return nullptr;
            } while ( accept( lex::TokenKind::comma ) );
            if ( !expect( lex::TokenKind::r_paren, ")" ) ) return nullptr;
        }
        return m_sema.call( name.symbol, name.range(), m_previous.end, args );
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

        const auto  value  = literal.get_int_value();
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
