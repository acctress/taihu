export module taihu.ast:type;
import std;
import :casting;

export namespace taihu::ast
{
    class Type;

    class QualType
    {
    public:
        enum : std::uint8_t
        {
            const_    = 1 << 0,
            restrict_ = 1 << 1,
            volatile_ = 1 << 2,
        };

        constexpr QualType() noexcept = default;

        constexpr QualType( const Type* ty, const std::uint8_t quals = 0 ) noexcept : m_type { ty }, m_quals { quals } { }

        [[nodiscard]] const Type* get_type_ptr() const noexcept
        { return m_type; }

        [[nodiscard]] const Type* operator->() const noexcept
        { return m_type; }

        [[nodiscard]] bool is_null() const noexcept
        { return m_type == nullptr; }

        [[nodiscard]] std::uint8_t get_cvr_quals() const noexcept
        { return m_quals; }

        [[nodiscard]] bool is_const_qualified() const noexcept
        { return ( m_quals & const_ ) != 0; }

        [[nodiscard]] QualType get_unqualified_type() const noexcept
        { return { m_type }; }

        [[nodiscard]] QualType with_const() const noexcept
        { return { m_type, static_cast< std::uint8_t >( m_quals | const_ ) }; }

        [[nodiscard]] std::string as_string() const;

        bool operator== ( const QualType& ) const = delete;

    private:
        const Type*  m_type { nullptr };
        std::uint8_t m_quals {};
    };

    class Type
    {
    public:
        enum class TypeClass : std::uint8_t
        {
            builtin,
            pointer,
            const_array,
        };

        Type( const Type& )             = delete;
        Type& operator= ( const Type& ) = delete;

        [[nodiscard]] TypeClass get_type_class() const noexcept
        { return m_class; }

        [[nodiscard]] bool     is_void_type() const noexcept;
        [[nodiscard]] bool     is_int_type() const noexcept;
        [[nodiscard]] bool     is_signed_int_type() const noexcept;
        [[nodiscard]] bool     is_unsigned_int_type() const noexcept;
        [[nodiscard]] bool     is_real_float_type() const noexcept;
        [[nodiscard]] bool     is_arithmetic_type() const noexcept;
        [[nodiscard]] bool     is_pointer_type() const noexcept;
        [[nodiscard]] bool     is_array_type() const noexcept;
        [[nodiscard]] bool     is_scalar_type() const noexcept;
        [[nodiscard]] QualType get_pointee_type() const noexcept;

    private:
        TypeClass m_class {};

    protected:
        explicit Type( const TypeClass ty_class ) noexcept : m_class { ty_class } { }
    };

    class BuiltinType : public Type
    {
    public:
        enum class Kind : std::uint8_t
        {
            void_,
            bool_,
            char_u,
            uchar,
            ushort,
            uint,
            ulong,
            ulong_long,
            char_s,
            schar,
            short_,
            int_,
            long_,
            long_long,
            float_,
            double_,
            long_double
        };

        explicit BuiltinType( const Kind kind ) noexcept : Type { TypeClass::builtin }, m_kind { kind } { }

        [[nodiscard]] Kind get_kind() const noexcept
        { return m_kind; }

        [[nodiscard]] std::string_view get_name() const noexcept;

        static bool classof( const Type* ty ) noexcept
        { return ty->get_type_class() == TypeClass::builtin; }

    private:
        Kind m_kind {};
    };

    class PointerType : public Type
    {
    public:
        explicit PointerType( const QualType pointee ) noexcept : Type { TypeClass::pointer }, m_pointee { pointee } { }

        [[nodiscard]] QualType get_pointee_type() const noexcept
        { return m_pointee; }

        static bool classof( const Type* type ) noexcept
        { return type->get_type_class() == TypeClass::pointer; }

    private:
        QualType m_pointee;
    };

    class ArrayType : public Type
    {
    public:
        [[nodiscard]] QualType get_element_type() const noexcept
        { return m_element; }

        static bool classof( const Type* type ) noexcept
        { return type->get_type_class() == TypeClass::const_array; }

    protected:
        ArrayType( const TypeClass ty_class, const QualType element ) noexcept : Type { ty_class }, m_element { element } { }

    private:
        QualType m_element;
    };

    class ConstantArrayType : public ArrayType
    {
    public:
        ConstantArrayType( const QualType element, const std::uint64_t size ) noexcept :
            ArrayType { TypeClass::const_array, element },
            m_size { size }
        {
        }

        [[nodiscard]] std::uint64_t get_size() const noexcept
        { return m_size; }

        static bool classof( const Type* type ) noexcept
        { return type->get_type_class() == TypeClass::const_array; }

    private:
        std::uint64_t m_size {};
    };

    [[nodiscard]] bool builtin_between( const Type* ty, const BuiltinType::Kind first, const BuiltinType::Kind last ) noexcept
    {
        const auto* bt = dyn_cast< BuiltinType >( ty );
        return bt && bt->get_kind() >= first && bt->get_kind() <= last;
    }

    [[nodiscard]] std::string qualifier_text( const std::uint8_t quals )
    {
        std::string out;
        if ( quals & QualType::const_ ) out += "const ";
        if ( quals & QualType::volatile_ ) out += "volatile ";
        if ( quals & QualType::restrict_ ) out += "restrict ";
        if ( !out.empty() ) out.pop_back();
        return out;
    }

    [[nodiscard]] std::string fmt_type( const QualType ty, std::string inner )
    {
        const auto quals = qualifier_text( ty.get_cvr_quals() );

        if ( const auto* pointer = dyn_cast< PointerType >( ty.get_type_ptr() ) )
        {
            auto str = "*" + quals;
            if ( !inner.empty() ) str += quals.empty() ? inner : " " + inner;
            if ( isa< ArrayType >( pointer->get_pointee_type().get_type_ptr() ) ) str = "(" + str + ")";
            return fmt_type( pointer->get_pointee_type(), std::move( str ) );
        }

        if ( const auto* array = dyn_cast< ConstantArrayType >( ty.get_type_ptr() ) )
            return fmt_type( array->get_element_type(), std::format( "{}[{}]", inner, array->get_size() ) );

        const auto* builtin = cast< BuiltinType >( ty.get_type_ptr() );
        auto        text    = quals.empty() ? std::string { builtin->get_name() } : std::format( "{} {}", quals, builtin->get_name() );
        if ( !inner.empty() ) text += inner.starts_with( '[' ) ? inner : " " + inner;
        return text;
    }

    std::string QualType::as_string() const
    { return fmt_type( *this, {} ); }

    bool Type::is_void_type() const noexcept
    { return builtin_between( this, BuiltinType::Kind::void_, BuiltinType::Kind::void_ ); }

    bool Type::is_int_type() const noexcept
    { return builtin_between( this, BuiltinType::Kind::bool_, BuiltinType::Kind::long_long ); }

    bool Type::is_signed_int_type() const noexcept
    { return builtin_between( this, BuiltinType::Kind::char_s, BuiltinType::Kind::long_long ); }

    bool Type::is_unsigned_int_type() const noexcept
    { return builtin_between( this, BuiltinType::Kind::bool_, BuiltinType::Kind::ulong_long ); }

    bool Type::is_real_float_type() const noexcept
    { return builtin_between( this, BuiltinType::Kind::float_, BuiltinType::Kind::long_double ); }

    bool Type::is_arithmetic_type() const noexcept
    { return is_int_type() || is_real_float_type(); }

    bool Type::is_pointer_type() const noexcept
    { return isa< PointerType >( this ); }

    bool Type::is_array_type() const noexcept
    { return isa< ArrayType >( this ); }

    bool Type::is_scalar_type() const noexcept
    { return is_arithmetic_type() || is_pointer_type(); }

    QualType Type::get_pointee_type() const noexcept
    {
        if ( const auto* ptr = dyn_cast< PointerType >( this ) ) return ptr->get_pointee_type();
        return {};
    }

    std::string_view BuiltinType::get_name() const noexcept
    {
        constexpr std::array< std::string_view, 17 > names {
            "void",        "bool",        "char",  "unsigned char", "unsigned short", "unsigned int", "unsigned long", "unsigned long long",
            "char",        "signed char", "short", "int",           "long",           "long long",    "float",         "double",
            "long double",
        };

        return names[ std::to_underlying( m_kind ) ];
    }
} // namespace taihu::ast