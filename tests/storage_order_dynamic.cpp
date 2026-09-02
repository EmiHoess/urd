#include <urd/types/struct_container.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

struct point { int x; float tag; int y; };
struct pooled_row { ::span<std::uint32_t> samples; std::uint32_t tag; };

int main() {
    urd::v2::dynamic_container<point> dynamic;
    auto view = dynamic.leaves<int>(urd::storage_order);
    if (view.begin() != view.end()) return 1;
    dynamic.push_back({1, 0, 2});
    dynamic.push_back({3, 0, 4});
    if (!std::ranges::equal(dynamic.leaves<int>(urd::storage_order), std::array{1, 3, 2, 4})) return 1;

    urd::v2::deferred_container<pooled_row, 2> deferred{};
    deferred.get<1>() = {10, 20};
    deferred.get<0>()[1] = {3, 5};
    urd::v2::unified_container<pooled_row, 2> packed(deferred);
    for (auto& leaf : packed.leaves<std::uint32_t>(urd::storage_order)) ++leaf;
    return packed.get<0>()[1] == 0 && packed.get<1>() == std::array<std::uint32_t, 2>{11, 21} &&
        packed.get<2>().data == std::vector<std::uint32_t>{4, 6} && packed.get<2>().counts[1] == 2 ? 0 : 1;
}
