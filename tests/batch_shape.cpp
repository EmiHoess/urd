#include <urd/batch_shape.hpp>

struct channel { unsigned bins[3]; std::array<int, 2> flags; };
struct sensor { channel channels[2]; int tags[4]; };
struct station { std::array<sensor, 5> sensors; unsigned status[7]; };

using bins = urd::selected_batch_path<station, &station::sensors, &sensor::channels, &channel::bins>;
using flags = urd::selected_batch_path<station, &station::sensors, &sensor::channels, &channel::flags>;
using tags = urd::selected_batch_path<station, &station::sensors, &sensor::tags>;
static_assert(bins::width == 30 && bins::axes == 3);
static_assert(flags::width == 20 && tags::width == 20);
static_assert(urd::selected_batch_path<station, &station::status>::width == 7);
static_assert(urd::selected_batch_path<int[3][4]>::width == 12);
static_assert(urd::selected_batch_path<std::array<int, 0>>::width == 0);
template<std::size_t width> constexpr bool expands_in_order() {
    std::size_t next = 0;
    bool ordered = true;
    urd::detail::expand_batch<width>([&](auto index) { ordered &= index == next++; });
    return ordered && next == width;
}
static_assert(expands_in_order<0>() && expands_in_order<30>() && expands_in_order<42>());
int main() {}
