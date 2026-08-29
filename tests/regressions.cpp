#include <structured_layout/array.hpp>

#include <cstddef>
#include <type_traits>

namespace sl = structured_layout;

struct numbered_row {
    static inline int next_id = 0;
    int id = ++next_id;
    int twice = id * 2;
};

template<typename layout, std::size_t extent>
bool check_numbered_rows() {
    numbered_row::next_id = 0;
    sl::array<numbered_row, extent, layout> rows;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        auto row = rows.load(i);
        if (row.id != static_cast<int>(i + 1) || row.twice != 2 * row.id)
            return false;
    }
    return numbered_row::next_id == static_cast<int>(extent);
}

struct point {
    using layout = sl::soa_layout;
    int x = 5;
    int y = x + 2;
};

template<typename inner_layout>
struct segment {
    sl::array_field<point, 2, inner_layout> ends{{point{1, 2}, point{3, 4}}};
    point middle{7, 8};
};

template<typename inner_layout>
constexpr bool check_nested_arrays() {
    using row = segment<inner_layout>;
    sl::array<row, 5, sl::aosoa_layout<3>> rows;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        auto ends = rows[i].template get<&row::ends>();
        static_assert(std::is_standard_layout_v<decltype(ends[0])>);
        static_assert(std::is_trivially_copyable_v<decltype(ends[0])>);
        if (ends.size() != 2 || ends[0].template get<&point::x>() != 1 ||
            ends[1].load().y != 4 || rows.load(i).middle.y != 8)
            return false;
        ends[0].store({static_cast<int>(i), 9});
    }
    auto const& read = rows;
    for (std::size_t i = 0; i < read.size(); ++i) {
        auto ends = read[i].template get<&row::ends>();
        if (ends[0].template get<&point::x>() != static_cast<int>(i))
            return false;
    }
    return true;
}

static_assert(check_nested_arrays<sl::aos_layout>());
static_assert(check_nested_arrays<sl::soa_layout>());
static_assert(check_nested_arrays<sl::aosoa_layout<2>>());

template<typename inner_layout>
struct numbered_batch {
    sl::array_field<numbered_row, 3, inner_layout> entries;
};

template<typename inner_layout>
bool check_numbered_batches() {
    numbered_row::next_id = 0;
    sl::array<numbered_batch<inner_layout>, 5, sl::soa_layout> batches;
    for (std::size_t outer = 0; outer < batches.size(); ++outer) {
        auto batch = batches.load(outer);
        for (std::size_t inner = 0; inner < 3; ++inner) {
            int expected = static_cast<int>(outer * 3 + inner + 1);
            if (batch.entries[inner].id != expected || batch.entries[inner].twice != expected * 2)
                return false;
        }
    }
    return numbered_row::next_id == 15;
}

struct token {
    int value;
    constexpr explicit token(int v) : value(v) {}
    constexpr token(token&&) = default;
    token& operator=(token&&) = delete;
};

struct token_row {
    int key = 7;
    token payload{key * 2};
};

constexpr bool check_move_only() {
    sl::array<token_row, 3, sl::aosoa_layout<2>> rows;
    return rows[0].get<&token_row::payload>().value == 14 &&
           rows[2].get<&token_row::payload>().value == 14;
}
static_assert(check_move_only());
static_assert(sizeof(sl::array<int, 4, sl::aosoa_layout<2>>) == 4 * sizeof(int));
static_assert(sizeof(sl::array<int, 3, sl::aosoa_layout<4>>) == 3 * sizeof(int));

int main() {
    return check_numbered_rows<sl::aos_layout, 5>() &&
           check_numbered_rows<sl::soa_layout, 5>() &&
           check_numbered_rows<sl::aosoa_layout<4>, 5>() &&
           check_numbered_rows<sl::aosoa_layout<4>, 4>() &&
           check_numbered_rows<sl::aosoa_layout<4>, 0>() &&
           check_numbered_batches<sl::aos_layout>() &&
           check_numbered_batches<sl::soa_layout>() &&
           check_numbered_batches<sl::aosoa_layout<2>>() ? 0 : 1;
}
