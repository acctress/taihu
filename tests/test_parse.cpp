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

TEST_CASE( "C23 6.7.3 type specifiers work in any order", "[parse][types]" )
{
    using Case = std::pair< std::string_view, std::string_view >;
    for ( const auto& [ text, type ] : {
              Case {                  "bool",               "bool"},
               Case {                 "_Bool",               "bool"},
               Case {                  "char",               "char"},
               Case {           "signed char",        "signed char"},
              Case {         "char unsigned",      "unsigned char"},
               Case {             "short int",              "short"},
               Case {    "int short unsigned",     "unsigned short"},
              Case {                "signed",                "int"},
               Case {              "unsigned",       "unsigned int"},
               Case {       "long int signed",               "long"},
              Case {         "long unsigned",      "unsigned long"},
               Case {         "long int long",          "long long"},
              Case {"int long unsigned long", "unsigned long long"},
               Case {             "int const",          "const int"}
    } )
    {
        CAPTURE( text );
        const Parsed parsed { std::format( "int main(void) {{ {} x; }}", text ) };
        REQUIRE( parsed.diags.all().empty() );
        REQUIRE( parsed.functions[ 0 ].locals.size() == 1 );
        CHECK( parsed.functions[ 0 ].locals[ 0 ]->type.as_string() == type );
    }
}

TEST_CASE( "a missing semicolon points after the previous token", "[parse]" )
{
    const Parsed parsed { "int main(void)\n{\n    return 1\n}" };
    REQUIRE( parsed.diags.all().size() == 1 );

    const auto& label = parsed.diags.all()[ 0 ].labels[ 0 ];
    CHECK( label.primary );
    CHECK( parsed.sources.line_column( label.range.begin ).line == 3 );
}

TEST_CASE( "a mistake with a variable is reported once", "[parse]" )
{
    using Case = std::pair< std::string_view, DiagnosticId >;
    for ( const auto& [ text, id ] : {
              Case {              "return x;", DiagnosticId::undeclared_identifier},
              Case {   "{ int x; } return x;", DiagnosticId::undeclared_identifier},
              Case {          "int x; int x;",      DiagnosticId::already_declared},
               Case {"const int x = 1; x = 2;",       DiagnosticId::assign_to_const},
              Case {  "const int x = 1; x++;",       DiagnosticId::assign_to_const},
               Case {                 "1 = 2;",        DiagnosticId::not_assignable},
              Case {      "int x; x + 1 = 2;",        DiagnosticId::not_assignable},
               Case {    "int x; (int) x = 2;",        DiagnosticId::not_assignable},
              Case {         "int x; x++ ++;",        DiagnosticId::not_assignable},
               Case {  "int x; 1 ? x : x = 2;",        DiagnosticId::not_assignable},
              Case {          "short long x;",          DiagnosticId::invalid_type},
               Case {      "long long long x;",          DiagnosticId::invalid_type},
              Case {           "const x = 1;",          DiagnosticId::invalid_type},
               Case {                 "int 1;",         DiagnosticId::expected_name},
              Case {            "int return;",         DiagnosticId::expected_name},
               Case {              "int x = ;",   DiagnosticId::expected_expression},
              Case {           "int x int y;",        DiagnosticId::expected_token},
               Case {            "{ return 1;",        DiagnosticId::expected_token},
              Case {           "return 'ab';",   DiagnosticId::unsupported_literal}
    } )
    {
        CAPTURE( text );
        const Parsed parsed { std::format( "int main(void) {{ {} }}", text ) };
        CHECK( parsed.reported( id ) == 1 );
        CHECK( parsed.diags.all().size() == 1 );
    }
}

TEST_CASE( "an else belongs to the nearest if", "[parse]" )
{
    const Parsed parsed { "int main(void) { if (1) if (2) ; else ; }" };
    REQUIRE( parsed.diags.all().empty() );

    const auto* outer = taihu::ast::cast< taihu::ast::IfStmt >( parsed.functions[ 0 ].body[ 0 ] );
    const auto* inner = taihu::ast::cast< taihu::ast::IfStmt >( outer->get_yes() );
    CHECK_FALSE( outer->get_no() );
    CHECK( inner->get_no() );
}

TEST_CASE( "a mistake in a loop or an if is reported once", "[parse]" )
{
    using Case = std::pair< std::string_view, DiagnosticId >;
    for ( const auto& [ text, id ] : {
              Case {                                 "break;",          DiagnosticId::outside_loop},
               Case {                              "continue;",          DiagnosticId::outside_loop},
              Case {                     "while (1) ; break;",          DiagnosticId::outside_loop},
               Case {                          "if (1) break;",          DiagnosticId::outside_loop},
              Case {"for (int i = 0; i < 3; i++) ; return i;", DiagnosticId::undeclared_identifier},
              Case {             "for (int i = 0, i = 1;;) ;",      DiagnosticId::already_declared},
              Case {                         "if 1 return 2;",        DiagnosticId::expected_token},
               Case {                     "while (1 return 2;",        DiagnosticId::expected_token},
              Case {                         "do ; return 1;",        DiagnosticId::expected_token},
               Case {               "do ; while (0) return 1;",        DiagnosticId::expected_token},
              Case {                           "for (1; 2) ;",        DiagnosticId::expected_token},
               Case {              "while (1) break return 1;",        DiagnosticId::expected_token},
              Case {                                 "else ;",   DiagnosticId::expected_expression},
               Case {                          "if (1) int x;",   DiagnosticId::expected_expression},
              Case {                                "if () ;",   DiagnosticId::expected_expression},
               Case {                          "int x = 1, 2;",         DiagnosticId::expected_name},
              Case {                            "return 1, ;",   DiagnosticId::expected_expression}
    } )
    {
        CAPTURE( text );
        const Parsed parsed { std::format( "int main(void) {{ {} }}", text ) };
        CHECK( parsed.reported( id ) == 1 );
        CHECK( parsed.diags.all().size() == 1 );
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
