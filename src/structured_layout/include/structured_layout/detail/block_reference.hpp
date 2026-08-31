#pragma once

#include <cstddef>
#include <type_traits>

namespace structured_layout::detail {

template<typename full_reference, typename tail_reference>
class block_reference;

template<typename reference, auto... members>
concept has_member_path = requires (reference r) { r.template get<members...>(); };

template<typename full_access, typename tail_access>
constexpr decltype(auto) select_block(bool tail, full_access full, tail_access last) {
    if constexpr (std::is_same_v<decltype(full()), decltype(last())>) {
        return tail ? last() : full();
    } else {
        using reference = block_reference<decltype(full()), decltype(last())>;
        return tail ? reference{last()} : reference{full()};
    }
}

template<typename full_reference, typename tail_reference>
class block_reference {
public:
    using value_type = typename full_reference::value_type;

    constexpr explicit block_reference(full_reference ref) noexcept : full_(ref), is_tail_(false) {}
    constexpr explicit block_reference(tail_reference ref) noexcept : tail_(ref), is_tail_(true) {}

    constexpr auto size() const noexcept requires requires (full_reference r) { r.size(); } {
        return apply([](auto r) { return r.size(); });
    }

    constexpr auto operator[](std::size_t i) const noexcept requires requires (full_reference r) { r[i]; } {
        return apply([i](auto r) { return r[i]; });
    }

    template<auto... members>
    constexpr decltype(auto) get() const noexcept
        requires has_member_path<full_reference, members...>
    {
        return apply([](auto r) -> decltype(auto) { return r.template get<members...>(); });
    }

    constexpr decltype(auto) value() const noexcept requires requires (full_reference r) { r.value(); } {
        return apply([](auto r) -> decltype(auto) { return r.value(); });
    }

    constexpr value_type load() const {
        return apply([](auto r) { return r.load(); });
    }

    constexpr void store(value_type const& v) const
        requires requires (full_reference r) { r.store(v); }
    {
        apply([&v](auto r) { r.store(v); });
    }

private:
    template<typename operation>
    constexpr decltype(auto) apply(operation op) const {
        return select_block(is_tail_,
            [&]() -> decltype(auto) { return op(full_); },
            [&]() -> decltype(auto) { return op(tail_); });
    }

    union {
        full_reference full_;
        tail_reference tail_;
    };
    bool is_tail_;
};

}
