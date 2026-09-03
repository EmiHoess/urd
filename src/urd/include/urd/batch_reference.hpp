#pragma once

#include <concepts>
#include <tuple>
#include <type_traits>
#include <utility>

#include <urd/unrolled_indices.hpp>

namespace urd::detail {

template<class object>
constexpr decltype(auto) batch_value(object&& value) {
    if constexpr (requires { value.value(); } && !std::is_lvalue_reference_v<object>)
        return value.value();
    else return std::forward<object>(value);
}

template<auto member, auto... rest, class object>
constexpr decltype(auto) object_member(object&& value) {
    if constexpr (sizeof...(rest))
        return object_member<rest...>(value.*member);
    else return (value.*member);
}

template<auto... members, class object>
constexpr decltype(auto) read_members(object&& value) {
    if constexpr (!sizeof...(members))
        return batch_value(std::forward<object>(value));
    else if constexpr (requires { value.template get<members...>(); })
        return value.template get<members...>();
    else return object_member<members...>(batch_value(std::forward<object>(value)));
}

template<class path, std::size_t axis, auto... members, class object, class indices>
constexpr decltype(auto) read_lane(object&& value, indices const& axes, std::size_t lane) {
    if constexpr (std::is_same_v<path, batch_path<>>) {
        return read_members<members...>(std::forward<object>(value));
    } else if constexpr (requires { path::step::member; }) {
        return read_lane<typename path::tail, axis, members..., path::step::member>(
            std::forward<object>(value), axes, lane);
    } else {
        auto&& field = read_members<members...>(std::forward<object>(value));
        return read_lane<typename path::tail, axis + 1>(
            field[std::get<axis>(axes)[lane]], axes, lane);
    }
}

template<class owner, class path, class... axes>
struct batch_cursor {
    owner* rows;
    std::tuple<axes...> indices;

    template<class step>
    constexpr auto select() const {
        using next = typename append_batch_step<path, step>::type;
        return batch_cursor<owner, next, axes...>{rows, indices};
    }

    template<class step, class axis>
    constexpr auto index(axis value) const {
        using next = typename append_batch_step<path, step>::type;
        return batch_cursor<owner, next, axes..., axis>{
            rows, std::tuple_cat(indices, std::tuple{value})};
    }

    constexpr std::size_t size() const {
        return std::apply([](auto const&... axis) { return (std::min)({axis.size()...}); }, indices);
    }

    constexpr decltype(auto) locate_lane(std::size_t n) const {
        auto row = std::get<0>(indices)[n];
        if constexpr (requires { urd_batch_row(*rows, row); })
            return read_lane<path, 1>(urd_batch_row(*rows, row), indices, n);
        else return read_lane<path, 1>((*rows)[row], indices, n);
    }

    constexpr decltype(auto) lane(std::size_t n) const {
        auto& value = locate_lane(n);
        if constexpr (std::is_const_v<owner>) return std::as_const(value);
        else return (value);
    }

    template<std::size_t... dimensions>
    constexpr bool increment_matched(std::index_sequence<dimensions...>) const {
        using first_axis = std::tuple_element_t<0, std::tuple<axes...>>;
        using geometry = typename first_axis::geometry;
        if constexpr (std::is_same_v<path, typename geometry::selected> &&
                      ((axes::axis == dimensions && std::is_same_v<typename axes::geometry, geometry>) && ...) &&
                      requires { urd_batch_increment(*rows, path{}, std::get<0>(indices)); }) {
            auto first = std::get<0>(indices);
            if (first.rows == rows->size() &&
                ((std::get<dimensions>(indices).offset == first.offset &&
                  std::get<dimensions>(indices).rows == first.rows &&
                  axes::capacity == first_axis::capacity) && ...))
                return urd_batch_increment(*rows, path{}, first);
        }
        return false;
    }

    constexpr void increment() const requires requires { ++lane(0); } {
        if (increment_matched(std::index_sequence_for<axes...>{})) return;
        constexpr auto width = std::tuple_element_t<0, std::tuple<axes...>>::capacity;
        if (size() == width) {
            expand_batch<width>([&](auto n) { ++lane(n); });
        } else {
            for (std::size_t n = 0; n < size(); ++n) ++lane(n);
        }
    }
};

template<class cursor>
struct batch_leaf {
    cursor access;
    constexpr decltype(auto) operator[](std::size_t n) const { return access.lane(n); }
    constexpr std::size_t size() const { return access.size(); }

    constexpr batch_leaf operator++() const requires requires { access.increment(); } {
        access.increment();
        return *this;
    }
};

}
