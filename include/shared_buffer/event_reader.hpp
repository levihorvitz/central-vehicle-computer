#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace cvc::shared_buffer {

template <typename T, std::size_t kCapacity, std::size_t kMaxReaders>
class CEventEntry;

// The read access of one reader to one event entry (ADR 0022). The entry keeps the position of each reader,
// so each reader takes every event once, in the order published, at its own pace. A reader owns its
// position, so it cannot be copied; moving it hands the position over. A default-constructed reader, or one
// asked from an entry whose reader places are all taken, is not connected; taking through it is a
// programming error.
template <typename T>
class CEventReader final {
public:
    CEventReader() noexcept = default;

    CEventReader(const CEventReader&) = delete;
    CEventReader& operator=(const CEventReader&) = delete;
    CEventReader& operator=(CEventReader&&) = delete;
    ~CEventReader() = default;

    CEventReader(CEventReader&& other) noexcept
        : events_(other.events_),
          capacity_(other.capacity_),
          writeCount_(other.writeCount_),
          readCount_(other.readCount_),
          missed_(other.missed_) {
        other.events_ = nullptr;
        other.writeCount_ = nullptr;
        other.readCount_ = nullptr;
        other.missed_ = nullptr;
    }

    // Takes the oldest event this reader has not taken yet; returns false when there is none. A reader that
    // fell behind by more than the capacity first counts the overwritten events as missed and goes on with
    // the oldest event the entry still holds.
    // [SW_BUF_009] [SW_BUF_010] [SW_BUF_011]
    [[nodiscard]]
    bool tryTake(T& event) noexcept {
        assert(isConnected() && "taking through a reader not connected to an entry");
        const std::uint64_t written = *writeCount_;
        if (*readCount_ == written) {
            return false;
        }
        if (written - *readCount_ > capacity_) {
            *missed_ += written - *readCount_ - capacity_;
            *readCount_ = written - capacity_;
        }
        event = events_[*readCount_ % capacity_];
        ++*readCount_;
        return true;
    }

    // Events overwritten before this reader took them.
    // [SW_BUF_011]
    [[nodiscard]]
    std::uint64_t missedEvents() const noexcept {
        assert(isConnected() && "reading through a reader not connected to an entry");
        return *missed_;
    }

    // [SW_BUF_010]
    [[nodiscard]]
    bool isConnected() const noexcept {
        return events_ != nullptr;
    }

private:
    template <typename, std::size_t, std::size_t>
    friend class CEventEntry;

    CEventReader(const T* events, std::size_t capacity, const std::uint64_t& writeCount, std::uint64_t& readCount,
                 std::uint64_t& missed) noexcept
        : events_(events), capacity_(capacity), writeCount_(&writeCount), readCount_(&readCount), missed_(&missed) {}

    const T* events_ = nullptr;
    std::size_t capacity_ = 0U;
    const std::uint64_t* writeCount_ = nullptr;
    std::uint64_t* readCount_ = nullptr;
    std::uint64_t* missed_ = nullptr;
};

}  // namespace cvc::shared_buffer
