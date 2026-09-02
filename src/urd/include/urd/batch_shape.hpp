#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <type_traits>
#include <utility>

#include <urd/member_pointer.hpp>

namespace urd {

template<auto pointer>
struct batch_member {
    static constexpr auto member = pointer;
};

template<std::size_t length>
struct batch_subscript {
    static constexpr std::size_t extent = length;
};

template<class... steps>
struct batch_path;

template<>
struct batch_path<> {
    static constexpr std::size_t width = 1;
    static constexpr std::size_t axes = 0;
};

template<class first, class... rest>
struct batch_path<first, rest...> {
    using step = first;
    using tail = batch_path<rest...>;
private:
    template<auto member>
    static constexpr std::size_t step_extent(batch_member<member>) { return 1; }
    template<std::size_t count>
    static constexpr std::size_t step_extent(batch_subscript<count>) { return count; }
public:
    static constexpr std::size_t extent = step_extent(first{});
    static_assert(extent == 0 || tail::width <= std::numeric_limits<std::size_t>::max() / extent);
    static constexpr std::size_t width = extent * tail::width;
    template<class item> struct is_index : std::false_type {};
    template<std::size_t n> struct is_index<batch_subscript<n>> : std::true_type {};
    static constexpr std::size_t axes = tail::axes + is_index<first>::value;
};

namespace detail {

template<class operation, std::size_t... indices>
constexpr void expand_indices(operation& op, std::index_sequence<indices...>) {
    (op(indices), ...);
}

template<std::size_t count, class operation>
constexpr void expand_batch(operation&& op) {
    if constexpr (count <= 32) expand_indices(op, std::make_index_sequence<count>{});
    else for (std::size_t i = 0; i < count; ++i) op(i);
}

template<class t, class = void>
struct batch_array {};

template<class t, std::size_t n>
struct batch_array<t[n]> {
    using element = t;
    static constexpr std::size_t extent = n;
};

template<class t, std::size_t n>
struct batch_array<std::array<t, n>> {
    using element = t;
    static constexpr std::size_t extent = n;
};

template<class t>
struct batch_array<t, std::void_t<typename t::value_type, decltype(t::extent)>> {
    using element = typename t::value_type;
    static constexpr std::size_t extent = t::extent;
};

template<class path, class step> struct append_batch_step;
template<class... steps, class step>
struct append_batch_step<batch_path<steps...>, step> { using type = batch_path<steps..., step>; };

template<class t, class path, class = void, auto... members>
struct selected_path;

template<class t, class path>
struct selected_path<t, path, void> { using type = path; };

template<class t, class path, auto member, auto... rest>
struct selected_path<t, path, void, member, rest...> {
    static_assert(std::is_same_v<t, member_owner_t<member>>);
    using next = typename append_batch_step<path, batch_member<member>>::type;
    using type = typename selected_path<member_value_t<member>, next, int, rest...>::type;
};

template<class t, class path, auto... members>
struct selected_path<t, path, int, members...> {
    template<class u, class = void>
    struct select : selected_path<u, path, void, members...> {};
    template<class u>
    struct select<u, std::void_t<typename batch_array<u>::element>> {
        using array = batch_array<u>;
        using next = typename append_batch_step<path, batch_subscript<array::extent>>::type;
        using type = typename selected_path<typename array::element, next, int, members...>::type;
    };
    using type = typename select<t>::type;
};

}

template<class record, auto... members>
using selected_batch_path = typename detail::selected_path<record, batch_path<>, int, members...>::type;

}
