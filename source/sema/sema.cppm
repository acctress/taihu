export module taihu.sema;
import std;
import taihu.support;
import taihu.lex;
import taihu.ast;

export namespace taihu::sema
{
    class Sema
    {
    public:
        Sema( ast::ASTCtx& ctx, support::DiagnosticEngine& diags ) : m_ctx { ctx }, m_diags { diags } { }

        void                                             enter_scope();
        void                                             leave_scope();
        [[nodiscard]] std::vector< const ast::VarDecl* > take_locals();
        [[nodiscard]] const ast::VarDecl* declare( const support::Symbol* name, support::SourceRange range, ast::QualType type );

        [[nodiscard]] const ast::Expr* name( const support::Symbol* name, support::SourceRange range ) const;
        [[nodiscard]] const ast::Expr* character( support::SourceRange range, std::string_view spelling, lex::Encoding encoding ) const;
        [[nodiscard]] const ast::Expr* cast( support::SourceLocation begin, ast::QualType type, const ast::Expr* operand ) const;
        [[nodiscard]] const ast::Expr* assign( support::SourceRange range, const ast::Expr* target, const ast::Expr* value,
                                               bool gives_old_value = false ) const;
        [[nodiscard]] const ast::Expr* step( support::SourceRange range, ast::BinaryOp op, const ast::Expr* target,
                                             bool gives_old_value ) const;

        [[nodiscard]] const ast::Expr* integer( support::SourceRange range, std::uint64_t value,
                                                const lex::NumericLitParser& literal ) const;
        [[nodiscard]] const ast::Expr* unary( support::SourceLocation begin, ast::UnaryOp op, const ast::Expr* operand ) const;
        [[nodiscard]] const ast::Expr* binary( ast::BinaryOp op, const ast::Expr* lhs, const ast::Expr* rhs ) const;
        [[nodiscard]] const ast::Expr* conditional( const ast::Expr* condition, const ast::Expr* yes, const ast::Expr* no ) const;
        [[nodiscard]] const ast::Expr* convert( const ast::Expr* expr, ast::QualType type ) const;

    private:
        ast::ASTCtx&                       m_ctx;
        support::DiagnosticEngine&         m_diags;
        std::vector< const ast::VarDecl* > m_locals;
        std::vector< const ast::VarDecl* > m_visible;
        std::vector< std::size_t >         m_scopes;

        [[nodiscard]] const ast::Expr* promote( const ast::Expr* expr ) const;
        [[nodiscard]] ast::QualType    common_type( ast::QualType a, ast::QualType b ) const;
    };

    void Sema::enter_scope()
    { m_scopes.push_back( m_visible.size() ); }

    void Sema::leave_scope()
    {
        m_visible.resize( m_scopes.back() );
        m_scopes.pop_back();
    }

    std::vector< const ast::VarDecl* > Sema::take_locals()
    { return std::exchange( m_locals, {} ); }

    const ast::VarDecl* Sema::declare( const support::Symbol* name, const support::SourceRange range, const ast::QualType type )
    {
        const auto scope = m_visible | std::views::drop( m_scopes.back() );
        if ( const auto found = std::ranges::find( scope, name, &ast::VarDecl::name ); found != scope.end() )
        {
            m_diags.report( support::DiagnosticId::already_declared, name->text )
                .primary( range, "declared again here" )
                .secondary( ( *found )->range, "first declared here" );
            return nullptr;
        }

        const auto* decl = m_ctx.create< ast::VarDecl >( name, range, type, m_locals.size() );
        m_locals.push_back( decl );
        m_visible.push_back( decl );
        return decl;
    }

    const ast::Expr* Sema::name( const support::Symbol* name, const support::SourceRange range ) const
    {
        for ( const auto* decl : m_visible | std::views::reverse )
            if ( decl->name == name ) return m_ctx.create< ast::DeclRefExpr >( range, decl );

        m_diags.report( support::DiagnosticId::undeclared_identifier, name->text ).primary( range );
        return nullptr;
    }

    const ast::Expr* Sema::character( const support::SourceRange range, const std::string_view spelling,
                                      const lex::Encoding encoding ) const
    {
        const auto type = [ & ]
        {
            switch ( encoding )
            {
                case lex::Encoding::utf8: return m_ctx.char8_ty;
                case lex::Encoding::utf16: return m_ctx.char16_ty;
                case lex::Encoding::utf32: return m_ctx.char32_ty;
                case lex::Encoding::wide: return m_ctx.wide_char_ty;
                default: return m_ctx.int_ty;
            }
        }();

        const bool plain = encoding == lex::Encoding::none;
        const auto units
            = lex::decode_literal( lex::literal_body( spelling ), plain ? 8 : static_cast< int >( m_ctx.get_type_size( type ) ) );

        if ( units.size() > 1 )
        {
            m_diags.report( support::DiagnosticId::unsupported_literal, "constants with more than one character" ).primary( range );
            return nullptr;
        }

        std::uint64_t value = units.empty() ? 0 : units.front();
        if ( plain && m_ctx.char_ty->is_signed_int_type() )
            value = static_cast< std::uint64_t >( std::int64_t { static_cast< std::int8_t >( value ) } );
        return m_ctx.create< ast::IntegerLiteral >( range, value, type );
    }

    const ast::Expr* Sema::cast( const support::SourceLocation begin, const ast::QualType type, const ast::Expr* operand ) const
    {
        return m_ctx.create< ast::ExplicitCastExpr >( support::SourceRange { begin, operand->get_source_range().end }, operand,
                                                      type.get_unqualified_type() );
    }

    const ast::Expr* Sema::assign( const support::SourceRange range, const ast::Expr* target, const ast::Expr* value,
                                   const bool gives_old_value ) const
    {
        const auto* ref = ast::dyn_cast< ast::DeclRefExpr >( target );
        if ( !ref )
        {
            m_diags.report( support::DiagnosticId::not_assignable ).primary( target->get_source_range(), "this is not a variable" );
            return nullptr;
        }

        if ( const auto* decl = ref->get_decl(); decl->type.is_const_qualified() )
        {
            m_diags.report( support::DiagnosticId::assign_to_const, decl->name->text )
                .primary( target->get_source_range(), "assigned here" )
                .secondary( decl->range, "declared here" );
            return nullptr;
        }

        return m_ctx.create< ast::AssignExpr >( range, ref, convert( value, ref->get_type() ), gives_old_value );
    }

    const ast::Expr* Sema::step( const support::SourceRange range, const ast::BinaryOp op, const ast::Expr* target,
                                 const bool gives_old_value ) const
    {
        const auto* one = m_ctx.create< ast::IntegerLiteral >( range, 1, m_ctx.int_ty );
        return assign( range, target, binary( op, target, one ), gives_old_value );
    }

    const ast::Expr* Sema::integer( support::SourceRange range, std::uint64_t value, const lex::NumericLitParser& literal ) const
    {
        const std::array signed_tys { m_ctx.int_ty, m_ctx.long_ty, m_ctx.long_long_ty };
        const auto       first = literal.is_long_long ? 2uz : literal.is_long ? 1uz : 0uz;

        for ( auto i { first }; i < signed_tys.size(); ++i )
        {
            const auto ty  = signed_tys[ i ];
            const auto max = ~std::uint64_t {} >> ( 64 - m_ctx.get_type_size( ty ) );

            if ( !literal.is_unsigned && value <= max >> 1 ) return m_ctx.create< ast::IntegerLiteral >( range, value, ty );
            if ( ( literal.is_unsigned || literal.radix != 10 ) && value <= max )
                return m_ctx.create< ast::IntegerLiteral >( range, value, m_ctx.get_corresponding_unsigned_type( ty ) );
        }

        return nullptr;
    }

    const ast::Expr* Sema::unary( const support::SourceLocation begin, ast::UnaryOp op, const ast::Expr* operand ) const
    {
        const support::SourceRange range { begin, operand->get_source_range().end };
        if ( op == ast::UnaryOp::logical_not ) return m_ctx.create< ast::UnaryOperator >( range, op, operand, m_ctx.int_ty );

        operand = promote( operand );
        return m_ctx.create< ast::UnaryOperator >( range, op, operand, operand->get_type() );
    }

    const ast::Expr* Sema::binary( ast::BinaryOp op, const ast::Expr* lhs, const ast::Expr* rhs ) const
    {
        using enum ast::BinaryOp;

        const support::SourceRange range { lhs->get_source_range().begin, rhs->get_source_range().end };
        if ( op == comma ) return m_ctx.create< ast::BinaryOperator >( range, op, lhs, rhs, rhs->get_type() );
        if ( op == logical_and || op == logical_or ) return m_ctx.create< ast::BinaryOperator >( range, op, lhs, rhs, m_ctx.int_ty );

        if ( op == shl || op == shr )
        {
            lhs = promote( lhs );
            return m_ctx.create< ast::BinaryOperator >( range, op, lhs, promote( rhs ), lhs->get_type() );
        }

        const auto common   = common_type( lhs->get_type(), rhs->get_type() );
        const bool compares = op >= lt && op <= ne;
        return m_ctx.create< ast::BinaryOperator >( range, op, convert( lhs, common ), convert( rhs, common ),
                                                    compares ? m_ctx.int_ty : common );
    }

    const ast::Expr* Sema::conditional( const ast::Expr* condition, const ast::Expr* yes, const ast::Expr* no ) const
    {
        const support::SourceRange range { condition->get_source_range().begin, no->get_source_range().end };
        const auto                 common = common_type( yes->get_type(), no->get_type() );
        return m_ctx.create< ast::ConditionalOperator >( range, condition, convert( yes, common ), convert( no, common ), common );
    }

    const ast::Expr* Sema::convert( const ast::Expr* expr, const ast::QualType type ) const
    {
        if ( expr->get_type().get_type_ptr() == type.get_type_ptr() ) return expr;
        return m_ctx.create< ast::ImplicitCastExpr >( expr, type );
    }

    const ast::Expr* Sema::promote( const ast::Expr* expr ) const
    {
        const auto type = expr->get_type();
        return m_ctx.is_promotable_integer_type( type ) ? convert( expr, m_ctx.get_promoted_integer_type( type ) ) : expr;
    }

    ast::QualType Sema::common_type( ast::QualType a, ast::QualType b ) const
    {
        if ( m_ctx.is_promotable_integer_type( a ) ) a = m_ctx.get_promoted_integer_type( a );
        if ( m_ctx.is_promotable_integer_type( b ) ) b = m_ctx.get_promoted_integer_type( b );

        const auto rank_a = m_ctx.get_integer_rank( a );
        const auto rank_b = m_ctx.get_integer_rank( b );
        if ( a->is_signed_int_type() == b->is_signed_int_type() ) return rank_a >= rank_b ? a : b;

        const bool a_signed      = a->is_signed_int_type();
        const auto signed_type   = a_signed ? a : b;
        const auto unsigned_type = a_signed ? b : a;

        if ( m_ctx.get_integer_rank( unsigned_type ) >= m_ctx.get_integer_rank( signed_type ) ) return unsigned_type;
        if ( m_ctx.get_type_size( signed_type ) > m_ctx.get_type_size( unsigned_type ) ) return signed_type;
        return m_ctx.get_corresponding_unsigned_type( signed_type );
    }
} // namespace taihu::sema
