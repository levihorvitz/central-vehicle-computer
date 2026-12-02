#pragma once

#include <termios.h>
#include <unistd.h>

namespace cvc::apps {

// Puts the terminal in non-canonical mode without echo, so single key presses can be read
// without waiting; restores the previous mode on destruction.
class CRawTerminal final {
public:
    CRawTerminal() noexcept {
        if (::isatty(STDIN_FILENO) == 0 || ::tcgetattr(STDIN_FILENO, &saved_) != 0) {
            return;
        }
        termios raw = saved_;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        active_ = ::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }

    CRawTerminal(const CRawTerminal&) = delete;
    CRawTerminal& operator=(const CRawTerminal&) = delete;
    CRawTerminal(CRawTerminal&&) = delete;
    CRawTerminal& operator=(CRawTerminal&&) = delete;

    ~CRawTerminal() {
        if (active_) {
            ::tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
        }
    }

    [[nodiscard]]
    bool isActive() const noexcept {
        return active_;
    }

private:
    termios saved_{};
    bool active_ = false;
};

}  // namespace cvc::apps
