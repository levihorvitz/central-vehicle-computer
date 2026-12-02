#include <array>

#include "comm/crc8.hpp"
#include "comm/e2e.hpp"

namespace cvc::comm {

std::uint8_t e2eCrc(TMessageId id, const TPayload& payload) noexcept {
    std::array<std::uint8_t, 2U + kCrcByte> data{};
    data[0] = static_cast<std::uint8_t>(id & 0xFFU);
    data[1] = static_cast<std::uint8_t>(id >> 8U);
    for (std::size_t i = 0; i < kCrcByte; ++i) {
        data[i + 2] = payload[i];
    }
    return crc8SaeJ1850(data.data(), data.size());
}

}  // namespace cvc::comm
