#pragma once

#include <cstdint>
#include <type_traits>

namespace cvc::shared_buffer {

// Holds the latest value of one signal, published by one manager and read by any manager.
// Used only on the logic thread, so it has no locks (SW_BUF_006).
template <typename T>
class CStatusEntry final {
    static_assert(std::is_nothrow_copy_constructible_v<T>, "T must be nothrow copy constructible");
    static_assert(std::is_nothrow_copy_assignable_v<T>, "T must be nothrow copy assignable");

public:
    // initial: the value read before the first publish (SW_BUF_004).
    explicit CStatusEntry(const T& initial = T{}) noexcept : value_(initial) {}

    CStatusEntry(const CStatusEntry&) = delete;
    CStatusEntry& operator=(const CStatusEntry&) = delete;
    CStatusEntry(CStatusEntry&&) = delete;
    CStatusEntry& operator=(CStatusEntry&&) = delete;
    ~CStatusEntry() = default;

    // [SW_BUF_001] [SW_BUF_002] [SW_BUF_005] [SW_BUF_007]
    void publish(const T& value) noexcept {
        value_ = value;
        ++publishCount_;
    }

    // The latest published value, or the initial value before the first publish.
    // [SW_BUF_001] [SW_BUF_003] [SW_BUF_004] [SW_BUF_007]
    [[nodiscard]]
    const T& value() const noexcept {
        return value_;
    }

    // [SW_BUF_004]
    [[nodiscard]]
    bool hasValue() const noexcept {
        return publishCount_ != 0U;
    }

    // [SW_BUF_005]
    [[nodiscard]]
    std::uint64_t publishCount() const noexcept {
        return publishCount_;
    }

private:
    T value_;
    std::uint64_t publishCount_ = 0U;
};

}  // namespace cvc::shared_buffer
