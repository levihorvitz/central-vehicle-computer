#pragma once

#include <cstdint>

#include "comm/message_codec.hpp"

namespace cvc::diagnostics {

// Whether an initiated self-test was started.
enum class EInitiatedBitStart : std::uint8_t {
    kStarted,
    kBusy,         // Another self-test is running; one at a time.
    kUnknownUnit,  // The unit is not one this computer can test.
};

// The result of an initiated self-test.
enum class EInitiatedBitResult : std::uint8_t {
    kPassed,
    kFailed,
    kNoResponse,  // The unit did not start or did not finish its self-test in time.
};

// Runs the self-test of one unit on request, for the diagnostic server (SYS_DIAG_003, ADR 0016).
class IInitiatedBit {
public:
    virtual ~IInitiatedBit() = default;

    // Called on the logic thread, like every method here.
    [[nodiscard]]
    virtual EInitiatedBitStart start(comm::EBitTarget unit) noexcept = 0;

    // Gives the result of the self-test started last, once, when it is known.
    [[nodiscard]]
    virtual bool takeResult(EInitiatedBitResult& result) noexcept = 0;
};

}  // namespace cvc::diagnostics
