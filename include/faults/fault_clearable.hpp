#pragma once

namespace cvc::faults {

// A component whose faults a diagnostic tool can clear (SYS_DIAG_002, SYS_FAULT_005).
class IFaultClearable {
public:
    virtual ~IFaultClearable() = default;

    // Makes every fault inactive, latched Critical faults included. A condition still present confirms its
    // fault again after the confirmation time. Called on the logic thread.
    virtual void clearFaults() noexcept = 0;
};

}  // namespace cvc::faults
