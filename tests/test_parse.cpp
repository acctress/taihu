#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using namespace taihu;
using support::DiagnosticId;
using test::Parsed;

TEST_CASE( "a function that returns an integer", "[parse]" )
{
    const Parsed parsed { "int main(void) { return 42; }" };
    CHECK( parsed.diags.all().empty() );
    REQUIRE( parsed.functions.size() == 1 );
    CHECK( parsed.functions[ 0 ].name->text == "main" );
    REQUIRE( parsed.functions[ 0 ].body.size() == 1 );

    const auto* ret = ast::cast< ast::ReturnStmt >( parsed.functions[ 0 ].body[ 0 ] );
    CHECK( ast::cast< ast::IntegerLiteral >( ret->get_value() )->get_value() == 42 );
}

TEST_CASE( "empty parentheses, macros and several functions", "[parse]" )
{
    const Parsed parsed { "#define N 0x2a\nint f() { return N; }\nint main(void) { }" };
    CHECK( parsed.diags.all().empty() );
    REQUIRE( parsed.functions.size() == 2 );
    CHECK( parsed.functions[ 1 ].body.empty() );
}

TEST_CASE( "expressions get the types C23 6.4.4.2, 6.3.1.1 and 6.3.1.8 give them", "[parse][types]" )
{
    using Case = std::pair< std::string_view, std::string_view >;
    for ( const auto& [ text, type ] : {
              Case {                 "1",                "int"},
              Case {        "2147483648",          "long long"},
              Case {        "0x80000000",       "unsigned int"},
              Case {       "0x100000000",          "long long"},
              Case {"0xffffffffffffffff", "unsigned long long"},
              Case {                "1u",       "unsigned int"},
              Case {                "1l",               "long"},
              Case {               "1ul",      "unsigned long"},
              Case {       "4294967296u", "unsigned long long"},
              Case {             "1 + 2",                "int"},
              Case {            "1 + 2u",       "unsigned int"},
              Case {           "1l + 2u",      "unsigned long"},
              Case {          "1ll + 2u",          "long long"},
              Case {          "1 << 2ll",                "int"},
              Case {          "1ll < 2u",                "int"},
              Case {              "!1ll",                "int"},
              Case {               "~1u",       "unsigned int"},
              Case {      "1 ? 2 : 3ull", "unsigned long long"},
    } )
    {
        CAPTURE( text );
        const Parsed parsed { std::format( "int main(void) {{ return !({}); }}", text ) };
        REQUIRE( parsed.diags.all().empty() );

        const auto* ret  = ast::cast< ast::ReturnStmt >( parsed.functions[ 0 ].body[ 0 ] );
        const auto* expr = ast::cast< ast::UnaryOperator >( ret->get_value() )->get_operand();
        CHECK( expr->get_type().as_string() == type );
    }
}

TEST_CASE( "a syntax error is reported once", "[parse]" )
{
    using Case = std::pair< std::string_view, DiagnosticId >;
    for ( const auto& [ text, id ] : {
              Case {                                 "main(void) { }",      DiagnosticId::expected_token},
               Case {                                "int 1(void) { }",       DiagnosticId::expected_name},
              Case {                              "int int(void) { }",       DiagnosticId::expected_name},
               Case {                             "int main void) { }",      DiagnosticId::expected_token},
              Case {                    "int main(void) { return 1 }",      DiagnosticId::expected_token},
              Case {                     "int main(void) { return; }", DiagnosticId::expected_expression},
              Case {                     "int main(void) { return 1;",      DiagnosticId::expected_token},
              Case {                  "int main(void) { return 08; }",       DiagnosticId::invalid_digit},
              Case {                 "int main(void) { return 1.5; }", DiagnosticId::unsupported_literal},
              Case {"int main(void) { return 99999999999999999999; }",   DiagnosticId::integer_too_large},
              Case { "int main(void) { return 9223372036854775808; }",   DiagnosticId::integer_too_large},
              Case {                 "int main(void) { return 1 +; }", DiagnosticId::expected_expression},
              Case {                  "int main(void) { return (1; }",      DiagnosticId::expected_token},
              Case {               "int main(void) { return 1 ? 2; }",      DiagnosticId::expected_token}
    } )
    {
        CAPTURE( text );
        const Parsed parsed { text };
        CHECK( parsed.reported( id ) == 1 );
        CHECK( parsed.diags.all().size() == 1 );
    }
}
