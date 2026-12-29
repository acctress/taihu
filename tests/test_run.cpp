#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "support.hh"

using taihu::test::Program;

TEST_CASE( "a program exits with the value main returns", "[run]" )
{
    const Program program { "int main(void) { return 42; }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 42 );
    CHECK( program.jit_exit_code == 42 );
}

TEST_CASE( "main without a return exits with 0", "[run]" )
{
    const Program program { "int main(void) { }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 0 );
    CHECK( program.jit_exit_code == 0 );
}

TEST_CASE( "the first return wins", "[run]" )
{
    const Program program { "int main(void) { return 7; return 8; }" };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 7 );
    CHECK( program.jit_exit_code == 7 );
}

TEST_CASE( "integer expressions", "[run]" )
{
    const auto* level = GENERATE( "-O0", "-O1" );
    CAPTURE( level );
    const Program program { R"(
        int main(void)
        {
            return 2 + 3 * 4 != 14          ? 1
                 : (2 + 3) * 4 != 20        ? 2
                 : 20 - 5 - 3 != 12         ? 3
                 : -7 / 2 != -3             ? 4
                 : -7 % 2 != -1             ? 5
                 : -1 < 1u                  ? 6
                 : -1ll > 1u                ? 7
                 : -8 >> 1 != -4            ? 8
                 : ~0u >> 31 != 1           ? 9
                 : 1ll << 40 != 0x10000000000 ? 10
                 : (6 & 3 | 8 ^ 1) != 11    ? 11
                 : !5 + !0 != 1             ? 12
                 : 0xffffffff + 1 != 0      ? 13
                 : 4294967295 + 1 == 0      ? 14
                                            : 42;
        })",
                            level };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 42 );
    CHECK( program.jit_exit_code == 42 );
}

TEST_CASE( "only the operands that are needed run", "[run]" )
{
    const auto* level = GENERATE( "-O0", "-O1" );
    CAPTURE( level );
    const Program program { "int main(void) { return (0 && 1 / 0) + (1 || 1 / 0) + (1 ? 2 : 1 / 0) + (0 ? 1 / 0 : 4); }", level };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 7 );
    CHECK( program.jit_exit_code == 7 );
}

TEST_CASE( "local variables", "[run]" )
{
    const auto* level = GENERATE( "-O0", "-O1" );
    CAPTURE( level );
    const Program program { R"(
        int main(void)
        {
            int failed = 0;
            { long long x = 40; x += 2; failed = failed ? failed : x == 42 ? 0 : 1; }
            { int a = 1, b = a + 1, c; c = b = 5; failed = failed ? failed : a == 1 && b == 5 && c == 5 ? 0 : 2; }
            { int x = 1; { int x = 2; x = 3; } failed = failed ? failed : x == 1 ? 0 : 3; }
            { int x = 1; { x = 3; }; failed = failed ? failed : x == 3 ? 0 : 4; }
            { int i = 5; int a = i++, b = ++i, c = i--, d = --i; failed = failed ? failed : a == 5 && b == 7 && c == 7 && d == 5 ? 0 : 5; }
            { unsigned char c = 255; c++; failed = failed ? failed : c == 0 ? 0 : 6; }
            { signed char c = 127; c += 1; failed = failed ? failed : c == -128 ? 0 : 7; }
            { short s = -1; unsigned short u = s; failed = failed ? failed : u == 65535 ? 0 : 8; }
            { bool b = 0x100000000; b++; failed = failed ? failed : b == 1 ? 0 : 9; }
            { int x = (char) 300 + (bool) 7 + (unsigned char) -1; failed = failed ? failed : x == 300 ? 0 : 10; }
            { int x = 'a' + '\n' + '\xff' + true; failed = failed ? failed : x == 107 ? 0 : 11; }
            { int x = 1; 0 && (x = 2); 1 || (x = 3); 1 && (x += 4); failed = failed ? failed : x == 5 ? 0 : 12; }
            { int x = 0, y = 0; x == 0 ? (y = 7) : (x = 9); failed = failed ? failed : x == 0 && y == 7 ? 0 : 13; }
            { int x = 100; x -= 1; x *= 2; x /= 3; x %= 50; x <<= 3; x >>= 1; x &= 100; x |= 3; x ^= 1; failed = failed ? failed : x == 66 ? 0 : 14; }
            return failed;
        })",
                            level };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 0 );
    CHECK( program.jit_exit_code == 0 );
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
