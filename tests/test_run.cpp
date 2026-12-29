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

TEST_CASE( "if and loops", "[run]" )
{
    const auto* level = GENERATE( "-O0", "-O1" );
    CAPTURE( level );
    const Program program { R"(
        int main(void)
        {
            int failed = 0;
            { int s = 0; for (int i = 1; i <= 10; i++) { if (i == 5) continue; s += i; } failed = failed ? failed : s == 50 ? 0 : 1; }
            { int i = 0; while (i < 7) i++; failed = failed ? failed : i == 7 ? 0 : 2; }
            { int i = 0; do i++; while (0); failed = failed ? failed : i == 1 ? 0 : 3; }
            { int i = 0; do { if (++i < 4) continue; break; } while (true); failed = failed ? failed : i == 4 ? 0 : 4; }
            { int i = 0; for (;;) if (i++ == 9) break; failed = failed ? failed : i == 10 ? 0 : 5; }
            { int i = 1; for (int i = 5; i; i--) { int i = 9; i++; } failed = failed ? failed : i == 1 ? 0 : 6; }
            { int i, j; for (i = 0, j = 10; i < j; i++, j--) ; failed = failed ? failed : i == 5 && j == 5 ? 0 : 7; }
            { int x = 3; if (x == 1) x = 10; else if (x == 3) x = 30; else x = 50; failed = failed ? failed : x == 30 ? 0 : 8; }
            { int x = 0; if (0) if (1) x = 1; else x = 2; failed = failed ? failed : x == 0 ? 0 : 9; }
            { int n = 0; for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) { if (j == 2) break; n++; } n += 10; }
              failed = failed ? failed : n == 48 ? 0 : 10; }
            { int x = (1, 2, 3); failed = failed ? failed : x == 3 ? 0 : 11; }
            { int i = 0; while (1) { i++; if (i < 3) continue; else break; i = 100; } failed = failed ? failed : i == 3 ? 0 : 12; }
            {
                int count = 0;
                for (int n = 2; n < 100; n++)
                {
                    bool prime = true;
                    for (int d = 2; d * d <= n; d++)
                        if (n % d == 0) { prime = false; break; }
                    if (prime) count++;
                }
                failed = failed ? failed : count == 25 ? 0 : 13;
            }
            return failed;
        })",
                            level };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 0 );
    CHECK( program.jit_exit_code == 0 );
}

TEST_CASE( "a function that returns inside a loop or both branches", "[run]" )
{
    const auto* text = GENERATE( "for (;;) { for (;;) return 42; }", "if (1) return 42; else return 1;",
                                 "do return 42; while (1); return 1;", "while (1) { if (1) { return 42; } else { continue; } }" );
    CAPTURE( text );

    const Program program { std::format( "int main(void) {{ {} }}", text ) };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 42 );
    CHECK( program.jit_exit_code == 42 );
}

TEST_CASE( "functions", "[run]" )
{
    const auto* level = GENERATE( "-O0", "-O1" );
    CAPTURE( level );
    const Program program { R"(
        int putchar(int c);
        int fib(int);
        bool is_odd(unsigned n);
        bool is_even(unsigned n) { return n == 0 ? true : is_odd(n - 1); }
        bool is_odd(unsigned n) { return n == 0 ? false : is_even(n - 1); }
        void print(int n) { if (n >= 10) print(n / 10); putchar('0' + n % 10); }
        void nothing(void) { return; }
        int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
        unsigned char low(unsigned char c) { c++; return c; }
        long long mix(char a, short b, int c, long long d, bool e, unsigned char f, int, long long h)
        { return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + h * 1000000; }
        int main(void)
        {
            if (fib(15) != 610) return 1;
            if (!is_even(10) || is_even(7)) return 2;
            if (low(255) != 0 || low(256 + 7) != 8) return 3;
            if (mix(1, 2, 3, 4, 50, 6, 99, 7) != 7614321) return 4;
            if (mix(-1, -1, -1, -1, 0, 0, 0, -1) != -1001111) return 5;
            int x = 1;
            { int fib = 20; x = fib; }
            (void) x, nothing();
            x ? nothing() : (void) 0;
            print(fib(x));
            return x == 20 ? 0 : 6;
        })",
                            level };
    CAPTURE( program.output );
    CHECK( program.compiled == 0 );
    CHECK( program.exit_code == 0 );
    CHECK( program.jit_exit_code == 0 );
    CHECK( program.output == "6765" );
}

TEST_CASE( "a function defined twice is an error", "[run]" )
{
    const Program program { "int main(void) { return 1; } int main(void) { return 2; }" };
    CHECK( program.compiled == 1 );
    CHECK( program.output.contains( "E0320" ) );
}

TEST_CASE( "a program that does not parse is not linked", "[run]" )
{
    const Program program { "int main(void) { return }" };
    CHECK( program.compiled == 1 );
    CHECK( program.output.contains( "E0300" ) );
    CHECK_FALSE( program.output.contains( "E0401" ) );
}
