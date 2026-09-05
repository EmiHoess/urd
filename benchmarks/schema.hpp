#pragma once

#include <cstdint>
#include <structured_layout/array.hpp>

namespace bench {

namespace sl = structured_layout;
using word = std::uint32_t;
template<class c> struct channel {
    sl::array_field<word, 3, c> bins;
    sl::array_field<word, 2, c> quality;
};
template<class s, class c> struct sensor {
    sl::array_field<word, 3, s> readings;
    sl::array_field<word, 2, s> flags;
    sl::array_field<channel<c>, 2, c> channels;
};
template<class s, class c> struct station {
    sl::array_field<word, 4, s> timestamps;
    sl::array_field<sensor<s, c>, 5, s> sensors;
};

#define bench_field(name) decltype(m.template field<&record::name>()) name
#define bench_value(name) m.template field<&record::name>()
template<class c, class f> auto fields(channel<c>*, f m) {
    using record = channel<c>;
    struct names { bench_field(bins); bench_field(quality); };
    return names{bench_value(bins), bench_value(quality)};
}
template<class s, class c, class f> auto fields(sensor<s, c>*, f m) {
    using record = sensor<s, c>;
    struct names { bench_field(readings); bench_field(flags); bench_field(channels); };
    return names{bench_value(readings), bench_value(flags), bench_value(channels)};
}
template<class s, class c, class f> auto fields(station<s, c>*, f m) {
    using record = station<s, c>;
    struct names { bench_field(timestamps); bench_field(sensors); };
    return names{bench_value(timestamps), bench_value(sensors)};
}
#undef bench_field
#undef bench_value

#if !urd_has_reflection
template<class record, class f> auto urd_batch_members(record* tag, f make) { return fields(tag, make); }
#endif

template<class ref> struct scalar_fields;
template<class array, class ref> struct scalar_array {
    ref field;
    decltype(auto) operator[](std::size_t i) const {
        auto value = field[i];
        using type = typename array::value_type;
        if constexpr (requires { value.value(); }) return value.value();
        else return fields(static_cast<type*>(nullptr), scalar_fields<decltype(value)>{value});
    }
};
template<class ref> struct scalar_fields {
    ref value;
    template<auto m> decltype(auto) field() const {
        using result = decltype(value.template get<m>());
        if constexpr (std::is_lvalue_reference_v<result>) return value.template get<m>();
        else return scalar_array<urd::member_value_t<m>, result>{value.template get<m>()};
    }
};
template<class owner> struct named_rows {
    owner& rows;
    auto operator[](std::size_t i) const {
        return fields(static_cast<typename owner::value_type*>(nullptr), scalar_fields{rows[i]});
    }
};
}
