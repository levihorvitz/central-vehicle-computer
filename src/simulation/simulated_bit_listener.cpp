#include "simulation/simulated_bit_listener.hpp"

#include "comm/e2e.hpp"

namespace cvc::simulation {

CSimulatedBitListener::CSimulatedBitListener(comm::EBitTarget target) noexcept : target_(target) {}

bool CSimulatedBitListener::onFrame(const comm::SCanFrame& frame, CSimulatedSelfTest& selfTest) noexcept {
    if (frame.id != comm::SBitRequest::kId) {
        return false;
    }
    if (frame.dlc != comm::kMaxCanDlc) {
        return true;
    }
    const comm::EE2eResult result = e2e_.check(frame.data);
    if (result == comm::EE2eResult::kCorrupted || result == comm::EE2eResult::kRepeated) {
        return true;
    }
    comm::SBitRequest request;
    comm::decode(frame.data, request);
    const bool named = request.bitTarget.has_value() && *request.bitTarget == target_;
    if (named && !named_) {
        selfTest.restart();
    }
    named_ = named;
    return true;
}

}  // namespace cvc::simulation
