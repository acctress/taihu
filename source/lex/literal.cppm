export module taihu.lex:literal;
import std;
import taihu.support;

export namespace taihu::lex
{
    [[nodiscard]] std::uint32_t hex_value( const char c ) noexcept
    {
        return std::isdigit( static_cast< unsigned char >( c ) ) ? static_cast< std::uint32_t >( c - '0' )
                                                                 : static_cast< std::uint32_t >( std::tolower( c ) - 'a' + 10 );
    }

    [[nodiscard]] bool is_hex( const char c ) noexcept
    { return std::isxdigit( static_cast< unsigned char >( c ) ) != 0; }

    void append_code_point( std::vector< std::uint32_t >& units, const std::uint32_t point, const int width )
    {
        if ( width == 32 ) units.push_back( point );
        else if ( width == 16 )
        {
            if ( point < 0x10000 ) units.push_back( point );
            else
            {
                const auto val = point - 0x10000;
                units.push_back( 0xD800 + ( val >> 10 ) );
                units.push_back( 0xDC00 + ( val & 0x3FF ) );
            }
        }
        else if ( point < 0x80 )
            units.push_back( point );
        else if ( point < 0x800 )
            units.append_range( std::array { 0xC0 | ( point >> 6 ), 0x80 | ( point & 0x3F ) } );
        else if ( point < 0x10000 )
            units.append_range( std::array { 0xE0 | ( point >> 12 ), 0x80 | ( ( point >> 6 ) & 0x3f ), 0x80 | ( point & 0x3F ) } );
        else
            units.append_range( std::array { 0xF0 | ( point >> 18 ), 0x80 | ( ( point >> 12 ) & 0x3F ), 0x80 | ( ( point >> 6 ) & 0x3F ),
                                             0x80 | ( point & 0x3F ) } );
    }

    class NumericLitParser
    {
    public:
        bool had_err {};
        bool is_unsigned {};
        bool is_long {};
        bool is_long_long {};
        bool is_float {};
        int  radix { 10 };

        NumericLitParser( std::string_view spelling, support::SourceRange range, support::DiagnosticEngine& diags );

        [[nodiscard]] bool is_floating_lit() const noexcept
        { return m_floatin; }

        [[nodiscard]] bool is_integer_lit() const noexcept
        { return !m_floatin; }

        [[nodiscard]] std::optional< std::uint64_t > get_int_value() const noexcept;
        [[nodiscard]] double                         get_float_value() const noexcept;

    private:
        std::string m_digits;
        bool        m_floatin {};

        void error( support::DiagnosticEngine& diags, support::SourceRange range, support::DiagnosticId id, std::string_view what,
                    std::string_view kind = {} );
    };

    [[nodiscard]] std::string_view literal_body( const std::string_view spelling ) noexcept
    {
        const auto open = spelling.find_first_of( "'\"" );
        if ( open == std::string_view::npos ) return {};

        const auto close = spelling.find_last_of( spelling[ open ] );
        return close > open ? spelling.substr( open + 1, close - open - 1 ) : spelling.substr( open + 1 );
    }

    [[nodiscard]] std::vector< std::uint32_t > decode_literal( std::string_view body, int width )
    {
        const std::uint32_t          mask = width == 32 ? 0xFFFF'FFFFu : ( 1u << width ) - 1;
        std::vector< std::uint32_t > units;

        for ( auto i { 0uz }; i < body.size(); )
        {
            const auto c = static_cast< unsigned char >( body[ i ] );
            if ( c != '\\' )
            {
                if ( width == 8 || c < 0x80 )
                {
                    units.push_back( c );
                    ++i;
                    continue;
                }

                const std::size_t len   = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
                std::uint32_t     point = c & ( 0x7Fu >> len );
                for ( auto k { 1uz }; k < len && i + k < body.size(); ++k )
                    point = ( point << 6 ) | ( static_cast< unsigned char >( body[ i + k ] ) & 0x3Fu );

                append_code_point( units, point, width );
                i += len;
                continue;
            }

            const char e  = i + 1 < body.size() ? body[ i + 1 ] : '\\';
            i            += 2;

            switch ( e )
            {
                case 'a': units.push_back( 7 ); break;
                case 'b': units.push_back( 8 ); break;
                case 'f': units.push_back( 12 ); break;
                case 'n': units.push_back( 10 ); break;
                case 'r': units.push_back( 13 ); break;
                case 't': units.push_back( 9 ); break;
                case 'v': units.push_back( 11 ); break;
                case 'x':
                {
                    std::uint32_t value {};
                    for ( ; i < body.size() && is_hex( body[ i ] ); ++i ) value = value * 16 + hex_value( body[ i ] );
                    units.push_back( value & mask );
                    break;
                }
                case 'u':
                case 'U':
                {
                    const std::size_t digits = e == 'u' ? 4 : 8;
                    std::uint32_t     point {};

                    for ( std::size_t k {}; k < digits && i < body.size() && is_hex( body[ i ] ); ++k, ++i )
                        point = point * 16 + hex_value( body[ i ] );

                    append_code_point( units, point, width );
                    break;
                }
                default:
                    if ( e >= '0' && e <= '7' )
                    {
                        auto value = static_cast< std::uint32_t >( e - '0' );

                        for ( int k {}; k < 2 && i < body.size() && body[ i ] >= '0' && body[ i ] <= '7'; ++k, ++i )
                            value = value * 8 + static_cast< std::uint32_t >( body[ i ] - '0' );

                        units.push_back( value & mask );
                    }
                    else
                        units.push_back( static_cast< unsigned char >( e ) );
            }
        }

        return units;
    }

    NumericLitParser::NumericLitParser( std::string_view spelling, support::SourceRange range, support::DiagnosticEngine& diags )
    {
        using support::DiagnosticId;

        std::string txt { spelling };
        std::erase( txt, '\'' );

        auto i { 0uz };
        if ( txt.size() > 1 && txt[ 0 ] == '0' && ( txt[ 1 ] == 'x' || txt[ 1 ] == 'X' ) )
        {
            radix = 16;
            i     = 2;
        }
        else if ( txt.size() > 1 && txt[ 0 ] == '0' && ( txt[ 1 ] == 'b' || txt[ 1 ] == 'B' ) )
        {
            radix = 2;
            i     = 2;
        }

        const auto is_digit = [ & ]( const char c )
        {
            return radix == 16 ? is_hex( c ) : std::isdigit( static_cast< unsigned char >( c ) ) != 0;
        };

        const auto start = i;
        for ( ; i < txt.size() && ( is_digit( txt[ i ] ) || ( txt[ i ] == '.' && radix != 2 && !m_floatin ) ); ++i )
            if ( txt[ i ] == '.' ) m_floatin = true;

        const char exp = radix == 16 ? 'p' : 'e';
        if ( i < txt.size() && std::tolower( txt[ i ] ) == exp && radix != 2 )
        {
            auto j = i + 1;
            if ( j < txt.size() && ( txt[ j ] == '+' || txt[ j ] == '-' ) ) ++j;
            if ( j < txt.size() && std::isdigit( static_cast< unsigned char >( txt[ j ] ) ) )
            {
                for ( ; j < txt.size() && std::isdigit( static_cast< unsigned char >( txt[ j ] ) ); ++j ) { }
                m_floatin = true;
                i         = j;
            }
        }

        m_digits          = txt.substr( start, i - start );
        const auto suffix = txt.substr( i );
        auto       lower  = suffix;
        std::ranges::transform( lower, lower.begin(),
                                []( const char c )
                                {
                                    return static_cast< char >( std::tolower( c ) );
                                } );

        if ( m_digits.empty() || m_digits == "." )
        {
            error( diags, range, DiagnosticId::invalid_suffix, txt.substr( 1 ), "integer" );
            return;
        }

        if ( m_floatin )
        {
            if ( radix == 16 && !m_digits.contains( 'p' ) && !m_digits.contains( 'P' ) )
            {
                error( diags, range, DiagnosticId::invalid_suffix, suffix.empty() ? "." : suffix, "floating" );
                return;
            }
            if ( lower == "df" || lower == "dd" || lower == "dl" )
            {
                error( diags, range, DiagnosticId::unsupported_literal, "decimal floating constants" );
                return;
            }
            if ( lower == "f" ) is_float = true;
            else if ( lower == "l" )
                is_long = true;
            else if ( !lower.empty() )
                error( diags, range, DiagnosticId::invalid_suffix, suffix, "floating" );
            return;
        }

        if ( radix == 10 && m_digits.size() > 1 && m_digits[ 0 ] == '0' ) radix = 8;
        for ( const char c : m_digits )
            if ( hex_value( c ) >= static_cast< std::uint32_t >( radix ) )
            {
                error( diags, range, DiagnosticId::invalid_digit, std::string( 1, c ), radix == 8 ? "octal" : "binary" );
                return;
            }

        if ( lower.contains( "wb" ) )
        {
            error( diags, range, DiagnosticId::unsupported_literal, "`_BitInt` constants" );
            return;
        }

        const bool mixed_ll = suffix.contains( "lL" ) || suffix.contains( "Ll" );
        is_unsigned         = lower.contains( 'u' );
        is_long_long        = lower.contains( "ll" );
        is_long             = !is_long_long && lower.contains( 'l' );

        if ( constexpr std::array< std::string_view, 8 > valid { "", "u", "l", "ul", "lu", "ll", "ull", "llu" };
             mixed_ll || !std::ranges::contains( valid, lower ) )
            error( diags, range, DiagnosticId::invalid_suffix, suffix, "integer" );
    }

    std::optional< std::uint64_t > NumericLitParser::get_int_value() const noexcept
    {
        std::uint64_t value {};
        for ( const char c : m_digits )
        {
            const auto digit = hex_value( c );
            if ( value > ( std::numeric_limits< std::uint64_t >::max() - digit ) / static_cast< std::uint64_t >( radix ) )
                return std::nullopt;

            value = value * static_cast< std::uint64_t >( radix ) + digit;
        }

        return value;
    }

    double NumericLitParser::get_float_value() const noexcept
    {
        const auto  fmt   = radix == 16 ? std::chars_format::hex : std::chars_format::general;
        const auto* first = m_digits.data();
        const auto* last  = m_digits.data() + m_digits.size();

        if ( is_float )
        {
            float value {};
            std::from_chars( first, last, value, fmt );
            return value;
        }

        double value {};
        std::from_chars( first, last, value, fmt );
        return value;
    }

    void NumericLitParser::error( support::DiagnosticEngine& diags, support::SourceRange range, support::DiagnosticId id,
                                  std::string_view what, std::string_view kind )
    {
        diags.report( id, what, kind ).primary( range );
        had_err = true;
    }
} // namespace taihu::lex