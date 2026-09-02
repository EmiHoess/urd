#include <structured_layout/array.hpp>
#if __has_include(<structured_layout/experimental/generated_union/named_array.hpp>)
#include <structured_layout/experimental/generated_union/named_array.hpp>
namespace named = structured_layout::experimental::generated_union;
#elif urd_has_reflection && __has_include(<structured_layout/experimental/named_array.hpp>)
#include <structured_layout/experimental/named_array.hpp>
namespace named = structured_layout::experimental;
#endif

struct sample { std::array<int, 3> bins; int flags; };
struct row { structured_layout::array_field<sample, 2, structured_layout::soa_layout> samples; };

#if !urd_has_reflection
template<class f>
auto urd_batch_members(sample*, f make) {
    struct fields {
        decltype(make.template field<&sample::bins>()) bins;
        decltype(make.template field<&sample::flags>()) flags;
    };
    return fields{make.template field<&sample::bins>(), make.template field<&sample::flags>()};
}
template<class f>
auto urd_batch_members(row*, f make) {
    struct fields { decltype(make.template field<&row::samples>()) samples; };
    return fields{make.template field<&row::samples>()};
}

#endif

void update(auto& rows) {
    for (auto [i, j, k] : urd::unrolled_indices<&row::samples, &sample::bins>(rows))
        ++rows[i].samples[j].bins[k];
}

int main() {
    structured_layout::array<row, 7, structured_layout::soa_layout> rows{};
    update(rows);
    int expected = 1;
#if __has_include(<structured_layout/experimental/generated_union/named_array.hpp>) || (urd_has_reflection && __has_include(<structured_layout/experimental/named_array.hpp>))
    named::named_array<row, 7, structured_layout::soa_layout> owned{};
    update(owned);
    if (owned.load(6).samples[1].bins[2] != 1) return 1;
    auto borrowed = named::make_named_view(rows);
    update(borrowed);
    ++expected;
#endif
    for (std::size_t i = 0; i < rows.size(); ++i)
        for (const auto& sample : rows.load(i).samples)
            if (sample.bins != std::array{expected, expected, expected} || sample.flags != 0) return 1;
}
