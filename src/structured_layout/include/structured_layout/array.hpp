#pragma once

#include <cstddef>

#include <structured_layout/detail/storage.hpp>
#include <structured_layout/detail/batch_geometry.hpp>
#include <structured_layout/detail/batch_update.hpp>
#include <structured_layout/layout.hpp>
#include <structured_layout/view.hpp>
#include <urd/storage_order.hpp>
#include <urd/batch_proxy.hpp>

namespace structured_layout {

using urd::storage_order;

template<
    typename type,
    std::size_t extent_value,
    typename layout_type = layout_of_t<type>>
class array {
public:
    using value_type = type;
    using layout = layout_type;

    static constexpr std::size_t extent = extent_value;

    static_assert(is_layout_v<layout>);
    static_assert(schema_kind_v<type> != schema_kind::layout_array);

    constexpr std::size_t size() const noexcept {
        return extent;
    }

    template<class leaf_type>
    constexpr auto leaves(urd::storage_order_t order) & { return urd::leaves<leaf_type>(*this, order); }
    template<class leaf_type>
    constexpr auto leaves(urd::storage_order_t order) const& { return urd::leaves<leaf_type>(*this, order); }
    template<class leaf_type> auto leaves(urd::storage_order_t) const&& = delete;

    template<class geometry, std::size_t width>
    constexpr auto operator[](urd::batch_axis<geometry, 0, width> axis) & {
        return urd::batch_element(*this, axis);
    }
    template<class geometry, std::size_t width>
    constexpr auto operator[](urd::batch_axis<geometry, 0, width> axis) const& {
        return urd::batch_element(*this, axis);
    }
    template<class geometry, std::size_t width>
    auto operator[](urd::batch_axis<geometry, 0, width>) const&& = delete;

    constexpr auto operator[](std::size_t index) noexcept {
        return basic_element_reference<storage_type>{storage_, index};
    }

    constexpr auto operator[](std::size_t index) const noexcept {
        return basic_element_reference<storage_type const>{storage_, index};
    }

    constexpr type load(std::size_t index) const {
        return storage_.load(index);
    }

    constexpr void store(std::size_t index, type const& value) {
        storage_.store(index, value);
    }

    template<auto member>
    constexpr auto field() noexcept {
        return basic_field_view<storage_type, member>{storage_, extent};
    }

    template<auto member>
    constexpr auto field() const noexcept {
        return basic_field_view<storage_type const, member>{storage_, extent};
    }

private:
    using storage_type = detail::storage_node<type, extent, layout>;

    storage_type storage_{};
    template<class path, class axis>
    friend constexpr bool urd_batch_increment(array& owner, path, axis first) {
        if constexpr (std::is_same_v<typename axis::geometry, detail::batch_geometry<type, layout, path>>)
            return detail::increment_batch_node<type, layout, path>(owner.storage_, first);
        else return false;
    }
    template<class path>
    friend constexpr auto urd_batch_geometry(array const&, path) {
        return detail::batch_geometry<type, layout, path>{};
    }
    friend constexpr auto urd_storage_member(array*) { return &array::storage_; }
};

}
