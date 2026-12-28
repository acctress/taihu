#include <catch2/catch_test_macros.hpp>

#include "support.hh"

import taihu.ast;

using namespace taihu;
using ast::ASTCtx;
using ast::BuiltinType;
using ast::QualType;
using ast::TargetInfo;

namespace
{
    constexpr TargetInfo linux_target { .long_width = 64, .long_double_width = 128, .wchar_width = 32 };

    struct Types
    {
        support::SourceManager sources;
        ASTCtx                 ctx;

        explicit Types( const TargetInfo target = {} ) : ctx { sources, target } { }
    };

    [[nodiscard]] bool same( const QualType a, const QualType b )
    { return a.get_type_ptr() == b.get_type_ptr() && a.get_cvr_quals() == b.get_cvr_quals(); }
}

TEST_CASE( "types print the way C writes them", "[types]" )
{
    Types       types;
    auto&       ctx       = types.ctx;
    const auto  pointer   = ctx.get_pointer_type( ctx.int_ty );
    const auto  array     = ctx.get_constant_array_type( ctx.int_ty, 3 );
    const auto  const_ptr = QualType { pointer.get_type_ptr(), QualType::const_ };

    CHECK( ctx.unsigned_long_long_ty.as_string() == "unsigned long long" );
    CHECK( ctx.char_ty.as_string() == "char" );
    CHECK( ctx.char_ty.with_const().as_string() == "const char" );
    CHECK( pointer.as_string() == "int *" );
    CHECK( const_ptr.as_string() == "int *const" );
    CHECK( ctx.get_pointer_type( const_ptr ).as_string() == "int *const *" );
    CHECK( ctx.get_pointer_type( ctx.char_ty.with_const() ).as_string() == "const char *" );
    CHECK( array.as_string() == "int[3]" );
    CHECK( ctx.get_constant_array_type( array, 2 ).as_string() == "int[2][3]" );
    CHECK( ctx.get_constant_array_type( pointer, 3 ).as_string() == "int *[3]" );
    CHECK( ctx.get_pointer_type( array ).as_string() == "int (*)[3]" );
    CHECK( QualType { ctx.int_ty.get_type_ptr(), QualType::const_ | QualType::volatile_ }.as_string() == "const volatile int" );
}

TEST_CASE( "equal types are the same object", "[types]" )
{
    Types types;
    auto& ctx = types.ctx;

    CHECK( same( ctx.get_pointer_type( ctx.int_ty ), ctx.get_pointer_type( ctx.int_ty ) ) );
    CHECK_FALSE( same( ctx.get_pointer_type( ctx.int_ty ), ctx.get_pointer_type( ctx.unsigned_int_ty ) ) );
    CHECK_FALSE( same( ctx.get_pointer_type( ctx.int_ty ), ctx.get_pointer_type( ctx.int_ty.with_const() ) ) );

    CHECK( same( ctx.get_constant_array_type( ctx.int_ty, 3 ), ctx.get_constant_array_type( ctx.int_ty, 3 ) ) );
    CHECK_FALSE( same( ctx.get_constant_array_type( ctx.int_ty, 3 ), ctx.get_constant_array_type( ctx.int_ty, 4 ) ) );
}

TEST_CASE( "qualifiers", "[types]" )
{
    Types      types;
    const auto type = types.ctx.int_ty.with_const();

    CHECK( type.is_const_qualified() );
    CHECK_FALSE( types.ctx.int_ty.is_const_qualified() );
    CHECK( same( type.get_unqualified_type(), types.ctx.int_ty ) );
    CHECK( QualType {}.is_null() );
}

TEST_CASE( "type categories", "[types]" )
{
    Types types;
    auto& ctx = types.ctx;

    for ( const auto type : { ctx.bool_ty, ctx.unsigned_char_ty, ctx.unsigned_short_ty, ctx.unsigned_int_ty, ctx.unsigned_long_ty,
                              ctx.unsigned_long_long_ty } )
    {
        CAPTURE( type.as_string() );
        CHECK( type->is_int_type() );
        CHECK( type->is_unsigned_int_type() );
        CHECK_FALSE( type->is_signed_int_type() );
        CHECK( type->is_arithmetic_type() );
        CHECK( type->is_scalar_type() );
    }

    for ( const auto type : { ctx.char_ty, ctx.signed_char_ty, ctx.short_ty, ctx.int_ty, ctx.long_ty, ctx.long_long_ty } )
    {
        CAPTURE( type.as_string() );
        CHECK( type->is_int_type() );
        CHECK( type->is_signed_int_type() );
        CHECK_FALSE( type->is_unsigned_int_type() );
        CHECK_FALSE( type->is_real_float_type() );
    }

    for ( const auto type : { ctx.float_ty, ctx.double_ty, ctx.long_double_ty } )
    {
        CAPTURE( type.as_string() );
        CHECK( type->is_real_float_type() );
        CHECK( type->is_arithmetic_type() );
        CHECK_FALSE( type->is_int_type() );
    }

    CHECK( ctx.void_ty->is_void_type() );
    CHECK_FALSE( ctx.void_ty->is_scalar_type() );

    const auto pointer = ctx.get_pointer_type( ctx.int_ty );
    CHECK( pointer->is_pointer_type() );
    CHECK( pointer->is_scalar_type() );
    CHECK_FALSE( pointer->is_arithmetic_type() );
    CHECK( same( pointer->get_pointee_type(), ctx.int_ty ) );
    CHECK( ctx.int_ty->get_pointee_type().is_null() );

    const auto array = ctx.get_constant_array_type( ctx.int_ty, 3 );
    CHECK( array->is_array_type() );
    CHECK_FALSE( array->is_scalar_type() );
}

TEST_CASE( "plain char follows the target", "[types]" )
{
    CHECK( Types {}.ctx.char_ty->is_signed_int_type() );
    CHECK( Types { { .char_is_signed = false } }.ctx.char_ty->is_unsigned_int_type() );
}

TEST_CASE( "sizes in bits follow the target", "[types]" )
{
    Types windows;
    Types linux_types { linux_target };

    CHECK( windows.ctx.get_type_size( windows.ctx.char_ty ) == 8 );
    CHECK( windows.ctx.get_type_size( windows.ctx.short_ty ) == 16 );
    CHECK( windows.ctx.get_type_size( windows.ctx.int_ty ) == 32 );
    CHECK( windows.ctx.get_type_size( windows.ctx.long_ty ) == 32 );
    CHECK( windows.ctx.get_type_size( windows.ctx.long_long_ty ) == 64 );
    CHECK( windows.ctx.get_type_size( windows.ctx.float_ty ) == 32 );
    CHECK( windows.ctx.get_type_size( windows.ctx.long_double_ty ) == 64 );
    CHECK( windows.ctx.get_type_size( windows.ctx.wide_char_ty ) == 16 );

    CHECK( linux_types.ctx.get_type_size( linux_types.ctx.long_ty ) == 64 );
    CHECK( linux_types.ctx.get_type_size( linux_types.ctx.long_double_ty ) == 128 );
    CHECK( linux_types.ctx.get_type_size( linux_types.ctx.wide_char_ty ) == 32 );

    const auto row = windows.ctx.get_constant_array_type( windows.ctx.int_ty, 3 );
    CHECK( windows.ctx.get_type_size( windows.ctx.get_pointer_type( row ) ) == 64 );
    CHECK( windows.ctx.get_type_size( windows.ctx.get_constant_array_type( row, 2 ) ) == 192 );
}

TEST_CASE( "C23 6.3.1.1 integer ranks", "[types]" )
{
    Types      types;
    auto&      ctx   = types.ctx;
    const auto order = std::array { ctx.bool_ty, ctx.char_ty, ctx.short_ty, ctx.int_ty, ctx.long_ty, ctx.long_long_ty };

    for ( std::size_t i { 1 }; i < order.size(); ++i ) CHECK( ctx.get_integer_rank( order[ i - 1 ] ) < ctx.get_integer_rank( order[ i ] ) );

    for ( const auto type : { ctx.signed_char_ty, ctx.short_ty, ctx.int_ty, ctx.long_ty, ctx.long_long_ty } )
        CHECK( ctx.get_integer_rank( type ) == ctx.get_integer_rank( ctx.get_corresponding_unsigned_type( type ) ) );

    CHECK( ctx.get_floating_rank( ctx.float_ty ) < ctx.get_floating_rank( ctx.double_ty ) );
    CHECK( ctx.get_floating_rank( ctx.double_ty ) < ctx.get_floating_rank( ctx.long_double_ty ) );
}

TEST_CASE( "C23 6.3.1.1p2 integer promotions", "[types]" )
{
    Types types;
    auto& ctx = types.ctx;

    for ( const auto type : { ctx.bool_ty, ctx.char_ty, ctx.signed_char_ty, ctx.unsigned_char_ty, ctx.short_ty, ctx.unsigned_short_ty } )
    {
        CAPTURE( type.as_string() );
        CHECK( ctx.is_promotable_integer_type( type ) );
        CHECK( same( ctx.get_promoted_integer_type( type ), ctx.int_ty ) );
    }

    for ( const auto type : { ctx.int_ty, ctx.unsigned_int_ty, ctx.long_ty, ctx.unsigned_long_long_ty, ctx.float_ty } )
    {
        CAPTURE( type.as_string() );
        CHECK_FALSE( ctx.is_promotable_integer_type( type ) );
    }

    Types small { { .int_width = 16 } };
    CHECK( same( small.ctx.get_promoted_integer_type( small.ctx.short_ty ), small.ctx.int_ty ) );
    CHECK( same( small.ctx.get_promoted_integer_type( small.ctx.unsigned_short_ty ), small.ctx.unsigned_int_ty ) );
}

TEST_CASE( "casts between type classes", "[types]" )
{
    Types       types;
    const auto* integer = types.ctx.int_ty.get_type_ptr();
    const auto* pointer = types.ctx.get_pointer_type( types.ctx.int_ty ).get_type_ptr();

    CHECK( ast::isa< BuiltinType >( integer ) );
    CHECK_FALSE( ast::isa< BuiltinType >( pointer ) );
    CHECK( ast::dyn_cast< ast::PointerType >( integer ) == nullptr );
    CHECK( ast::dyn_cast< ast::PointerType >( pointer ) == pointer );
    CHECK( ast::cast< BuiltinType >( integer )->get_kind() == BuiltinType::Kind::int_ );
}

TEST_CASE( "a char range covers the whole last token", "[types]" )
{
    test::Buffer buffer { "abc + defg" };
    ASTCtx       ctx { buffer.sources };
    const auto   first = buffer.sources.location( buffer.file, 0 );
    const auto   last  = buffer.sources.location( buffer.file, 6 );

    ctx.note_token_length( last, 4 );
    const auto range = ctx.get_char_range( { first, last } );
    CHECK( range.begin.raw == first.raw );
    CHECK( range.end.raw == last.raw + 4 );
}
