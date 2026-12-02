#pragma once

#include <cstddef>

namespace cvc::platform {

// A byte stream from a serial device, read without waiting (the GPS receiver's NMEA output).
class ISerialPort {
public:
    virtual ~ISerialPort() = default;

    // Reads what has arrived, at most capacity bytes, without waiting. Returns the number of bytes read, 0
    // when none has arrived, or -1 when the port has failed.
    [[nodiscard]]
    virtual long read(char* buffer, std::size_t capacity) noexcept = 0;
};

}  // namespace cvc::platform
