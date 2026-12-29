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
        [[nodiscard]] const ast::VarDecl*   declare( const support::Symbol* name, support::SourceRange range, ast::QualType type );
        [[nodiscard]] const ast::Prototype* function( const support::Symbol* name, support::SourceRange range, ast::QualType result,
                                                      bool defines );
        [[nodiscard]] const ast::Stmt*      returns( support::SourceRange range, const ast::Expr* value ) const;
        [[nodiscard]] bool                  has_value( const ast::Expr* expr ) const;
        [[nodiscard]] const ast::Expr*      call( const support::Symbol* name, support::SourceRange named, support::SourceLocation end,
                                                  std::span< const ast::Expr* const > args ) const;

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
        struct Function
        {
            const ast::Prototype*                 prototype {};
            std::optional< support::SourceRange > defined;
        };

        ast::ASTCtx&                                           m_ctx;
        support::DiagnosticEngine&                             m_diags;
        std::vector< const ast::VarDecl* >                     m_locals;
        std::vector< const ast::VarDecl* >                     m_visible;
        std::vector< std::size_t >                             m_scopes;
        std::unordered_map< const support::Symbol*, Function > m_functions;
        const ast::Prototype*                                  m_current {};

        [[nodiscard]] const ast::VarDecl* find( const support::Symbol* name ) const;
        [[nodiscard]] const ast::Expr*    promote( const ast::Expr* expr ) const;
        [[nodiscard]] ast::QualType       common_type( ast::QualType a, ast::QualType b ) const;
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
        if ( type->is_void_type() )
        {
            m_diags.report( support::DiagnosticId::void_variable ).primary( range );
            return nullptr;
        }

        const auto scope = m_visible | std::views::drop( m_scopes.back() );
        if ( const auto found = std::ranges::find( scope, name, &ast::VarDecl::name ); name && found != scope.end() )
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

    const ast::Prototype* Sema::function( const support::Symbol* name, const support::SourceRange range, const ast::QualType result,
                                          const bool defines )
    {
        const auto params = m_ctx.allocate_array< ast::QualType >( m_locals.size() );
        std::ranges::transform( m_locals, params.begin(),
                                []( const ast::VarDecl* param )
                                {
                                    return param->type.get_unqualified_type();
                                } );

        auto& [ prototype, defined ] = m_functions[ name ];
        if ( !prototype ) prototype = m_ctx.create< ast::Prototype >( name, range, result.get_unqualified_type(), params );

        const bool same = prototype->result.get_type_ptr() == result.get_type_ptr()
                       && std::ranges::equal( prototype->params, params, {}, &ast::QualType::get_type_ptr, &ast::QualType::get_type_ptr );
        if ( !same )
        {
            const ast::Prototype other { name, range, result.get_unqualified_type(), params };
            m_diags.report( support::DiagnosticId::conflicting_types, name->text )
                .primary( range, std::format( "this is `{}`", other.as_string() ) )
                .secondary( prototype->range, std::format( "this is `{}`", prototype->as_string() ) );
            return nullptr;
        }

        if ( defines && defined )
        {
            m_diags.report( support::DiagnosticId::already_defined, name->text )
                .primary( range, "defined again here" )
                .secondary( *defined, "first defined here" );
            return nullptr;
        }

        if ( defines ) defined = range;
        m_current = prototype;
        return prototype;
    }

    const ast::Stmt* Sema::returns( const support::SourceRange range, const ast::Expr* value ) const
    {
        const auto result = m_current->result;
        if ( result->is_void_type() != !value )
        {
            m_diags.report( support::DiagnosticId::wrong_return, m_current->name->text, result.as_string() )
                .primary( value ? value->get_source_range() : range, value ? "remove this value" : "add a value here" );
            return nullptr;
        }

        if ( value )
        {
            value = convert( value, result );
            if ( !value ) return nullptr;
        }
        return m_ctx.create< ast::ReturnStmt >( range, value );
    }

    bool Sema::has_value( const ast::Expr* expr ) const
    {
        if ( !expr->get_type()->is_void_type() ) return true;
        m_diags.report( support::DiagnosticId::no_value ).primary( expr->get_source_range() );
        return false;
    }

    const ast::Expr* Sema::call( const support::Symbol* name, const support::SourceRange named, const support::SourceLocation end,
                                 const std::span< const ast::Expr* const > args ) const
    {
        const auto* variable = find( name );
        const auto  found    = m_functions.find( name );
        if ( variable || found == m_functions.end() )
        {
            using enum support::DiagnosticId;
            m_diags.report( variable ? not_a_function : undeclared_identifier, name->text ).primary( named );
            return nullptr;
        }

        const auto* callee = found->second.prototype;
        if ( args.size() != callee->params.size() )
        {
            m_diags.report( support::DiagnosticId::wrong_argument_count, name->text )
                .primary( { named.begin, end }, std::format( "this passes {}", args.size() ) )
                .secondary( callee->range, std::format( "this takes {}", callee->params.size() ) );
            return nullptr;
        }

        const auto converted = m_ctx.allocate_array< const ast::Expr* >( args.size() );
        for ( std::size_t i {}; i < args.size(); ++i )
        {
            converted[ i ] = convert( args[ i ], callee->params[ i ] );
            if ( !converted[ i ] ) return nullptr;
        }
        return m_ctx.create< ast::CallExpr >( support::SourceRange { named.begin, end }, callee, converted );
    }

    const ast::VarDecl* Sema::find( const support::Symbol* name ) const
    {
        for ( const auto* decl : m_visible | std::views::reverse )
            if ( decl->name == name ) return decl;
        return nullptr;
    }

    const ast::Expr* Sema::name( const support::Symbol* name, const support::SourceRange range ) const
    {
        if ( const auto* decl = find( name ) ) return m_ctx.create< ast::DeclRefExpr >( range, decl );

        if ( m_functions.contains( name ) )
            m_diags.report( support::DiagnosticId::unsupported_literal, "function pointers" )
                .primary( range, std::format( "to call it, write `{}(...)`", name->text ) );
        else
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
        if ( !type->is_void_type() && !has_value( operand ) ) return nullptr;
        return m_ctx.create< ast::ExplicitCastExpr >( support::SourceRange { begin, operand->get_source_range().end }, operand,
                                                      type.get_unqualified_type() );
    }

    const ast::Expr* Sema::assign( const support::SourceRange range, const ast::Expr* target, const ast::Expr* value,
                                   const bool gives_old_value ) const
    {
        if ( !value ) return nullptr;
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

        const auto* converted = convert( value, ref->get_type() );
        return converted ? m_ctx.create< ast::AssignExpr >( range, ref, converted, gives_old_value ) : nullptr;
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
        if ( !has_value( operand ) ) return nullptr;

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
        if ( !has_value( lhs ) || !has_value( rhs ) ) return nullptr;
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
        if ( !has_value( condition ) ) return nullptr;

        const support::SourceRange range { condition->get_source_range().begin, no->get_source_range().end };
        const auto                 yes_type = yes->get_type();
        const auto                 no_type  = no->get_type();

        if ( yes_type->is_void_type() != no_type->is_void_type() )
        {
            m_diags.report( support::DiagnosticId::incompatible_conditional, yes_type.as_string(), no_type.as_string() ).primary( range );
            return nullptr;
        }

        const auto common = yes_type->is_void_type() ? yes_type : common_type( yes_type, no_type );
        return m_ctx.create< ast::ConditionalOperator >( range, condition, convert( yes, common ), convert( no, common ), common );
    }

    const ast::Expr* Sema::convert( const ast::Expr* expr, const ast::QualType type ) const
    {
        if ( expr->get_type().get_type_ptr() == type.get_type_ptr() ) return expr;
        if ( !has_value( expr ) ) return nullptr;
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
