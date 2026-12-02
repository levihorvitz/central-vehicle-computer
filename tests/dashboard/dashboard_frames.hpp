#pragma once

#include <cstdint>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"

namespace cvc::test {

// Builds received frames as the units and the central computer send them: encoded, with E2E protection.
class CDashboardFrames final {
public:
    template <typename TMessage>
    comm::SReceivedFrame frame(const TMessage& message, core::TTimePoint at) {
        comm::SReceivedFrame received;
        received.frame.id = TMessage::kId;
        received.frame.dlc = comm::kMaxCanDlc;
        EXPECT_EQ(comm::encode(message, received.frame.data), comm::EEncodeResult::kOk);
        senderFor(TMessage::kId).protect(received.frame.data);
        received.timestamp = at;
        return received;
    }

    static comm::SDashboardStatus status(bool amber, bool red, unsigned int count, unsigned int index,
                                         std::uint16_t dtc) {
        comm::SDashboardStatus message;
        message.amberLamp = amber;
        message.redLamp = red;
        message.alert = red;
        message.faultCount = static_cast<float>(count);
        message.faultIndex = static_cast<float>(index);
        message.faultDtc = static_cast<float>(dtc);
        return message;
    }

private:
    comm::CE2eSender& senderFor(comm::TMessageId id) {
        switch (id) {
            case comm::SEngineStatus::kId:
                return engine_;
            case comm::SBrakeStatus::kId:
                return brakes_;
            case comm::SLightCommand::kId:
                return command_;
            case comm::SLightStatus::kId:
                return lights_;
            case comm::SVehicleState::kId:
                return vehicle_;
            case comm::SBatteryStatus::kId:
                return battery_;
            default:
                return dashboard_;
        }
    }

    comm::CE2eSender engine_{comm::SEngineStatus::kId};
    comm::CE2eSender brakes_{comm::SBrakeStatus::kId};
    comm::CE2eSender command_{comm::SLightCommand::kId};
    comm::CE2eSender lights_{comm::SLightStatus::kId};
    comm::CE2eSender vehicle_{comm::SVehicleState::kId};
    comm::CE2eSender dashboard_{comm::SDashboardStatus::kId};
    comm::CE2eSender battery_{comm::SBatteryStatus::kId};
};

}  // namespace cvc::test
