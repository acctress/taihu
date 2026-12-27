#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using namespace taihu;
using support::DiagnosticId;
using test::Preprocessed;

TEST_CASE( "defined finds a macro", "[pp][if]" )
{
    for ( const auto* condition : { "defined(X)", "defined X", "defined ( X )", "!defined(Y)", "!defined Y", "defined(X) && !defined(Y)" } )
    {
        CAPTURE( condition );
        const Preprocessed pp { std::format( "#define X 0\n#if {}\nyes\n#else\nno\n#endif", condition ) };
        CHECK( pp.text() == "yes" );
        CHECK( pp.diags.all().empty() );
    }
}

TEST_CASE( "defined works in #elif", "[pp][if]" )
{
    const Preprocessed pp { "#define X\n#if defined(Y)\na\n#elif defined(X)\nb\n#else\nc\n#endif" };
    CHECK( pp.text() == "b" );
    CHECK( pp.diags.all().empty() );
}

TEST_CASE( "defined sees #undef", "[pp][if]" )
{
    const Preprocessed pp { "#define X\n#undef X\n#if defined(X)\nyes\n#else\nno\n#endif" };
    CHECK( pp.text() == "no" );
    CHECK( pp.diags.all().empty() );
}

TEST_CASE( "defined needs a macro name", "[pp][if]" )
{
    for ( const auto* condition : { "defined", "defined()", "defined(X", "defined 1" } )
    {
        CAPTURE( condition );
        CHECK( Preprocessed { std::format( "#if {}\n#endif", condition ) }.reported( DiagnosticId::defined_needs_name ) == 1 );
    }
}

TEST_CASE( "__LINE__ is the line it is used on", "[pp][builtin]" )
{
    CHECK( Preprocessed { "__LINE__\n\n__LINE__ __LINE__" }.text() == "1 3 3" );
    CHECK( Preprocessed { "#define HERE __LINE__\n\nHERE" }.text() == "3" );
    CHECK( Preprocessed { "\n#if __LINE__ == 2\nyes\n#endif" }.text() == "yes" );
}

TEST_CASE( "__FILE__ is the file name as a string", "[pp][builtin]" )
{
    const Preprocessed pp { "__FILE__" };
    CHECK( pp.text() == "\"<test>\"" );
    REQUIRE( pp.tokens.size() == 1 );
    CHECK( pp.tokens[ 0 ].is( lex::TokenKind::string_literal ) );
}
