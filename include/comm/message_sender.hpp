#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"

namespace cvc::comm {

// Sends one message of the ICD with E2E protection (ADR 0007) and counts the sends that fail. A lost
// interface is reported to the interface status (SW_CANRX_011). A failed send is not retried: every
// message is sent again in the next cycle (ADR 0008).
template <typename TMessage>
class CMessageSender final {
public:
    CMessageSender(ICanBus& bus, CInterfaceStatus& interfaceStatus) noexcept
        : bus_(bus), interfaceStatus_(&interfaceStatus), e2e_(TMessage::kId) {}

    // Without an interface status, for a sender outside the central computer (a simulated unit).
    explicit CMessageSender(ICanBus& bus) noexcept : bus_(bus), e2e_(TMessage::kId) {}

    // Restarts the alive counter and the count of failed sends (ADR 0020).
    void reset() noexcept {
        e2e_ = CE2eSender(TMessage::kId);
        failedSends_ = 0U;
    }

    void send(const TMessage& message) noexcept {
        SCanFrame frame;
        frame.id = TMessage::kId;
        frame.dlc = kMaxCanDlc;
        if (encode(message, frame.data) != EEncodeResult::kOk) {
            ++failedSends_;
            return;
        }
        e2e_.protect(frame.data);

        switch (bus_.send(frame)) {
            case ESendResult::kAccepted:
                return;
            case ESendResult::kInterfaceLost:
                if (interfaceStatus_ != nullptr) {
                    interfaceStatus_->markLost();
                }
                break;
            case ESendResult::kNotOpen:
            case ESendResult::kInvalidFrame:
            case ESendResult::kNotPermitted:
            case ESendResult::kBufferFull:
            case ESendResult::kBusOff:
                break;
        }
        ++failedSends_;
    }

    [[nodiscard]]
    std::uint64_t failedSends() const noexcept {
        return failedSends_;
    }

private:
    ICanBus& bus_;
    CInterfaceStatus* interfaceStatus_ = nullptr;
    CE2eSender e2e_;
    std::uint64_t failedSends_ = 0U;
};

}  // namespace cvc::comm
