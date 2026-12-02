#pragma once

#include <cstdint>

#include "diagnostics/wall_clock.hpp"

namespace cvc::diagnostics {

// The operating system's calendar time (std::chrono::system_clock).
class CSystemWallClock final : public IWallClock {
public:
    [[nodiscard]]
    std::int64_t nowUtcMs() const noexcept override;
};

}  // namespace cvc::diagnostics
