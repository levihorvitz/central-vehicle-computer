#include "gps/gps_receiver.hpp"

#include <array>
#include <utility>

namespace cvc::gps {

CGpsReceiver::CGpsReceiver(core::IClock& clock, platform::ISerialPort* port,
                           shared_buffer::CStatusWriter<SGpsStatus> statusWriter) noexcept
    : clock_(clock), port_(port), statusWriter_(std::move(statusWriter)) {}

bool CGpsReceiver::init() noexcept {
    return true;
}

void CGpsReceiver::step() noexcept {
    const core::TTimePoint now = clock_.now();
    if (port_ != nullptr && !portFailed_) {
        std::array<char, kMaxBytesPerStep> bytes{};
        const long received = port_->read(bytes.data(), bytes.size());
        if (received < 0) {
            portFailed_ = true;
        }
        std::string_view sentence;
        for (long i = 0; i < received; ++i) {
            if (reader_.push(bytes[static_cast<std::size_t>(i)], sentence)) {
                handleSentence(sentence, now);
            }
        }
    }

    SGpsStatus status;
    if (latest_.has_value() && now - latestAt_ < kFixMaxAge) {
        status.fix = latest_;
        status.receivedAt = latestAt_;
    }
    statusWriter_.publish(status);
}

// Only RMC carries the fix; other sentences with a valid checksum are ignored.
void CGpsReceiver::handleSentence(std::string_view sentence, core::TTimePoint now) noexcept {
    if (!hasValidChecksum(sentence)) {
        ++badSentences_;
        return;
    }
    const std::optional<SGpsFix> fix = parseRmc(sentence);
    if (fix.has_value()) {
        latest_ = fix;
        latestAt_ = now;
        ++validFixes_;
    }
}

std::uint64_t CGpsReceiver::validFixes() const noexcept {
    return validFixes_;
}

std::uint64_t CGpsReceiver::badSentences() const noexcept {
    return badSentences_;
}

bool CGpsReceiver::portFailed() const noexcept {
    return portFailed_;
}

}  // namespace cvc::gps
