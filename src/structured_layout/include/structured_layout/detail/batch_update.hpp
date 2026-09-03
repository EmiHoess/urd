#pragma once

#include <structured_layout/detail/batch_geometry.hpp>
#include <urd/batch_reference.hpp>

namespace structured_layout::detail {

template<class path, class object>
constexpr void increment_inline(object& value) {
    if constexpr (std::is_same_v<path, urd::batch_path<>>) {
        ++value;
    } else if constexpr (requires { path::step::member; }) {
        increment_inline<typename path::tail>(value.*path::step::member);
    } else {
        urd::detail::expand_batch<path::extent>([&](std::size_t i) {
            increment_inline<typename path::tail>(value[i]);
        });
    }
}

template<class record, class layout, class path, class node, class axis>
constexpr bool increment_batch_node(node& storage, axis first) {
    if constexpr (std::is_same_v<layout, aos_layout> && axis::capacity == path::width) {
        if constexpr (path::width) {
            auto& row = storage.reference(first.offset / path::width);
            increment_inline<path>(row);
        }
        return true;
    } else return false;
}

}
