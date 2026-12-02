#include "platform/posix_serial_port.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <cerrno>

namespace cvc::platform {

namespace {

[[nodiscard]]
bool toSpeed(unsigned int baud, speed_t& speed) noexcept {
    switch (baud) {
        case 4800U:
            speed = B4800;
            return true;
        case 9600U:
            speed = B9600;
            return true;
        case 38400U:
            speed = B38400;
            return true;
        case 57600U:
            speed = B57600;
            return true;
        case 115200U:
            speed = B115200;
            return true;
        default:
            return false;
    }
}

}  // namespace

CPosixSerialPort::~CPosixSerialPort() {
    close();
}

bool CPosixSerialPort::open(const char* path, unsigned int baud) noexcept {
    close();
    speed_t speed{};
    if (!toSpeed(baud, speed)) {
        return false;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open() is variadic for the mode argument.
    const int fd = ::open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    termios settings{};
    if (::tcgetattr(fd, &settings) != 0) {
        ::close(fd);
        return false;
    }
    ::cfmakeraw(&settings);
    settings.c_cflag |= CLOCAL | CREAD;
    settings.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS | CSTOPB);
    if (::cfsetispeed(&settings, speed) != 0 || ::cfsetospeed(&settings, speed) != 0 ||
        ::tcsetattr(fd, TCSANOW, &settings) != 0) {
        ::close(fd);
        return false;
    }
    fd_ = fd;
    return true;
}

void CPosixSerialPort::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

long CPosixSerialPort::read(char* buffer, std::size_t capacity) noexcept {
    if (fd_ < 0) {
        return -1;
    }
    const ssize_t received = ::read(fd_, buffer, capacity);
    if (received < 0) {
        return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 0 : -1;
    }
    return static_cast<long>(received);
}

}  // namespace cvc::platform
