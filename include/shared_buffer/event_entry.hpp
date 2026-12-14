#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/event_writer.hpp"

namespace cvc::shared_buffer {

// Carries occurrences that must not be missed, such as a request, from one writer to a fixed number of
// readers (ADR 0003, ADR 0022). The entry holds the last kCapacity events and the position of each of up to
// kMaxReaders readers; each event is stored once, whatever the number of readers. The writer never waits for
// a reader. The owner creates the entry and hands out the access to it before the cycle runs: one writer and
// up to kMaxReaders readers. Used only on the logic thread, so it has no locks (SW_BUF_006).
template <typename T, std::size_t kCapacity, std::size_t kMaxReaders>
class CEventEntry final {
    static_assert(kCapacity > 0U, "an event entry holds at least one event");
    static_assert(kMaxReaders > 0U, "an event entry has at least one reader");
    static_assert(std::is_nothrow_default_constructible_v<T>, "T must be nothrow default constructible");
    static_assert(std::is_nothrow_copy_assignable_v<T>, "T must be nothrow copy assignable");

public:
    CEventEntry() noexcept = default;

    CEventEntry(const CEventEntry&) = delete;
    CEventEntry& operator=(const CEventEntry&) = delete;
    CEventEntry(CEventEntry&&) = delete;
    CEventEntry& operator=(CEventEntry&&) = delete;
    ~CEventEntry() = default;

    // The one writer of the entry. Asking for a second one is a programming error, caught by an assert.
    // [SW_BUF_012]
    [[nodiscard]]
    CEventWriter<T> writer() noexcept {
        assert(!writerGiven_ && "an event entry has one writer (ADR 0022)");
        writerGiven_ = true;
        return CEventWriter<T>(events_.data(), kCapacity, writeCount_);
    }

    // A new reader, which takes the events published from now on. Once kMaxReaders readers were given, the
    // reader returned is not connected; the component given it fails its init() (ADR 0020).
    // [SW_BUF_010]
    [[nodiscard]]
    CEventReader<T> reader() noexcept {
        if (readerCount_ == kMaxReaders) {
            return CEventReader<T>{};
        }
        const std::size_t place = readerCount_;
        ++readerCount_;
        readCounts_[place] = writeCount_;
        return CEventReader<T>(events_.data(), kCapacity, writeCount_, readCounts_[place], missed_[place]);
    }

    // [SW_BUF_010]
    [[nodiscard]]
    std::size_t readerCount() const noexcept {
        return readerCount_;
    }

private:
    std::array<T, kCapacity> events_{};
    std::uint64_t writeCount_ = 0U;
    std::array<std::uint64_t, kMaxReaders> readCounts_{};  // Events taken by each reader.
    std::array<std::uint64_t, kMaxReaders> missed_{};      // Events each reader missed.
    std::size_t readerCount_ = 0U;
    bool writerGiven_ = false;
};

}  // namespace cvc::shared_buffer
