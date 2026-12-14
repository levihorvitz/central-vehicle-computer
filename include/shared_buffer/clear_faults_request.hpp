#pragma once

#include <cstddef>

#include "shared_buffer/event_entry.hpp"

namespace cvc::shared_buffer {

// Published by the diagnostic server on an OBD-II service 04 request: every component that owns faults
// clears them. An event, not a status (ADR 0022): a clear must reach every reader once, even when two
// arrive before a reader runs.
// [SW_DIAG_007] [SW_MGR_012] [SW_HLT_006]
struct SClearFaultsRequest {};

// The six unit managers and the health monitor read the requests, with one place to spare.
inline constexpr std::size_t kClearFaultsRequestCapacity = 4U;
inline constexpr std::size_t kMaxClearFaultsReaders = 8U;

using TClearFaultsRequests = CEventEntry<SClearFaultsRequest, kClearFaultsRequestCapacity, kMaxClearFaultsReaders>;

}  // namespace cvc::shared_buffer
