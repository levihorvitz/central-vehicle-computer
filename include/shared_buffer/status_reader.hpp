#pragma once

#include <cassert>
#include <cstdint>

namespace cvc::shared_buffer {

template <typename T>
class CStatusEntry;

// The read access to one status entry: reads only, never changes it (ADR 0021). An entry gives any number of
// readers (CStatusEntry::reader()); a reader is a small handle, copied freely. A default-constructed reader is
// not connected to an entry, for arrays filled before the scheduler runs; reading through it is a programming
// error.
template <typename T>
class CStatusReader final {
public:
    CStatusReader() noexcept = default;

    // The latest published value, or the initial value before the first publish.
    // [SW_BUF_001] [SW_BUF_003] [SW_BUF_004] [SW_BUF_007]
    [[nodiscard]]
    const T& value() const noexcept {
        assert(isConnected() && "reading through a reader not connected to an entry");
        return *value_;
    }

    // [SW_BUF_004]
    [[nodiscard]]
    bool hasValue() const noexcept {
        return publishCount() != 0U;
    }

    // [SW_BUF_005]
    [[nodiscard]]
    std::uint64_t publishCount() const noexcept {
        assert(isConnected() && "reading through a reader not connected to an entry");
        return *publishCount_;
    }

    [[nodiscard]]
    bool isConnected() const noexcept {
        return value_ != nullptr;
    }

private:
    friend class CStatusEntry<T>;

    CStatusReader(const T& value, const std::uint64_t& publishCount) noexcept
        : value_(&value), publishCount_(&publishCount) {}

    const T* value_ = nullptr;
    const std::uint64_t* publishCount_ = nullptr;
};

}  // namespace cvc::shared_buffer
