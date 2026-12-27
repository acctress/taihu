#include <catch2/catch_test_macros.hpp>

#include "support.hh"

using namespace taihu;
using lex::decode_literal;

namespace
{
    using Units = std::vector< std::uint32_t >;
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
