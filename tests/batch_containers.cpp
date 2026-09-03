#include <urd/types/array.hpp>
#include <urd/types/struct_container.hpp>

struct sample { unsigned tag; urd::array<unsigned, 3> bins; };
struct point { unsigned x, y; };

template<class f> auto urd_batch_members(sample*, f fields) {
    struct proxy { decltype(fields.template field<&sample::bins>()) bins; };
    return proxy{fields.template field<&sample::bins>()};
}
template<class f> auto urd_batch_members(point*, f fields) {
    struct proxy { decltype(fields.template field<&point::x>()) x; };
    return proxy{fields.template field<&point::x>()};
}

int main() {
    urd::array<urd::array<int, 3>, 2> nested{};
    for (auto [i, j] : urd::unrolled_indices(nested)) ++nested[i][j];
    for (auto& row : nested) for (auto v : row) if (v != 1) return 1;
    urd::v2::deferred_container<sample, 5> fixed{};
    for (auto [i, j] : urd::unrolled_indices<&sample::bins>(fixed)) ++fixed[i].bins[j];
    for (auto v : fixed.get<1>()) if (v != 1) return 2;
    urd::v2::dynamic_container<point> dynamic{};
    dynamic.push_back({3, 5});
    dynamic.push_back({8, 7});
    for (auto [i] : urd::unrolled_indices<&point::x>(dynamic)) ++dynamic[i].x;
    return dynamic.get<0>()[1] == 9 && dynamic.get<1>()[1] == 7 ? 0 : 3;
}
