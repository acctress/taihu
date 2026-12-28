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
        explicit Sema( ast::ASTCtx& ctx ) : m_ctx { ctx } { }

        [[nodiscard]] const ast::Expr* integer( support::SourceRange range, std::uint64_t value,
                                                const lex::NumericLitParser& literal ) const;
        [[nodiscard]] const ast::Expr* unary( support::SourceLocation begin, ast::UnaryOp op, const ast::Expr* operand ) const;
        [[nodiscard]] const ast::Expr* binary( ast::BinaryOp op, const ast::Expr* lhs, const ast::Expr* rhs ) const;
        [[nodiscard]] const ast::Expr* conditional( const ast::Expr* condition, const ast::Expr* yes, const ast::Expr* no ) const;
        [[nodiscard]] const ast::Expr* convert( const ast::Expr* expr, ast::QualType type ) const;

    private:
        ast::ASTCtx& m_ctx;

        [[nodiscard]] const ast::Expr* promote( const ast::Expr* expr ) const;
        [[nodiscard]] ast::QualType    common_type( ast::QualType a, ast::QualType b ) const;
    };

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
