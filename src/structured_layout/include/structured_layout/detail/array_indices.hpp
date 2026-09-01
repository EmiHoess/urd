#pragma once

#include <algorithm>
#include <utility>
#include <structured_layout/layout_tags.hpp>

namespace structured_layout::detail {

template<class layout>
constexpr std::pair<std::size_t, std::size_t> array_indices(
    std::size_t physical, std::size_t rows, std::size_t extent) noexcept {
    if (rows == 0 || extent == 0) return {};
    if constexpr (std::is_same_v<layout, aos_layout>) {
        return {physical / extent, physical % extent};
    } else if constexpr (std::is_same_v<layout, soa_layout>) {
        return {physical % rows, physical / rows};
    } else {
        constexpr std::size_t tile = layout::extent;
        auto base = physical / extent / tile * tile;
        auto live = (std::min)(tile, rows - base);
        auto offset = physical - base * extent;
        return {base + offset % live, offset / live};
    }
}

}
