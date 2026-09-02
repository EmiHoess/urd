#include <structured_layout/array.hpp>
#include <urd/types/struct_container.hpp>
#if __has_include(<structured_layout/experimental/generated_union/named_array.hpp>)
#include <structured_layout/experimental/generated_union/named_array.hpp>
#endif
#if __has_include(<structured_layout/experimental/named_array.hpp>) && defined(__cpp_impl_reflection)
#include <structured_layout/experimental/named_array.hpp>
#endif

#include <algorithm>
#include <array>
#include <ranges>
#include <type_traits>
#include <utility>

namespace sl = structured_layout;
using urd::storage_order;

struct point { int x; float tag; int y; };
template<class inner_layout> struct row {
    sl::array_field<point, 3, inner_layout> samples;
    float tag;
};

template<class outer_layout, class inner_layout>
bool check_pair() {
    using record = row<inner_layout>;
    sl::array<record, 5, outer_layout> rows;
    std::array<int*, 30> expected{};
    std::size_t count = 0;
    auto address = [&](std::size_t i, std::size_t j, bool y) {
        auto sample = rows[i].template get<&record::samples>()[j];
        return y ? &sample.template get<&point::y>() : &sample.template get<&point::x>();
    };
    constexpr bool inline_rows = std::is_same_v<outer_layout, sl::aos_layout>;
    constexpr auto outer_width = std::is_same_v<outer_layout, sl::aosoa_layout<2>> ? 2u : 5u;
    for (unsigned first = 0; first < 5; first += outer_width) {
        auto end = std::min(5u, first + outer_width);
        if constexpr (inline_rows || std::is_same_v<inner_layout, sl::aos_layout>) {
            for (auto i = first; i < end; ++i)
                for (unsigned j = 0; j < 3; ++j)
                    for (bool y : {false, true}) expected[count++] = address(i, j, y);
        } else {
            constexpr bool blocked = std::is_same_v<inner_layout, sl::aosoa_layout<2>>;
            const unsigned width = blocked ? 2 : end - first;
            std::array<std::pair<unsigned, unsigned>, 15> elements{};
            std::size_t used = 0;
            for (auto group = first; group < end; group += width)
                for (unsigned j = 0; j < 3; ++j)
                    for (auto i = group; i < std::min(end, group + width); ++i)
                        elements[used++] = {i, j};
            const auto lanes = blocked ? 2u : used;
            for (std::size_t start = 0; start < used; start += lanes)
                for (bool y : {false, true})
                    for (auto p = start; p < std::min(start + lanes, used); ++p)
                        expected[count++] = address(elements[p].first, elements[p].second, y);
        }
    }
    auto view = rows.template leaves<int>(storage_order);
    static_assert(std::ranges::input_range<decltype(view)>);
    std::size_t n = 0;
    for (int& leaf : view) {
        if (n == expected.size() || &leaf != expected[n]) return false;
        leaf = static_cast<int>(++n);
    }
    if (n != 30) return false;
    n = 0;
    auto const& read = rows;
    for (auto& leaf : read.template leaves<int>(storage_order)) {
        static_assert(std::is_same_v<decltype(leaf), int const&>);
        if (&leaf != expected[n] || leaf != static_cast<int>(++n)) return false;
    }
    for (float& tag : rows.template leaves<float>(storage_order))
        if (tag != 0.f) return false;
    return n == expected.size() && std::ranges::empty(rows.template leaves<double>(storage_order));
}

template<class outer_layout> bool all_inner() {
    return check_pair<outer_layout, sl::aos_layout>() && check_pair<outer_layout, sl::soa_layout>()
        && check_pair<outer_layout, sl::aosoa_layout<2>>();
}

using block = sl::array<row<sl::soa_layout>, 3, sl::aosoa_layout<2>>;
struct particle { block values; };
struct cell { sl::array_field<particle, 2, sl::aos_layout> particles; };

bool deep_mixture() {
    sl::array<cell, 3, sl::soa_layout> mesh;
    std::array<int*, 108> expected{};
    std::size_t count = 0;
    for (unsigned i = 0; i < 3; ++i) {
        auto particles = mesh[i].get<&cell::particles>();
        for (unsigned j = 0; j < 2; ++j) {
            auto& values = particles[j].get<&particle::values>();
            for (unsigned first : {0u, 2u})
                for (bool y : {false, true})
                    for (unsigned k = 0; k < 3; ++k)
                        for (auto r = first; r < std::min(first + 2, 3u); ++r) {
                            auto sample = values[r].get<&row<sl::soa_layout>::samples>()[k];
                            expected[count++] = y ? &sample.get<&point::y>() : &sample.get<&point::x>();
                        }
        }
    }
    std::size_t n = 0;
    for (int& leaf : mesh.leaves<int>(storage_order))
        if (n == expected.size() || &leaf != expected[n++]) return false;
    return n == 108;
}

using sub = urd::array<int, 2, urd::layout::aos>;
struct sample { urd::array<urd::array<sub, 3>, 2> values; float tag; };

bool nested_urd_arrays() {
    urd::v2::deferred_container<sample, 5> rows;
    auto& column = rows.get<0>();
    std::size_t n = 0;
    for (int& leaf : rows.leaves<int>(storage_order)) {
        if (n == column.size() || &leaf != &column[n++]) return false;
    }
    return n == 60;
}

bool standalone_arrays() {
    urd::array<urd::array<int, 2>, 3, urd::layout::aos> rows{};
    std::size_t n = 0;
    for (int& value : urd::leaves<int>(rows, storage_order)) {
        if (n == 6 || &value != &rows[n / 2][n % 2]) return false;
        ++n;
    }
    int raw[2][2] = {{1, 2}, {3, 4}};
    return n == 6 && std::ranges::equal(urd::leaves<int>(raw, storage_order), std::array{1, 2, 3, 4});
}

template<class owner_type>
bool named_rows(owner_type&& rows) {
    int n = 0;
    for (int& value : rows.template leaves<int>(storage_order)) value = ++n;
    int expected = 0;
    for (const int& value : urd::leaves<int>(rows, storage_order))
        if (value != ++expected) return false;
    return n == 6 && expected == n;
}

bool named_arrays() {
#if __has_include(<structured_layout/experimental/generated_union/named_array.hpp>)
    namespace gen = sl::experimental::generated_union;
    gen::named_array<point, 3, sl::soa_layout> generated;
    sl::array<point, 3, sl::soa_layout> a;
    if (!named_rows(generated) || !named_rows(gen::make_named_view(a))) return false;
    if (generated.load(1).y != 5 || a.load(1).x != 2) return false;
#endif
#if __has_include(<structured_layout/experimental/named_array.hpp>) && defined(__cpp_impl_reflection) && __cpp_impl_reflection >= 202506L
    sl::experimental::named_array<point, 3, sl::soa_layout> reflected;
    sl::array<point, 3, sl::soa_layout> b;
    if (!named_rows(reflected) || !named_rows(sl::experimental::make_named_view(b))) return false;
    if (reflected.load(1).y != 5 || b.load(1).x != 2) return false;
#endif
    return true;
}

int main() {
    sl::array<point, 0, sl::aosoa_layout<3>> empty;
    auto view = empty.leaves<int>(storage_order);
    return view.begin() == view.end() && all_inner<sl::aos_layout>() && all_inner<sl::soa_layout>()
        && all_inner<sl::aosoa_layout<2>>() && deep_mixture() && nested_urd_arrays()
        && standalone_arrays() && named_arrays() ? 0 : 1;
}
