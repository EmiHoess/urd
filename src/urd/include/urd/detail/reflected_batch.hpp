#pragma once

#include <urd/detail/reflection_feature.hpp>

#if urd_has_reflection

#include <meta>
#include <utility>
#include <vector>

namespace urd::detail {

template<class record>
consteval auto batch_data_members() {
    return std::define_static_array(std::meta::nonstatic_data_members_of(
        ^^record, std::meta::access_context::current()));
}

template<class record, class... field>
struct reflected_batch_fields {
    struct type;
    consteval {
        auto members = std::meta::nonstatic_data_members_of(^^record, std::meta::access_context::current());
        std::vector<std::meta::info> fields;
        std::size_t i = 0;
        (fields.push_back(std::meta::data_member_spec(^^field, {.name = std::meta::identifier_of(members[i++])})), ...);
        std::meta::define_aggregate(^^type, fields);
    }
};

template<class record, class factory>
struct reflected_batch_record {
    static constexpr auto members = batch_data_members<record>();
    static constexpr auto make(factory const& source) {
        return [&]<std::size_t... i>(std::index_sequence<i...>) {
            using type = typename reflected_batch_fields<record, decltype(source.template field<&[:members[i]:]>())...>::type;
            return type{source.template field<&[:members[i]:]>()...};
        }(std::make_index_sequence<members.size()>{});
    }
};

}

#endif
