#pragma once

#include <urd/batch_reference.hpp>
#include <urd/detail/reflected_batch.hpp>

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
    else if constexpr (std::is_class_v<type> && std::is_aggregate_v<type>) {
        auto fields = batch_fields<cursor>{access};
#if urd_has_reflection
        if constexpr (!requires { urd_batch_members(static_cast<type*>(nullptr), fields); })
            return reflected_batch_record<type, decltype(fields)>::make(fields);
        else
#endif
            return urd_batch_members(static_cast<type*>(nullptr), fields);
    }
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
