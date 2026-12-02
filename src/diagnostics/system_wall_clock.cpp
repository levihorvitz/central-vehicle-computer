#include "diagnostics/system_wall_clock.hpp"

#include <chrono>

namespace cvc::diagnostics {

std::int64_t CSystemWallClock::nowUtcMs() const noexcept {
    const auto sinceEpoch = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(sinceEpoch).count();
}

}  // namespace cvc::diagnostics
