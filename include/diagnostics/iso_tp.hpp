#pragma once

#include <cstddef>
#include <cstdint>

#include "comm/can_frame.hpp"

// ISO 15765-2 (ISO-TP) frames with normal addressing, as OBD-II on CAN uses them (ISO 15765-4).
namespace cvc::diagnostics::iso_tp {

enum class EFrameType : std::uint8_t {
    kSingle = 0U,
    kFirst = 1U,
    kConsecutive = 2U,
    kFlowControl = 3U,
    kInvalid = 0xFU,
};

enum class EFlowStatus : std::uint8_t {
    kContinueToSend = 0U,
    kWait = 1U,
    kOverflow = 2U,
};

inline constexpr std::size_t kSingleFrameMaxData = 7U;
inline constexpr std::size_t kFirstFrameData = 6U;
inline constexpr std::size_t kConsecutiveFrameData = 7U;
inline constexpr std::size_t kMaxMessageLength = 4095U;
inline constexpr std::uint8_t kPadding = 0x00U;

[[nodiscard]]
inline EFrameType frameType(const comm::SCanFrame& frame) noexcept {
    if (frame.dlc == 0U) {
        return EFrameType::kInvalid;
    }
    const auto type = static_cast<std::uint8_t>(frame.data[0] >> 4U);
    return type <= 3U ? static_cast<EFrameType>(type) : EFrameType::kInvalid;
}

// A frame of 8 bytes with id, filled with padding.
[[nodiscard]]
inline comm::SCanFrame paddedFrame(std::uint32_t id) noexcept {
    comm::SCanFrame frame;
    frame.id = id;
    frame.dlc = comm::kMaxCanDlc;
    frame.data.fill(kPadding);
    return frame;
}

}  // namespace cvc::diagnostics::iso_tp
