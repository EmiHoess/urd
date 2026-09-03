#pragma once

#include <urd/batch_proxy.hpp>
#include <urd/reflection.hpp>
#include <urd/types/tuple.hpp>

namespace urd::v2::detail {

template<class logical, class column>
constexpr decltype(auto) column_at(column& values, std::size_t pos);

template<class logical, class column>
struct indexed_column {
    column& values;
    std::size_t row;

    constexpr decltype(auto) operator[](std::size_t index) const {
        using array = urd::detail::batch_array<logical>;
        return column_at<typename array::element>(values, row * array::extent + index);
    }
};

template<class column>
struct record_column {
    column& fields;
    std::size_t row;

    template<auto member, auto... rest>
    constexpr decltype(auto) get() const {
        auto& values = urd::v2::get<urd::member_index(member)>(fields);
        if constexpr (sizeof...(rest)) {
            auto&& child = column_at<urd::member_value_t<member>>(values, row);
            return urd::detail::read_members<rest...>(child);
        } else return column_at<urd::member_value_t<member>>(values, row);
    }
};

template<class logical, class column>
constexpr decltype(auto) column_at(column& values, std::size_t pos) {
    if constexpr (requires { typename column::value_type; } &&
                  requires { { values[pos] } -> std::convertible_to<logical const&>; })
        return (values[pos]);
    else if constexpr (requires { typename urd::detail::batch_array<logical>::element; })
        return indexed_column<logical, column>{values, pos};
    else
        return record_column<column>{values, pos};
}

}
