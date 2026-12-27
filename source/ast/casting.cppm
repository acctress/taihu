module;
#include <cassert>

export module taihu.ast:casting;
import std;

export namespace taihu::ast
{
    template < typename To, typename From >
    [[nodiscard]] bool isa( const From* value ) noexcept
    { return value && To::classof( value ); }

    template < typename To, typename From >
    [[nodiscard]] auto* cast( From* value ) noexcept
    {
        using Res = std::conditional_t< std::is_const_v< From >, const To, To >;
        assert( isa< To >( value ) );
        return static_cast< Res* >( value );
    }

    template < typename To, typename From >
    [[nodiscard]] auto* dyn_cast( From* value ) noexcept
    {
        using Res = std::conditional_t< std::is_const_v< From >, const To, To >;
        return isa< To >( value ) ? static_cast< Res* >( value ) : nullptr;
    }
} // namespace taihu::ast