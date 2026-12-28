#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using namespace taihu;
using lex::decode_literal;
using support::DiagnosticId;

namespace
{
    using Units = std::vector< std::uint32_t >;

    struct Number : test::Buffer
    {
        lex::NumericLitParser literal;

        explicit Number( const std::string_view text ) :
            Buffer { text },
            literal { text, { sources.location( file, 0 ), sources.location( file, static_cast< std::uint32_t >( text.size() ) ) }, diags }
        {
        }
    };
}

TEST_CASE( "an escape decodes anywhere in a literal", "[literal]" )
{
    CHECK( decode_literal( R"(\n)", 8 ) == Units { 10 } );
    CHECK( decode_literal( R"(\nab)", 8 ) == Units { 10, 'a', 'b' } );
    CHECK( decode_literal( R"(ab\n)", 8 ) == Units { 'a', 'b', 10 } );
    CHECK( decode_literal( R"(abcd\x41)", 8 ) == Units { 'a', 'b', 'c', 'd', 0x41 } );
    CHECK( decode_literal( R"(abcd\\)", 8 ) == Units { 'a', 'b', 'c', 'd', '\\' } );
}

TEST_CASE( "an octal escape uses the full width of the literal", "[literal]" )
{
    CHECK( decode_literal( R"(\0)", 8 ) == Units { 0 } );
    CHECK( decode_literal( R"(\377)", 8 ) == Units { 255 } );
    CHECK( decode_literal( R"(\777)", 16 ) == Units { 511 } );
    CHECK( decode_literal( R"(\777)", 32 ) == Units { 511 } );
    CHECK( decode_literal( R"(\1234)", 8 ) == Units { 83, '4' } );
}

TEST_CASE( "integer constants in every base", "[literal][number]" )
{
    using Case = std::pair< std::string_view, std::uint64_t >;
    for ( const auto& [ text, value ] :
          { Case { "0", 0 }, Case { "42", 42 }, Case { "052", 42 }, Case { "00", 0 }, Case { "0x2a", 42 }, Case { "0X2A", 42 },
            Case { "0b101010", 42 }, Case { "0B1", 1 }, Case { "1'000'000", 1'000'000 }, Case { "0xdead'beef", 0xdeadbeef },
            Case { "0x1f", 31 }, Case { "0xe", 14 } } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK_FALSE( number.literal.had_err );
        CHECK( number.literal.is_integer_lit() );
        CHECK( number.literal.get_int_value() == value );
        CHECK( number.diags.all().empty() );
    }
}

TEST_CASE( "an integer constant can be up to 64 bits", "[literal][number]" )
{
    CHECK( Number { "18446744073709551615" }.literal.get_int_value() == 18446744073709551615u );
    CHECK( Number { "0xffffffffffffffff" }.literal.get_int_value() == 18446744073709551615u );
    CHECK( Number { "18446744073709551616" }.literal.get_int_value() == std::nullopt );
    CHECK( Number { "0x10000000000000000" }.literal.get_int_value() == std::nullopt );
}

TEST_CASE( "integer suffixes", "[literal][number]" )
{
    struct Case
    {
        std::string_view text;
        bool             is_unsigned, is_long, is_long_long;
    };

    for ( const auto& [ text, is_unsigned, is_long, is_long_long ] :
          { Case { "1", false, false, false }, Case { "1u", true, false, false }, Case { "1U", true, false, false },
            Case { "1l", false, true, false }, Case { "1L", false, true, false }, Case { "1ul", true, true, false },
            Case { "1LU", true, true, false }, Case { "1ll", false, false, true }, Case { "1LL", false, false, true },
            Case { "1uLL", true, false, true }, Case { "1llU", true, false, true }, Case { "0x1u", true, false, false } } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK_FALSE( number.literal.had_err );
        CHECK( number.literal.is_unsigned == is_unsigned );
        CHECK( number.literal.is_long == is_long );
        CHECK( number.literal.is_long_long == is_long_long );
        CHECK( number.literal.get_int_value() == 1u );
    }
}

TEST_CASE( "a digit outside its base", "[literal][number]" )
{
    for ( const auto* text : { "08", "0192", "0b2", "0b102" } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK( number.literal.had_err );
        CHECK( number.reported( DiagnosticId::invalid_digit ) == 1 );
        CHECK( number.diags.all().size() == 1 );
    }
}

TEST_CASE( "a bad suffix", "[literal][number]" )
{
    for ( const auto* text : { "1x", "12abc", "1lL", "1Ll", "1lul", "1uu", "1lll", "1f", "0x", "0b", "0xe+1", "1e", "1e+", "1.5u", "1.5ff",
                               "0x1.8", "0x1.p", "0b1.1" } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK( number.literal.had_err );
        CHECK( number.reported( DiagnosticId::invalid_suffix ) == 1 );
        CHECK( number.diags.all().size() == 1 );
    }
}

TEST_CASE( "literals that are not supported yet", "[literal][number]" )
{
    for ( const auto* text : { "1wb", "1uwb", "1WBU", "1.0df", "1.0DD", "1.0dl" } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK( number.literal.had_err );
        CHECK( number.reported( DiagnosticId::unsupported_literal ) == 1 );
        CHECK( number.diags.all().size() == 1 );
    }
}

TEST_CASE( "floating constants", "[literal][number]" )
{
    using Case = std::pair< std::string_view, double >;
    for ( const auto& [ text, value ] :
          { Case { "1.5", 1.5 }, Case { ".5", 0.5 }, Case { "1.", 1.0 }, Case { "1e3", 1000.0 }, Case { "1E+3", 1000.0 },
            Case { "25e-2", 0.25 }, Case { "09.5", 9.5 }, Case { "1'000.5", 1000.5 }, Case { "0x1p4", 16.0 }, Case { "0x1.8p1", 3.0 },
            Case { "0x.8p0", 0.5 }, Case { "0XAp-1", 5.0 }, Case { "0.1", 0.1 } } )
    {
        CAPTURE( text );
        const Number number { text };
        CHECK_FALSE( number.literal.had_err );
        CHECK( number.literal.is_floating_lit() );
        CHECK( number.literal.get_float_value() == value );
    }
}

TEST_CASE( "floating suffixes", "[literal][number]" )
{
    const Number single { "0.1f" };
    CHECK( single.literal.is_float );
    CHECK( single.literal.get_float_value() == static_cast< double >( 0.1f ) );

    const Number extended { "0.5L" };
    CHECK( extended.literal.is_long );
    CHECK( extended.literal.get_float_value() == 0.5 );

    const Number hex { "0x1.8p1f" };
    CHECK( hex.literal.is_float );
    CHECK( hex.literal.get_float_value() == 3.0 );
}

TEST_CASE( "a floating constant too large for its type is infinite", "[literal][number]" )
{
    CHECK( Number { "1e400" }.literal.get_float_value() == std::numeric_limits< double >::infinity() );
    CHECK( Number { "1e39f" }.literal.get_float_value() == std::numeric_limits< double >::infinity() );
    CHECK( Number { "0x1p1024" }.literal.get_float_value() == std::numeric_limits< double >::infinity() );
    CHECK( Number { "1e-400" }.literal.get_float_value() == 0.0 );
}
