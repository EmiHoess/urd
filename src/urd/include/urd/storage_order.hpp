#pragma once

#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <urd/reflection.hpp>

namespace urd {

struct storage_order_t {};
inline constexpr storage_order_t storage_order{};

namespace detail {

template<class leaf_type, class first_range, class rest_range>
class field_chain : public std::ranges::view_interface<field_chain<leaf_type, first_range, rest_range>> {
    first_range first_;
    rest_range rest_;

    struct iterator {
        using value_type = std::remove_cv_t<leaf_type>;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::input_iterator_tag;

        std::ranges::iterator_t<first_range> first;
        std::ranges::sentinel_t<first_range> boundary;
        std::ranges::iterator_t<rest_range> rest;
        std::ranges::sentinel_t<rest_range> stop;

        constexpr leaf_type& operator*() const { return first != boundary ? *first : *rest; }
        constexpr iterator& operator++() {
            if (first != boundary) ++first;
            else ++rest;
            return *this;
        }
        constexpr void operator++(int) { ++*this; }
        constexpr bool operator==(std::default_sentinel_t) const {
            return first == boundary && rest == stop;
        }
    };

public:
    constexpr field_chain(first_range first, rest_range rest)
        : first_(std::move(first)), rest_(std::move(rest)) {}
    constexpr auto begin() {
        return iterator{first_.begin(), first_.end(), rest_.begin(), rest_.end()};
    }
    constexpr auto end() const { return std::default_sentinel; }
};

template<class value_t> inline constexpr bool leaf_sequence = std::is_array_v<value_t>;
template<class value_t, std::size_t count> inline constexpr bool leaf_sequence<std::array<value_t, count>> = true;
template<class value_t, class allocator> inline constexpr bool leaf_sequence<std::vector<value_t, allocator>> = true;

template<class leaf_type, class node_type>
constexpr auto leaf_view(node_type& node);

template<class leaf_type, std::size_t field_index = 0, class tuple_type>
constexpr auto field_leaves(tuple_type& fields) {
    if constexpr (field_index == std::tuple_size_v<std::remove_cvref_t<tuple_type>>) {
        return std::views::empty<leaf_type>;
    } else {
        using std::get;
        auto first = leaf_view<leaf_type>(get<field_index>(fields));
        auto rest = field_leaves<leaf_type, field_index + 1>(fields);
        if constexpr (std::is_same_v<decltype(first), std::ranges::empty_view<leaf_type>>) return rest;
        else if constexpr (std::is_same_v<decltype(rest), std::ranges::empty_view<leaf_type>>) return first;
        else return field_chain<leaf_type, decltype(first), decltype(rest)>{std::move(first), std::move(rest)};
    }
}

template<class leaf_type, class node_type>
constexpr auto leaf_view(node_type& node) {
    using type = std::remove_cv_t<node_type>;
    if constexpr (std::is_same_v<type, std::remove_cv_t<leaf_type>>) {
        if constexpr (std::is_convertible_v<node_type*, leaf_type*>)
            return std::span<leaf_type, 1>{std::addressof(node), 1};
        else return std::views::empty<leaf_type>;
    } else if constexpr (requires { urd_storage_fields(node); }) {
        auto fields = urd_storage_fields(node);
        return field_leaves<leaf_type>(fields);
    } else if constexpr (requires { urd_storage_member(static_cast<type*>(nullptr)); }) {
        return leaf_view<leaf_type>(node.*urd_storage_member(static_cast<type*>(nullptr)));
    } else if constexpr (leaf_sequence<type>) {
        using ref = std::ranges::range_reference_t<node_type>;
        using element = std::remove_reference_t<ref>;
        if constexpr (!std::is_lvalue_reference_v<ref>) {
            return std::views::empty<leaf_type>;
        } else if constexpr (std::is_same_v<std::remove_cv_t<element>, std::remove_cv_t<leaf_type>> &&
                             std::is_convertible_v<element*, leaf_type*>) {
            return std::span<leaf_type>{std::ranges::data(node), std::ranges::size(node)};
        } else if constexpr (std::is_same_v<decltype(leaf_view<leaf_type>(std::declval<ref>())),
                                            std::ranges::empty_view<leaf_type>>) {
            return std::views::empty<leaf_type>;
        } else {
            return node | std::views::transform([](auto& child) { return leaf_view<leaf_type>(child); })
                        | std::views::join;
        }
    } else if constexpr (requires { std::tuple_size<type>::value; }) {
        return field_leaves<leaf_type>(node);
    } else if constexpr (std::is_class_v<type> && std::is_aggregate_v<type> && !std::is_empty_v<type>) {
        auto fields = urd::tie_members(node);
        return field_leaves<leaf_type>(fields);
    } else {
        return std::views::empty<leaf_type>;
    }
}

}

template<class leaf_type, class owner_type>
constexpr auto leaves(owner_type& owner, storage_order_t) {
    using result = std::conditional_t<std::is_const_v<owner_type>, std::add_const_t<leaf_type>, leaf_type>;
    return detail::leaf_view<result>(owner);
}

}
