#pragma once

#include <urd/batch_reference.hpp>

namespace urd {

namespace detail {

template<class type, class cursor>
constexpr auto make_batch_proxy(cursor access);

template<class array, class cursor>
struct batch_array_proxy {
    cursor access;
    template<class geometry, std::size_t dimension, std::size_t width>
    constexpr auto operator[](batch_axis<geometry, dimension, width> axis) const {
        using traits = batch_array<array>;
        return make_batch_proxy<typename traits::element>(
            access.template index<batch_subscript<traits::extent>>(axis));
    }
};

template<class cursor>
struct batch_fields {
    cursor access;

    template<auto member>
    constexpr auto field() const {
        return make_batch_proxy<member_value_t<member>>(
            access.template select<batch_member<member>>());
    }
};

template<class type, class cursor>
constexpr auto make_batch_proxy(cursor access) {
    if constexpr (requires { typename batch_array<type>::element; })
        return batch_array_proxy<type, cursor>{access};
    else if constexpr (std::is_class_v<type> && std::is_aggregate_v<type>)
        return urd_batch_members(static_cast<type*>(nullptr), batch_fields<cursor>{access});
    else
        return batch_leaf<cursor>{access};
}

}

template<class owner, class geometry, std::size_t width>
constexpr auto batch_element(owner& rows, batch_axis<geometry, 0, width> axis) {
    using cursor = detail::batch_cursor<owner, batch_path<>, decltype(axis)>;
    return detail::make_batch_proxy<typename owner::value_type>(cursor{&rows, {axis}});
}

}
