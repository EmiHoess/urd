#pragma once
#include <tuple>
#include <type_traits>
#include <utility>

namespace urd::reflect::detail {

template<typename type, typename argument_tuple>
struct is_aggregate_ctor : std::false_type {};

template<typename type, typename... arguments>
struct is_aggregate_ctor<type, std::tuple<arguments...>>
    : std::bool_constant<(requires { type(std::declval<arguments>()...); }
#if defined(__EDG__)
        && (!std::is_aggregate_v<type> || requires { type{std::declval<arguments>()...}; })
#endif
        ) ||
        (std::is_aggregate_v<type> && requires { type{{std::declval<arguments>()}...}; })> {};

} // namespace urd::reflect::detail
