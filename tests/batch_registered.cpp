#include <structured_layout/array.hpp>

struct sample { std::array<int, 3> bins; int flags; };
struct row { structured_layout::array_field<sample, 2, structured_layout::soa_layout> samples; };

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

int main() {
    structured_layout::array<row, 7, structured_layout::soa_layout> rows{};
    for (auto [i, j, k] : urd::unrolled_indices<&row::samples, &sample::bins>(rows))
        ++rows[i].samples[j].bins[k];
    for (std::size_t i = 0; i < rows.size(); ++i)
        for (const auto& sample : rows.load(i).samples)
            if (sample.bins != std::array{1, 1, 1} || sample.flags != 0) return 1;
}
