#include "diagnostics/dtc_store.hpp"

namespace cvc::diagnostics {

bool CDtcStore::add(TDtcCode code, std::int64_t nowUtcMs) noexcept {
    for (std::size_t i = 0U; i < snapshot_.count; ++i) {
        SDtcRecord& record = snapshot_.records[i];
        if (record.code == code) {
            record.lastConfirmedUtcMs = nowUtcMs;
            ++record.occurrences;
            ++version_;
            return true;
        }
    }
    if (snapshot_.count == SDtcSnapshot::kCapacity) {
        ++notStored_;
        return false;
    }
    snapshot_.records[snapshot_.count] = SDtcRecord{code, nowUtcMs, nowUtcMs, 1U};
    ++snapshot_.count;
    ++version_;
    return true;
}

void CDtcStore::clear() noexcept {
    snapshot_ = SDtcSnapshot{};
    ++version_;
}

void CDtcStore::restore(const SDtcSnapshot& snapshot) noexcept {
    snapshot_ = snapshot;
    ++version_;
}

const SDtcSnapshot& CDtcStore::snapshot() const noexcept {
    return snapshot_;
}

std::uint64_t CDtcStore::version() const noexcept {
    return version_;
}

std::uint64_t CDtcStore::notStored() const noexcept {
    return notStored_;
}

}  // namespace cvc::diagnostics
