#pragma once

#include <cassert>
#include <cstdint>
#include <type_traits>

#include "shared_buffer/status_reader.hpp"
#include "shared_buffer/status_writer.hpp"

namespace cvc::shared_buffer {

// Holds the latest value of one signal. The owner creates the entry and hands out the access to it: one writer,
// to the component that publishes the signal, and readers, to any number of components (ADR 0003, ADR 0021).
// The entry itself has no read or publish functions. Used only on the logic thread, so it has no locks
// (SW_BUF_006).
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

    // The one writer of the entry. Asking for a second one is a programming error, caught by an assert.
    // [SW_BUF_008]
    [[nodiscard]]
    CStatusWriter<T> writer() noexcept {
        assert(!writerGiven_ && "a status entry has one writer (ADR 0021)");
        writerGiven_ = true;
        return CStatusWriter<T>(value_, publishCount_);
    }

    // A reader of the entry; there may be any number. [SW_BUF_001] [SW_BUF_008]
    [[nodiscard]]
    CStatusReader<T> reader() const noexcept {
        return CStatusReader<T>(value_, publishCount_);
    }

private:
    T value_;
    std::uint64_t publishCount_ = 0U;
    bool writerGiven_ = false;
};

}  // namespace cvc::shared_buffer
