#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <tuple>
#include <type_traits>
#include <utility>

#include <urd/batch_shape.hpp>

namespace urd {

namespace detail {

template<class path>
struct inline_geometry {
    using selected = path;
    template<class remaining = path>
    static constexpr void decode(std::size_t ordinal, std::size_t* out) {
        if constexpr (remaining::width && remaining::axes) {
            if constexpr (requires { remaining::step::extent; }) {
                *out++ = ordinal / remaining::tail::width % remaining::extent;
            }
            decode<typename remaining::tail>(ordinal, out);
        }
    }
    static constexpr auto coordinates(std::size_t, std::size_t ordinal) {
        std::array<std::size_t, path::axes + 1> out{};
        if constexpr (path::width) {
            out[0] = ordinal / path::width;
            decode(ordinal, out.data() + 1);
        }
        return out;
    }
};

}

template<class policy, std::size_t dimension, std::size_t width>
struct batch_axis {
    using geometry = policy;
    static constexpr std::size_t axis = dimension;
    static constexpr std::size_t capacity = width;
    std::size_t rows;
    std::size_t offset;

    constexpr std::size_t size() const {
        return (std::min)(width, rows * policy::selected::width - offset);
    }
    constexpr std::size_t operator[](std::size_t lane) const {
        return policy::coordinates(rows, offset + lane)[dimension];
    }
};

template<class geometry, std::size_t width>
struct batch_indices_range {
    std::size_t rows;

    struct iterator {
        std::size_t rows;
        std::size_t offset;
        template<std::size_t... axes>
        static auto tuple_type(std::index_sequence<axes...>) -> std::tuple<batch_axis<geometry, axes, width>...>;
        using value_type = decltype(tuple_type(std::make_index_sequence<1 + geometry::selected::axes>{}));
        using iterator_concept = std::input_iterator_tag;
        constexpr auto operator*() const {
            return [&]<std::size_t... axes>(std::index_sequence<axes...>) {
                return std::tuple{batch_axis<geometry, axes, width>{rows, offset}...};
            }(std::make_index_sequence<1 + geometry::selected::axes>{});
        }
        constexpr iterator& operator++() {
            if constexpr (geometry::selected::width % width == 0) offset += width;
            else offset += (std::min)(width, rows * geometry::selected::width - offset);
            return *this;
        }
        constexpr void operator++(int) { ++*this; }
        using difference_type = std::ptrdiff_t;
        constexpr bool operator==(std::default_sentinel_t) const {
            return offset == rows * geometry::selected::width;
        }
    };
    constexpr iterator begin() const { return {rows, 0}; }
    constexpr auto end() const { return std::default_sentinel; }
};

template<class owner>
concept batch_owner = requires { typename owner::value_type; } &&
    (requires(owner& rows) { urd_batch_geometry(rows, batch_path<>{}); } ||
     requires(owner& rows) { rows[std::size_t{}]; });

template<std::size_t width, auto... members, batch_owner owner>
constexpr auto unrolled_indices_with_width(owner& rows) {
    using path = selected_batch_path<typename owner::value_type, members...>;
    static_assert(width > 0);
    if constexpr (requires { urd_batch_geometry(rows, path{}); }) {
        using geometry = decltype(urd_batch_geometry(rows, path{}));
        return batch_indices_range<geometry, width>{rows.size()};
    } else {
        return batch_indices_range<detail::inline_geometry<path>, width>{rows.size()};
    }
}

template<auto... members, batch_owner owner>
constexpr auto unrolled_indices(owner& rows) {
    using path = selected_batch_path<typename owner::value_type, members...>;
    return unrolled_indices_with_width<(path::width ? path::width : 1), members...>(rows);
}

}
