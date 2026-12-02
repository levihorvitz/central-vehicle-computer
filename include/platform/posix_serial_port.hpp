#pragma once

#include <cstddef>

#include "platform/serial_port.hpp"

namespace cvc::platform {

// A serial device such as /dev/serial0, opened raw (8N1, no flow control, no echo) and non-blocking.
class CPosixSerialPort final : public ISerialPort {
public:
    CPosixSerialPort() noexcept = default;
    CPosixSerialPort(const CPosixSerialPort&) = delete;
    CPosixSerialPort& operator=(const CPosixSerialPort&) = delete;
    CPosixSerialPort(CPosixSerialPort&&) = delete;
    CPosixSerialPort& operator=(CPosixSerialPort&&) = delete;
    ~CPosixSerialPort() override;

    // baud: 4800, 9600, 38400, 57600 or 115200. Returns false if the device cannot be opened or set up.
    [[nodiscard]]
    bool open(const char* path, unsigned int baud) noexcept;

    void close() noexcept;

    [[nodiscard]]
    long read(char* buffer, std::size_t capacity) noexcept override;

private:
    int fd_ = -1;
};

}  // namespace cvc::platform
