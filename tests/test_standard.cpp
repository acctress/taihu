#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using namespace taihu;
using lex::Encoding;
using lex::Standard;
using lex::TokenKind;
using test::Lexed;
using test::Preprocessed;

TEST_CASE( "__STDC_VERSION__ follows the standard", "[standard]" )
{
    CHECK( Preprocessed { "__STDC_VERSION__" }.text() == "202311L" );
    CHECK( Preprocessed { "__STDC_VERSION__", { Standard::c23 } }.text() == "202311L" );
    CHECK( Preprocessed { "__STDC_VERSION__", { Standard::c11 } }.text() == "201112L" );
}

TEST_CASE( "C11 5.2.1.1 trigraphs", "[standard]" )
{
    const Preprocessed c11 { "?\?=define A 1\nA ?\?( ?\?) b ?\?/\nc", { Standard::c11 } };
    REQUIRE( c11.tokens.size() == 5 );
    CHECK( c11.tokens[ 0 ].is( TokenKind::pp_number ) );
    CHECK( c11.tokens[ 1 ].is( TokenKind::l_square ) );
    CHECK( c11.tokens[ 2 ].is( TokenKind::r_square ) );
    CHECK_FALSE( c11.tokens[ 4 ].has( lex::TokenFlags::at_line_start ) );
    CHECK( c11.diags.all().empty() );
    CHECK( Preprocessed { "int b?\?/\nc?\?(1?\?);", { Standard::c11 } }.printed( { .line_markers = false } ) == "int bc[1];\n" );

    CHECK( Lexed { "?\?(", { Standard::c23 } }.tokens.size() == 4 );
}

TEST_CASE( "a quote separates digits only in C23", "[standard]" )
{
    using Kinds = std::vector< TokenKind >;
    CHECK( Lexed { "1'0'", { Standard::c11 } }.kinds() == Kinds { TokenKind::pp_number, TokenKind::char_constant, TokenKind::eof } );
    CHECK( Lexed { "1'0", { Standard::c23 } }.kinds() == Kinds { TokenKind::pp_number, TokenKind::eof } );
}

TEST_CASE( "u8 character constants are C23, u8 strings are both", "[standard]" )
{
    const Lexed c11 { "u8'a'", { Standard::c11 } };
    REQUIRE( c11.tokens.size() == 3 );
    CHECK( c11.tokens[ 0 ].is( TokenKind::identifier ) );
    CHECK( c11.tokens[ 1 ].is( TokenKind::char_constant ) );
    CHECK( c11.tokens[ 1 ].encoding == Encoding::none );

    CHECK( Lexed { "u8'a'", { Standard::c23 } }.tokens[ 0 ].encoding == Encoding::utf8 );
    CHECK( Lexed { "u8\"a\"", { Standard::c11 } }.tokens[ 0 ].encoding == Encoding::utf8 );
}

TEST_CASE( "true in #if is 1 only in C23", "[standard]" )
{
    constexpr auto text = "#if true\nyes\n#else\nno\n#endif";
    CHECK( Preprocessed { text, { Standard::c11 } }.text() == "no" );
    CHECK( Preprocessed { text, { Standard::c23 } }.text() == "yes" );
    CHECK( Preprocessed { "#define true 1\n#if true\nyes\n#endif", { Standard::c11 } }.text() == "yes" );
}
