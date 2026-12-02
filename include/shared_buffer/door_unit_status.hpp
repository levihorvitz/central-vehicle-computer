#pragma once

#include <cstdint>
#include <optional>

namespace cvc::shared_buffer {

// Published by the doors manager every cycle. A status, not an event (ADR 0003). The open doors are empty
// when unknown: no message accepted since init or the door unit silent.
// [SW_DOR_001]
struct SDoorUnitStatus {
    // Bit 0 driver, 1 passenger, 2 rear left, 3 rear right: the door is open.
    std::optional<std::uint8_t> openDoors{};
    bool unitSilent = false;
};

}  // namespace cvc::shared_buffer
