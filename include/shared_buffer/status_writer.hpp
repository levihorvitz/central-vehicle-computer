#pragma once

#include <cassert>
#include <cstdint>

namespace cvc::shared_buffer {

template <typename T>
class CStatusEntry;

// The write access to one status entry: publishes only (ADR 0021). An entry gives one writer
// (CStatusEntry::writer()), so it cannot be copied; moving it hands the access over.
template <typename T>
class CStatusWriter final {
public:
    CStatusWriter(const CStatusWriter&) = delete;
    CStatusWriter& operator=(const CStatusWriter&) = delete;
    CStatusWriter& operator=(CStatusWriter&&) = delete;
    ~CStatusWriter() = default;

    CStatusWriter(CStatusWriter&& other) noexcept : value_(other.value_), publishCount_(other.publishCount_) {
        other.value_ = nullptr;
        other.publishCount_ = nullptr;
    }

    // [SW_BUF_001] [SW_BUF_002] [SW_BUF_005] [SW_BUF_007]
    void publish(const T& value) noexcept {
        assert(value_ != nullptr && "publish() on a moved-from writer");
        *value_ = value;
        ++*publishCount_;
    }

private:
    friend class CStatusEntry<T>;

    CStatusWriter(T& value, std::uint64_t& publishCount) noexcept : value_(&value), publishCount_(&publishCount) {}

    T* value_;
    std::uint64_t* publishCount_;
};

}  // namespace cvc::shared_buffer
