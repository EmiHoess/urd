#include <algorithm>
#include <array>
#include <functional>
#include <ranges>
#include <structured_layout/array.hpp>

namespace sl = structured_layout;
struct payload { int bins[2][7]; int flag; };
struct channel { payload data; std::array<int, 2> quality; };
template<class inner> struct station { sl::array_field<channel, 3, inner> channels; int id; };

#if !urd_has_reflection
template<class f> auto urd_batch_members(payload*, f m) {
    struct proxy { decltype(m.template field<&payload::bins>()) bins; };
    return proxy{m.template field<&payload::bins>()};
}
template<class f> auto urd_batch_members(channel*, f m) {
    struct proxy {
        decltype(m.template field<&channel::data>()) data;
        decltype(m.template field<&channel::quality>()) quality;
    };
    return proxy{m.template field<&channel::data>(), m.template field<&channel::quality>()};
}
template<class inner, class f> auto urd_batch_members(station<inner>*, f m) {
    constexpr auto member = &station<inner>::channels;
    struct proxy { decltype(m.template field<member>()) channels; };
    return proxy{m.template field<member>()};
}
#endif

template<class t> concept writable_batch = requires(t v) { ++v; };
template<class owner, class axis> concept temporary_index = requires(axis i) { owner{}[i]; };

template<class outer, class inner, std::size_t n>
bool check() {
    using row = station<inner>;
    sl::array<row, n, outer> rows{};
    auto range = urd::unrolled_indices_with_width<17, &row::channels, &channel::data, &payload::bins>(rows);
    static_assert(std::ranges::input_range<decltype(range)>);
    static_assert(!temporary_index<decltype(rows), std::tuple_element_t<0, std::ranges::range_value_t<decltype(range)>>>);
    std::array<int*, n * 42> addresses{};
    std::size_t ordinal = 0;
    for (std::size_t r = 0; r < n; ++r)
        for (std::size_t s = 0; s < 3; ++s) {
            auto cell = rows[r].template get<&row::channels>()[s];
            for (auto& pair : cell.template get<&channel::data, &payload::bins>())
                for (auto& value : pair) addresses[ordinal++] = &value;
        }
    std::sort(addresses.begin(), addresses.end(), std::less<>{});
    ordinal = 0;
    for (auto [i, j, k, l] : range) {
        auto leaf = rows[i].channels[j].data.bins[k][l];
        for (std::size_t lane = 0; lane < leaf.size(); ++lane) {
            auto cell = rows[i[lane]].template get<&row::channels>()[j[lane]];
            auto& value = cell.template get<&channel::data, &payload::bins>()[k[lane]][l[lane]];
            if (&value != addresses[ordinal++] || &leaf[lane] != &value) return false;
        }
        ++leaf;
    }
    if (ordinal != addresses.size()) return false;
    for (auto [i, j, k, l] : urd::unrolled_indices<&row::channels, &channel::data, &payload::bins>(rows))
        ++rows[i].channels[j].data.bins[k][l];
    for (auto [i, j, k] : urd::unrolled_indices<&row::channels, &channel::quality>(rows))
        ++rows[i].channels[j].quality[k];
    auto const& read = rows;
    for (auto [i, j, k, l] : range) {
        auto leaf = read[i].channels[j].data.bins[k][l];
        static_assert(!writable_batch<decltype(leaf)>);
        static_assert(std::is_same_v<decltype(leaf[0]), int const&>);
        for (std::size_t lane = 0; lane < leaf.size(); ++lane)
            if (leaf[lane] != 2) return false;
    }
    for (std::size_t r = 0; r < n; ++r) {
        auto value = rows.load(r);
        if (value.id) return false;
        for (auto const& cell : value.channels)
            if (cell.data.flag || cell.quality != std::array{1, 1}) return false;
    }
    return true;
}

bool mixed_axes() {
    using row = station<sl::soa_layout>;
    sl::array<row, 8, sl::soa_layout> dest{};
    sl::array<row, 5, sl::soa_layout> source{};
    auto it = urd::unrolled_indices_with_width<4, &row::channels, &channel::quality>(source).begin();
    auto [i, j, k] = *it;
    auto [next_i, next_j, next_k] = *++it;
    auto leaf = dest[i].channels[next_j].quality[next_k];
    ++leaf;
    for (std::size_t r = 0; r < dest.size(); ++r)
        for (std::size_t s = 0; s < 3; ++s)
            for (std::size_t f = 0; f < 2; ++f) {
                int expected = 0;
                for (std::size_t lane = 0; lane < 4; ++lane)
                    expected += r == i[lane] && s == next_j[lane] && f == next_k[lane];
                if (dest.load(r).channels[s].quality[f] != expected) return false;
            }
    return true;
}

int main() {
    using tile = sl::aosoa_layout<4>;
    return check<sl::aos_layout, tile, 0>() && check<sl::aos_layout, tile, 7>()
        && check<sl::soa_layout, sl::soa_layout, 9>() && check<sl::soa_layout, tile, 7>()
        && check<tile, tile, 11>() && check<sl::aosoa_layout<3>, tile, 8>() && mixed_axes() ? 0 : 1;
}
