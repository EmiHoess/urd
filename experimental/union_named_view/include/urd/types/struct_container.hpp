#pragma once
#include <vector>
#include <cstddef>
#include <tuple>
#include <utility>
#include <type_traits>
#include <urd/storage_order.hpp>
#include <urd/types/struct_container/batch.hpp>
#include <urd/types/struct_container/to_tuple.hpp>
#include <urd/types/struct_container/ref_policy.hpp>
#include <urd/meta/reflect/member_count.hpp>
#include <urd/meta/reflect/detail/struct_tie.hpp>
#include <urd/types/struct_container/soa_layout.hpp>
#include <urd/types/struct_container/deferred_layout.hpp>
#include <urd/types/struct_container/unified_layout.hpp>
#include <urd/types/struct_container/stack_storage.hpp>
#include <urd/types/struct_container/heap_storage.hpp>
#include <urd/types/struct_container/compact.hpp>

namespace urd::v2 {

namespace detail {

template<typename ElemType, typename FieldRef>
void push_field(std::vector<ElemType>& vec, FieldRef const& v) {
    vec.push_back(static_cast<ElemType>(v));
}

template<typename ElemType, typename SpanElem>
void push_field(std::vector<std::vector<ElemType>>& vec, ::span<SpanElem> const& s) {
    vec.push_back(std::vector<ElemType>(s.mem, s.mem + s.size));
}

template<size_t field_count, size_t index = 0, typename storage_type, typename operation>
auto append_columns(storage_type& storage, operation& append) {
    auto& column = urd::v2::get<index>(storage);
    auto result = append.template operator()<index>(column);
    if (!result)
        return result;

    if constexpr (index + 1 < field_count) {
        struct append_guard {
            decltype(column) appended_column;
            bool committed = false;

            ~append_guard() {
                if (!committed)
                    appended_column.pop_back();
            }
        } guard{column};

        auto remaining = append_columns<field_count, index + 1>(storage, append);
        guard.committed = static_cast<bool>(remaining);
        return remaining;
    }
    return result;
}

template<typename StorageTuple, size_t... Is>
void pop_all(StorageTuple& s, std::index_sequence<Is...>) {
    (urd::v2::get<Is>(s).pop_back(), ...);
}

template<typename StorageTuple, size_t... Is>
void reserve_all(StorageTuple& s, size_t n, std::index_sequence<Is...>) {
    (urd::v2::get<Is>(s).reserve(n), ...);
}

template<typename StorageTuple, size_t... Is>
void clear_all(StorageTuple& s, std::index_sequence<Is...>) {
    (urd::v2::get<Is>(s).clear(), ...);
}

template<typename T, size_t N, typename LayoutPolicy, typename StoragePolicy>
struct storage_type_for {
    using _deferred = std::remove_cvref_t<
        decltype(urd::v2::to_tuple<N, deferred_layout, stack_storage>(std::declval<T&>()))>;
    using _direct   = std::remove_cvref_t<
        decltype(urd::v2::to_tuple<N, LayoutPolicy, StoragePolicy>(std::declval<T&>()))>;
    using _unified  = std::remove_cvref_t<
        decltype(urd::v2::compact(std::declval<_deferred const&>()))>;

    using type = std::conditional_t<std::is_same_v<LayoutPolicy, unified_layout>,
                                    _unified, _direct>;
};

template<typename T, size_t N, typename LayoutPolicy, typename StoragePolicy>
using storage_type_for_t =
    typename storage_type_for<T, N, LayoutPolicy, StoragePolicy>::type;

} // namespace detail

// ---------------------------------------------------------------------------

template<typename T, size_t N,
         typename LayoutPolicy  = deferred_layout,
         typename StoragePolicy = stack_storage>
struct struct_container {
    using value_type = T;
    using storage_type = detail::storage_type_for_t<T, N, LayoutPolicy, StoragePolicy>;

    static constexpr size_t field_count = urd::reflect::member_count_v<T>;
    static_assert(field_count > 0, "T must have at least one field");

    storage_type storage;

    template<class geometry, std::size_t width>
    auto operator[](urd::batch_axis<geometry, 0, width> axis) &
        requires (!std::is_same_v<LayoutPolicy, unified_layout>)
    { return urd::batch_element(*this, axis); }

    template<class geometry, std::size_t width>
    auto operator[](urd::batch_axis<geometry, 0, width> axis) const&
        requires (!std::is_same_v<LayoutPolicy, unified_layout>)
    { return urd::batch_element(*this, axis); }
    template<class geometry, std::size_t width>
    auto operator[](urd::batch_axis<geometry, 0, width>) const&& = delete;

    friend auto urd_batch_row(struct_container& self, std::size_t row) {
        return detail::record_column<storage_type>{self.storage, row};
    }
    friend auto urd_batch_row(struct_container const& self, std::size_t row) {
        return detail::record_column<storage_type const>{self.storage, row};
    }

    template<class leaf_type>
    auto leaves(urd::storage_order_t order) & { return urd::leaves<leaf_type>(*this, order); }
    template<class leaf_type>
    auto leaves(urd::storage_order_t order) const& { return urd::leaves<leaf_type>(*this, order); }
    template<class leaf_type> auto leaves(urd::storage_order_t) const&& = delete;

    friend constexpr auto urd_storage_member(struct_container*)
        requires (!std::is_same_v<LayoutPolicy, unified_layout>)
    { return &struct_container::storage; }

private:
    template<size_t field_index, class self_type>
    static auto compacted_field(self_type& self) {
        auto& column = urd::v2::get<field_index>(self.storage);
        if constexpr (field_index >= field_count) return std::tie(column.data);
        else {
            using deferred = typename detail::storage_type_for<T, N, LayoutPolicy, StoragePolicy>::_deferred;
            using field = std::tuple_element_t<field_index, deferred>;
            using packed = decltype(detail::compact_one(std::declval<field const&>()));
            if constexpr (packed::second_type::size_v == 0) return std::tie(column);
            else return std::tuple<>{};
        }
    }

    template<class self_type, size_t... field_index>
    static auto compacted_fields(self_type& self, std::index_sequence<field_index...>) {
        return std::tuple_cat(compacted_field<field_index>(self)...);
    }
    friend auto urd_storage_fields(struct_container& self)
        requires std::is_same_v<LayoutPolicy, unified_layout>
    { return compacted_fields(self, std::make_index_sequence<storage_type::size_v>{}); }
    friend auto urd_storage_fields(struct_container const& self)
        requires std::is_same_v<LayoutPolicy, unified_layout>
    { return compacted_fields(self, std::make_index_sequence<storage_type::size_v>{}); }

public:

    // size() / empty() — constexpr for stack_storage, runtime for heap_storage
    constexpr auto size() const noexcept {
        if constexpr (std::is_same_v<StoragePolicy, heap_storage>)
            return urd::v2::get<0>(storage).size();
        else
            return N;
    }

    auto capacity() const noexcept
        requires std::is_same_v<StoragePolicy, heap_storage>
    {
        return urd::v2::get<0>(storage).capacity();
    }

    constexpr bool empty() const noexcept {
        if constexpr (std::is_same_v<StoragePolicy, heap_storage>)
            return urd::v2::get<0>(storage).empty();
        else
            return N == 0;
    }

    // operator[] — disabled for unified_layout (pool indexing has no single-element semantics)
    auto operator[](size_t i)
        requires (!std::is_same_v<LayoutPolicy, unified_layout>)
    {
        return ref_policy::element(storage, i, std::make_index_sequence<field_count>{});
    }

    auto operator[](size_t i) const
        requires (!std::is_same_v<LayoutPolicy, unified_layout>)
    {
        return ref_policy::element(storage, i, std::make_index_sequence<field_count>{});
    }

    // push_back / pop_back / reserve / clear — heap_storage only
    void push_back(T const& t)
        requires std::is_same_v<StoragePolicy, heap_storage>
    {
        auto refs = urd::reflect::detail::struct_tie<field_count>(t);
        auto append = [&refs]<size_t index>(auto& column) {
            detail::push_field(column, std::get<index>(refs));
            return true;
        };
        detail::append_columns<field_count>(storage, append);
    }

    void pop_back()
        requires std::is_same_v<StoragePolicy, heap_storage>
    {
        detail::pop_all(storage, std::make_index_sequence<field_count>{});
    }

    void reserve(size_t n)
        requires std::is_same_v<StoragePolicy, heap_storage>
    {
        detail::reserve_all(storage, n, std::make_index_sequence<field_count>{});
    }

    void clear()
        requires std::is_same_v<StoragePolicy, heap_storage>
    {
        detail::clear_all(storage, std::make_index_sequence<field_count>{});
    }

    // Constructor from deferred — only valid for unified_layout
    struct_container(
        struct_container<T, N, deferred_layout, stack_storage> const& d)
        requires std::is_same_v<LayoutPolicy, unified_layout>
        : storage(urd::v2::compact(d.storage)) {}

    struct_container() = default;

    template<size_t I>
    auto& get() noexcept { return urd::v2::get<I>(storage); }

    template<size_t I>
    auto const& get() const noexcept { return urd::v2::get<I>(storage); }
};

// --- aliases -----------------------------------------------------------------

template<typename T, size_t N>
using deferred_container = struct_container<T, N, deferred_layout, stack_storage>;

template<typename T, size_t N>
using unified_container = struct_container<T, N, unified_layout, stack_storage>;

template<typename T>
using dynamic_container = struct_container<T, 0, soa_layout, heap_storage>;

// --- make_struct_container ---------------------------------------------------

template<size_t N, typename T>
auto make_struct_container(T const&) {
    return struct_container<std::remove_cvref_t<T>, N>{};
}

template<size_t N = 1, typename T, size_t M>
auto make_struct_container(std::array<T, M> const&) {
    return struct_container<T, N * M>{};
}

} // namespace urd::v2
