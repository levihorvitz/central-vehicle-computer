#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace cvc::shared_buffer {

template <typename T, std::size_t kCapacity, std::size_t kMaxReaders>
class CEventEntry;

// The write access to one event entry: publishes only (ADR 0022). An entry gives one writer
// (CEventEntry::writer()), so it cannot be copied; moving it hands the access over.
template <typename T>
class CEventWriter final {
public:
    CEventWriter(const CEventWriter&) = delete;
    CEventWriter& operator=(const CEventWriter&) = delete;
    CEventWriter& operator=(CEventWriter&&) = delete;
    ~CEventWriter() = default;

    CEventWriter(CEventWriter&& other) noexcept
        : events_(other.events_), capacity_(other.capacity_), writeCount_(other.writeCount_) {
        other.events_ = nullptr;
        other.writeCount_ = nullptr;
    }

    // Adds an event after the ones published before. Never waits for a reader: when the entry is full, the
    // oldest event is overwritten.
    // [SW_BUF_009] [SW_BUF_011]
    void publish(const T& event) noexcept {
        assert(events_ != nullptr && "publish() on a moved-from writer");
        events_[*writeCount_ % capacity_] = event;
        ++*writeCount_;
    }

private:
    template <typename, std::size_t, std::size_t>
    friend class CEventEntry;

    CEventWriter(T* events, std::size_t capacity, std::uint64_t& writeCount) noexcept
        : events_(events), capacity_(capacity), writeCount_(&writeCount) {}

    T* events_;
    std::size_t capacity_;
    std::uint64_t* writeCount_;
};

}  // namespace cvc::shared_buffer
