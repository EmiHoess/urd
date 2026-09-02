#pragma once

#include <structured_layout/schema.hpp>
#include <structured_layout/detail/array_indices.hpp>
#include <urd/unrolled_indices.hpp>

namespace structured_layout::detail {

template<class record, class outer_layout, class path>
struct batch_geometry : urd::detail::inline_geometry<path> {
    template<class type, class layout, class steps>
    static constexpr std::size_t decode_node(std::size_t rows, std::size_t pos, std::size_t* out) {
        if constexpr (steps::width == 0) return 0;
        else if constexpr (!steps::axes || std::is_same_v<layout, aos_layout> ||
                           schema_kind_v<type> != schema_kind::record) {
            urd::detail::inline_geometry<steps>::decode(pos, out);
            return pos / steps::width;
        } else if constexpr (requires { layout::extent; }) {
            auto base = pos / steps::width / layout::extent * layout::extent;
            return base + decode_node<type, soa_layout, steps>(
                (std::min)(rows - base, std::size_t{layout::extent}), pos - base * steps::width, out);
        } else {
            using field = urd::member_value_t<steps::step::member>;
            using tail = typename steps::tail;
            if constexpr (is_array_field_v<field>) {
                using traits = array_field_traits<field>;
                using inner = typename traits::layout;
                constexpr auto n = traits::extent;
                auto p = decode_node<typename traits::value_type, inner, typename tail::tail>(
                    rows * n, pos, out + 1);
                auto indices = array_indices<inner>(p, rows, n);
                *out = indices.second;
                return indices.first;
            } else return decode_node<field, layout_of_t<field>, tail>(rows, pos, out);
        }
    }
    static constexpr auto coordinates(std::size_t rows, std::size_t pos) {
        std::array<std::size_t, path::axes + 1> out{};
        out[0] = decode_node<record, outer_layout, path>(rows, pos, out.data() + 1);
        return out;
    }
};

}
