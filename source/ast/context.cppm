export module taihu.ast:context;
import std;
import taihu.support;
import :casting;
import :type;

export namespace taihu::ast
{
    struct TargetInfo
    {
        std::uint32_t short_width { 16 };
        std::uint32_t int_width { 32 };
        std::uint32_t long_width { 32 };
        std::uint32_t long_long_width { 64 };
        std::uint32_t pointer_width { 64 };
        std::uint32_t long_double_width { 64 };
        std::uint32_t wchar_width { 16 };
        bool          char_is_signed { true };
    };

    class ASTCtx
    {
    public:
        explicit ASTCtx( const support::SourceManager& sources, TargetInfo target = {} );

        ASTCtx( const ASTCtx& )             = delete;
        ASTCtx& operator= ( const ASTCtx& ) = delete;

        template < typename T, typename... Args >
        [[nodiscard]] T* create( Args&&... args )
        {
            static_assert( std::is_trivially_destructible_v< T > );
            return ::new ( m_arena.allocate( sizeof( T ), alignof( T ) ) ) T( std::forward< Args >( args )... );
        }

        template < typename T >
        [[nodiscard]] std::span< T > allocate_array( const std::size_t count )
        {
            static_assert( std::is_trivially_destructible_v< T > );
            auto* data = static_cast< T* >( m_arena.allocate( sizeof( T ) * std::max< std::size_t >( count, 1 ), alignof( T ) ) );
            std::uninitialized_value_construct_n( data, count );
            return { data, count };
        }

        [[nodiscard]] const support::SourceManager& get_source_manager() const noexcept
        { return m_sources; }

        [[nodiscard]] const TargetInfo& get_target_info() const noexcept
        { return m_target; }

        [[nodiscard]] QualType get_pointer_type( QualType pointee );
        [[nodiscard]] QualType get_constant_array_type( QualType element, std::uint64_t size );

        [[nodiscard]] QualType get_pointer_diff_type() const noexcept
        { return long_long_ty; }

        [[nodiscard]] std::uint64_t get_type_size( QualType ty ) const;
        [[nodiscard]] int           get_integer_rank( QualType ty ) const;
        [[nodiscard]] int           get_floating_rank( QualType ty ) const;
        [[nodiscard]] bool          is_promotable_integer_type( QualType ty ) const;
        [[nodiscard]] QualType      get_promoted_integer_type( QualType ty ) const;
        [[nodiscard]] QualType      get_corresponding_unsigned_type( QualType ty ) const;

        void                               note_token_length( support::SourceLocation location, std::uint32_t length );
        [[nodiscard]] support::SourceRange get_char_range( support::SourceRange range ) const;

        QualType void_ty;
        QualType bool_ty;
        QualType char_ty;
        QualType signed_char_ty;
        QualType unsigned_char_ty;
        QualType short_ty;
        QualType unsigned_short_ty;
        QualType int_ty;
        QualType unsigned_int_ty;
        QualType long_ty;
        QualType unsigned_long_ty;
        QualType long_long_ty;
        QualType unsigned_long_long_ty;
        QualType float_ty;
        QualType double_ty;
        QualType long_double_ty;

        QualType char8_ty;
        QualType char16_ty;
        QualType char32_ty;
        QualType wide_char_ty;

    private:
        const support::SourceManager&                                                                m_sources;
        TargetInfo                                                                                   m_target;
        std::pmr::monotonic_buffer_resource                                                          m_arena;
        std::map< std::pair< const Type*, std::uint8_t >, const PointerType* >                       m_pointer_types;
        std::map< std::tuple< const Type*, std::uint8_t, std::uint64_t >, const ConstantArrayType* > m_array_types;
        std::unordered_map< std::uint32_t, std::uint32_t >                                           m_token_lengths;

        [[nodiscard]] QualType make_builtin( const BuiltinType::Kind kind )
        { return create< BuiltinType >( kind ); }
    };

    ASTCtx::ASTCtx( const support::SourceManager& sources, TargetInfo target ) : m_sources { sources }, m_target { target }
    {
        using enum BuiltinType::Kind;

        void_ty               = make_builtin( void_ );
        bool_ty               = make_builtin( bool_ );
        char_ty               = make_builtin( target.char_is_signed ? char_s : char_u );
        signed_char_ty        = make_builtin( schar );
        unsigned_char_ty      = make_builtin( uchar );
        short_ty              = make_builtin( short_ );
        unsigned_short_ty     = make_builtin( ushort );
        int_ty                = make_builtin( int_ );
        unsigned_int_ty       = make_builtin( uint );
        long_ty               = make_builtin( long_ );
        unsigned_long_ty      = make_builtin( ulong );
        long_long_ty          = make_builtin( long_long );
        unsigned_long_long_ty = make_builtin( ulong_long );
        float_ty              = make_builtin( float_ );
        double_ty             = make_builtin( double_ );
        long_double_ty        = make_builtin( long_double );

        char8_ty     = unsigned_char_ty;
        char16_ty    = unsigned_short_ty;
        char32_ty    = unsigned_int_ty;
        wide_char_ty = target.wchar_width == 16 ? unsigned_short_ty : int_ty;
    }

    QualType ASTCtx::get_pointer_type( QualType pointee )
    {
        auto& slot = m_pointer_types[ { pointee.get_type_ptr(), pointee.get_cvr_quals() } ];
        if ( !slot ) slot = create< PointerType >( pointee );
        return slot;
    }

    QualType ASTCtx::get_constant_array_type( QualType element, std::uint64_t size )
    {
        auto& slot = m_array_types[ { element.get_type_ptr(), element.get_cvr_quals(), size } ];
        if ( !slot ) slot = create< ConstantArrayType >( element, size );
        return slot;
    }

    std::uint64_t ASTCtx::get_type_size( const QualType ty ) const
    {
        if ( ty->is_pointer_type() ) return m_target.pointer_width;
        if ( const auto* array = dyn_cast< ConstantArrayType >( ty.get_type_ptr() ) )
            return get_type_size( array->get_element_type() ) * array->get_size();

        using enum BuiltinType::Kind;
        switch ( cast< BuiltinType >( ty.get_type_ptr() )->get_kind() )
        {
            case void_: return 0;
            case bool_:
            case char_u:
            case uchar:
            case char_s:
            case schar: return 8;
            case ushort:
            case short_: return m_target.short_width;
            case uint:
            case int_: return m_target.int_width;
            case ulong:
            case long_: return m_target.long_width;
            case ulong_long:
            case long_long: return m_target.long_long_width;
            case float_: return 32;
            case double_: return 64;
            case long_double: return m_target.long_double_width;
        }

        std::unreachable();
    }

    int ASTCtx::get_integer_rank( const QualType ty ) const
    {
        using enum BuiltinType::Kind;
        switch ( cast< BuiltinType >( ty.get_type_ptr() )->get_kind() )
        {
            case bool_: return 1;
            case char_u:
            case uchar:
            case char_s:
            case schar: return 2;
            case ushort:
            case short_: return 3;
            case uint:
            case int_: return 4;
            case ulong:
            case long_: return 5;
            case ulong_long:
            case long_long: return 6;
            default: return 0;
        }
    }

    int ASTCtx::get_floating_rank( const QualType ty ) const
    {
        using enum BuiltinType::Kind;
        switch ( cast< BuiltinType >( ty.get_type_ptr() )->get_kind() )
        {
            case float_: return 1;
            case double_: return 2;
            case long_double: return 3;
            default: return 0;
        }
    }

    bool ASTCtx::is_promotable_integer_type( const QualType ty ) const
    { return ty->is_int_type() && get_integer_rank( ty ) < get_integer_rank( int_ty ); }

    QualType ASTCtx::get_promoted_integer_type( const QualType ty ) const
    {
        const auto size = get_type_size( ty );
        return size < m_target.int_width || ( size == m_target.int_width && ty->is_signed_int_type() ) ? int_ty : unsigned_int_ty;
    }

    QualType ASTCtx::get_corresponding_unsigned_type( const QualType ty ) const
    {
        using enum BuiltinType::Kind;
        switch ( cast< BuiltinType >( ty.get_type_ptr() )->get_kind() )
        {
            case char_s:
            case schar: return unsigned_char_ty;
            case short_: return unsigned_short_ty;
            case int_: return unsigned_int_ty;
            case long_: return unsigned_long_ty;
            case long_long: return unsigned_long_long_ty;
            default: return ty.get_unqualified_type();
        }
    }

    void ASTCtx::note_token_length( const support::SourceLocation location, const std::uint32_t length )
    { m_token_lengths[ location.raw ] = length; }

    support::SourceRange ASTCtx::get_char_range( const support::SourceRange range ) const
    {
        const auto iter = m_token_lengths.find( range.end.raw );
        return { range.begin, range.end + ( iter == m_token_lengths.end() ? 1 : iter->second ) };
    }
} // namespace taihu::ast