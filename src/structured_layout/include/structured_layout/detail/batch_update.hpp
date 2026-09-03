#pragma once

#include <structured_layout/detail/batch_geometry.hpp>
#include <structured_layout/detail/storage.hpp>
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

template<class path, class object>
constexpr void increment_inline_at(object& value, std::size_t pos) {
    if constexpr (!path::axes) {
        increment_inline<path>(value);
    } else if constexpr (requires { path::step::member; }) {
        increment_inline_at<typename path::tail>(value.*path::step::member, pos);
    } else {
        constexpr auto stride = path::tail::width;
        increment_inline_at<typename path::tail>(value[pos / stride], pos % stride);
    }
}

template<class path, class type, std::size_t n, class layout>
constexpr void increment_segment(storage_node<type, n, layout>& node, std::size_t pos, std::size_t count) {
    constexpr auto stride = path::width;
    if constexpr (n == 0 || stride == 0) {
        return;
    } else if constexpr (requires { layout::extent; }) {
        constexpr auto tile = layout::extent * stride;
        while (count) {
            auto offset = pos % tile;
            auto take = (std::min)(count, tile - offset);
            node.visit_block(pos / stride, [&](auto& block, auto) {
                increment_segment<path>(block, offset, take);
            });
            pos += take;
            count -= take;
        }
    } else if constexpr (std::is_same_v<layout, soa_layout> && schema_kind_v<type> == schema_kind::record) {
        constexpr auto member = path::step::member;
        auto& field = std::get<urd::member_index(member)>(
            node.*urd_storage_member(static_cast<decltype(&node)>(nullptr)));
        using selected_field = urd::member_value_t<member>;
        if constexpr (is_array_field_v<selected_field>) {
            auto& elements = field.*urd_storage_member(static_cast<decltype(&field)>(nullptr));
            increment_segment<typename path::tail::tail>(elements, pos, count);
        } else {
            increment_segment<typename path::tail>(field, pos, count);
        }
    } else if constexpr (stride == 1) {
        auto* column = std::addressof(node.reference(pos));
        for (std::size_t i = 0; i < count; ++i)
            increment_inline<path>(column[i]);
    } else {
        while (count) {
            auto& value = node.reference(pos / stride);
            auto offset = pos % stride;
            auto take = (std::min)(count, stride - offset);
            if (take == stride) increment_inline<path>(value);
            else {
                for (std::size_t i = offset; i < offset + take; ++i)
                    increment_inline_at<path>(value, i);
            }
            pos += take;
            count -= take;
        }
    }
}

template<class path, std::size_t pos, class type, std::size_t n, class layout>
constexpr void increment_tile_lane(storage_node<type, n, layout>& node) {
    constexpr auto row = pos / path::width;
    static_assert(row < n);
    if constexpr (requires { layout::extent; }) {
        node.visit_block(row, [](auto& block, auto) {
            constexpr auto offset = pos % (layout::extent * path::width);
            using block_type = std::remove_reference_t<decltype(block)>;
            if constexpr (offset < block_type::size * path::width) increment_tile_lane<path, offset>(block);
        });
    } else if constexpr (std::is_same_v<layout, soa_layout> && schema_kind_v<type> == schema_kind::record) {
        constexpr auto member = path::step::member;
        auto& field = std::get<urd::member_index(member)>(node.*urd_storage_member(&node));
        if constexpr (is_array_field_v<urd::member_value_t<member>>) {
            auto& elements = field.*urd_storage_member(&field);
            increment_tile_lane<typename path::tail::tail, pos>(elements);
        } else increment_tile_lane<typename path::tail, pos>(field);
    } else increment_inline_at<path>(node.reference(row), pos % path::width);
}

template<class path, class block, std::size_t... phases>
constexpr void increment_tile_phase(block& storage, std::size_t phase, std::index_sequence<phases...>) {
    auto update = [&]<std::size_t p>() {
        [&]<std::size_t... lane>(std::index_sequence<lane...>) {
            (increment_tile_lane<path, p * path::width + lane>(storage), ...);
        }(std::make_index_sequence<path::width>{});
        return true;
    };
    static_cast<void>(((phase == phases && update.template operator()<phases>()) || ...));
}

template<class record, class layout, class path, class node, class axis>
constexpr bool increment_batch_node(node& storage, axis first) {
    if constexpr (std::is_same_v<layout, aos_layout> && axis::capacity == path::width) {
        if constexpr (path::width) {
            auto& row = storage.reference(first.offset / path::width);
            increment_inline<path>(row);
        }
        return true;
    } else if constexpr (requires { layout::extent; }) {
        if constexpr (axis::capacity == path::width && path::width <= 32 && layout::extent <= 8) {
            storage.visit_block(first.offset / path::width, [&](auto& block, auto phase) {
                using block_type = std::remove_reference_t<decltype(block)>;
                increment_tile_phase<path>(block, phase, std::make_index_sequence<block_type::size>{});
            });
        } else increment_segment<path>(storage, first.offset, first.size());
        return true;
    } else {
        increment_segment<path>(storage, first.offset, first.size());
        return true;
    }
}

}
