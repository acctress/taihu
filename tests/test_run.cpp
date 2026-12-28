#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using taihu::test::Program;

TEST_CASE( "a program exits with the value main returns", "[run]" )
{
    const Program program { "int main(void) { return 42; }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 42 );
}

TEST_CASE( "main without a return exits with 0", "[run]" )
{
    const Program program { "int main(void) { }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 0 );
}

TEST_CASE( "the first return wins", "[run]" )
{
    const Program program { "int main(void) { return 7; return 8; }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 7 );
}

TEST_CASE( "a function defined twice is an error", "[run]" )
{
    const Program program { "int main(void) { return 1; } int main(void) { return 2; }" };
    CHECK( program.compiled == 1 );
    CHECK( program.output.contains( "E0400" ) );
}

TEST_CASE( "a program that does not parse is not linked", "[run]" )
{
    const Program program { "int main(void) { return }" };
    CHECK( program.compiled == 1 );
    CHECK( program.output.contains( "E0300" ) );
    CHECK_FALSE( program.output.contains( "E0401" ) );
}
