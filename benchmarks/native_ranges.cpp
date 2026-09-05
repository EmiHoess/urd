#include "schema.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string_view>

namespace bench {
enum class target { timestamps, readings, flags, bins, quality };
using enum target;
constexpr const char* paths[] = {"timestamps", "readings", "flags", "bins", "quality"};
#ifndef urd_benchmark_rows
#define urd_benchmark_rows 65537
#endif
constexpr std::size_t row_count = urd_benchmark_rows;
static_assert(row_count > 0);

template<target t, class rows, class i, class j, class k = int, class l = int>
decltype(auto) leaf(rows& r, i a, j b, k c = 0, l d = 0) {
    if constexpr (t == timestamps) return r[a].timestamps[b];
    else if constexpr (t == readings) return r[a].sensors[b].readings[c];
    else if constexpr (t == flags) return r[a].sensors[b].flags[c];
    else if constexpr (t == bins) return r[a].sensors[b].channels[c].bins[d];
    else return r[a].sensors[b].channels[c].quality[d];
}
template<target t, class op> void columns(op visit) {
    for (unsigned j = 0; j < (t == timestamps ? 4u : 5u); ++j)
        for (unsigned k = 0; k < (t == timestamps ? 1u : t == readings ? 3u : 2u); ++k)
            for (unsigned l = 0; l < (t == bins ? 3u : t == quality ? 2u : 1u); ++l)
                visit(j, k, l);
}
template<target t, class rows> void batch(rows& r) {
    using record = typename rows::value_type;
    using sensor = typename decltype(record::sensors)::value_type;
    using channel = typename decltype(sensor::channels)::value_type;
    if constexpr (t == timestamps) {
        for (auto [i,j] : urd::unrolled_indices<&record::timestamps>(r)) ++r[i].timestamps[j];
    } else if constexpr (t == readings || t == flags) {
        constexpr auto field = [] { if constexpr (t == readings) return &sensor::readings; else return &sensor::flags; }();
        for (auto [i,j,k] : urd::unrolled_indices<&record::sensors, field>(r)) ++leaf<t>(r, i,j,k);
    } else {
        constexpr auto field = [] { if constexpr (t == bins) return &channel::bins; else return &channel::quality; }();
        for (auto [i,j,k,l] : urd::unrolled_indices<&record::sensors, &sensor::channels, field>(r))
            ++leaf<t>(r, i,j,k,l);
    }
}
template<target t, std::size_t block, class rows> void handwritten(rows& r) {
    for (std::size_t base = 0; base < row_count; base += block) {
        auto end = (std::min)(base + block, row_count);
        columns<t>([&](auto j, auto k, auto l) {
            for (std::size_t i = base; i < end; ++i) ++leaf<t>(r, i,j,k,l);
        });
    }
}
template<target t, class rows> bool verify(rows& r, unsigned expected, std::uint64_t& sum) {
    bool ok = true;
    columns<t>([&](auto j, auto k, auto l) {
        for (std::size_t i = 0; i < row_count; ++i) {
            auto value = leaf<t>(r, i,j,k,l);
            ok &= value == expected;
            sum += value;
        }
    });
    return ok;
}
template<target t, class rows, class op>
bool measure(rows& values, op run, const char* layout, const char* kernel) {
    unsigned width = 0;
    columns<t>([&](auto...) { ++width; });
    std::uint64_t updates = row_count * width;
    std::array<double, 7> samples{};
    run();
    for (auto& ns : samples) {
        auto start = std::chrono::steady_clock::now();
        std::atomic_signal_fence(std::memory_order_seq_cst);
        run();
        std::atomic_signal_fence(std::memory_order_seq_cst);
        ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / updates;
    }
    std::uint64_t sum = 0;
    if (!(verify<timestamps>(values, 8 * (t == timestamps), sum) && verify<readings>(values, 8 * (t == readings), sum)
        && verify<flags>(values, 8 * (t == flags), sum) && verify<bins>(values, 8 * (t == bins), sum)
        && verify<quality>(values, 8 * (t == quality), sum)) || sum != 8 * updates) return false;
    for (std::size_t p = 0; p < samples.size(); ++p)
        std::printf("%s,%s,%s,%zu,%zu,%llu,%llu,%.8f\n", layout, paths[int(t)], kernel, row_count, p + 1,
            static_cast<unsigned long long>(updates), static_cast<unsigned long long>(sum), samples[p]);
    return true;
}
template<target t, class rows>
auto column_pointers(rows& values) {
    constexpr std::size_t width = t == timestamps ? 4 : t == readings ? 15 :
        t == flags ? 10 : t == bins ? 30 : 20;
    std::array<word*, width> pointers{};
    std::size_t n = 0;
    columns<t>([&](auto j, auto k, auto l) {
        pointers[n++] = &leaf<t>(values, 0, j, k, l);
    });
    return pointers;
}

template<target t, class outer, class s, class c> bool compare(const char* layout, bool reverse) {
    using owner = sl::array<station<s,c>, row_count, outer>;
    constexpr bool native = std::is_same_v<outer, sl::aos_layout>;
    constexpr bool split = std::is_same_v<outer, sl::soa_layout> &&
        std::is_same_v<s, sl::soa_layout> && std::is_same_v<c, sl::soa_layout>;
    constexpr int kernels = native || split ? 3 : 2;
    for (int n = 0; n < kernels; ++n) {
        auto run = reverse ? kernels - 1 - n : n;
        if constexpr (native) {
            if (run == 2) {
                auto records = std::make_unique<station<s,c>[]>(row_count);
                if (!measure<t>(records, [&] { handwritten<t, 1>(records); }, layout, "native")) return false;
                continue;
            }
        }
        auto values = std::make_unique<owner>();
        named_rows named{*values};
        if constexpr (split) {
            if (run == 2) {
                auto pointers = column_pointers<t>(named);
                auto update = [&] {
                    for (auto* first : pointers)
                        for (std::size_t i = 0; i < row_count; ++i) ++first[i];
                };
                if (!measure<t>(named, update, layout, "columns")) return false;
                continue;
            }
        }
        constexpr auto block = [] {
            if constexpr (requires { outer::extent; }) return outer::extent;
            else if constexpr (std::is_same_v<outer, sl::soa_layout> && std::is_same_v<s, sl::soa_layout>) return row_count;
            else return std::size_t{1};
        }();
        if (run == 1) {
            if (!measure<t>(named, [&] { batch<t>(*values); }, layout, "batch")) return false;
        } else if (!measure<t>(named, [&] { handwritten<t, block>(named); }, layout, "hand")) return false;
    }
    return true;
}
template<class o, class s, class c> bool suite(const char* name, bool reverse) {
    return compare<timestamps,o,s,c>(name, reverse) && compare<readings,o,s,c>(name, reverse)
        && compare<flags,o,s,c>(name, reverse) && compare<bins,o,s,c>(name, reverse) && compare<quality,o,s,c>(name, reverse);
}
}
int main(int argc, char** argv) {
    using namespace bench;
    using a = sl::aos_layout;
    using s = sl::soa_layout;
    using t = sl::aosoa_layout<4>;
    if (argc == 2 && std::string_view(argv[1]) == "--identity") {
#if defined(__EDG_VERSION__)
        std::printf("EDG %d", __EDG_VERSION__);
#elif defined(__clang__)
        std::printf("Clang %s", __clang_version__);
#elif defined(_MSC_FULL_VER)
        std::printf("MSVC %d", _MSC_FULL_VER);
#else
        std::printf("GCC %s", __VERSION__);
#endif
        std::printf(" C++%ld reflection=%d\n", static_cast<long>(__cplusplus), urd_has_reflection);
        return 0;
    }
    auto reverse = argc == 2 && std::string_view(argv[1]) == "reverse";
    std::puts("layout,path,kernel,rows,pass,updates,checksum,ns_per_update");
    return suite<a,a,a>("aos/aos/aos", reverse) && suite<s,a,a>("soa/aos/aos", reverse)
        && suite<s,s,s>("soa/soa/soa", reverse) && suite<t,t,t>("tile4/tile4/tile4", reverse)
        && suite<a,t,s>("aos/tile4/soa", reverse) ? 0 : 1;
}
