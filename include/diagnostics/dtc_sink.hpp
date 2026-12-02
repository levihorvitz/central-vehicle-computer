#pragma once

#include "diagnostics/dtc_store.hpp"

namespace cvc::diagnostics {

// Where the DTC recorder hands over the stored DTCs to be made persistent (SW_DIAG_004).
class IDtcSink {
public:
    virtual ~IDtcSink() = default;

    // Returns false, without waiting, if the snapshot cannot be taken now; it is offered again later.
    [[nodiscard]]
    virtual bool offer(const SDtcSnapshot& snapshot) noexcept = 0;
};

}  // namespace cvc::diagnostics
