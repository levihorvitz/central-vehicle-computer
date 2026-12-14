#include "diagnostics/fault_configuration.hpp"

#include <cassert>
#include <cstring>

#include "diagnostics/checksummed_text.hpp"

namespace cvc::diagnostics {

using faults::EFaultSeverity;

namespace {

constexpr const char* kHeader = "CVC-FAULTS 1\n";
constexpr std::size_t kDtcLength = 5U;

struct SSeverityName {
    const char* name;
    EFaultSeverity severity;
};

constexpr std::array<SSeverityName, 4> kSeverityNames{{
    {"Info", EFaultSeverity::kInfo},
    {"Warning", EFaultSeverity::kWarning},
    {"Degraded", EFaultSeverity::kDegraded},
    {"Critical", EFaultSeverity::kCritical},
}};

// The severity named by the `length` characters at text.
[[nodiscard]]
bool parseSeverity(const char* text, std::size_t length, EFaultSeverity& severity) noexcept {
    for (const SSeverityName& entry : kSeverityNames) {
        if (std::strlen(entry.name) == length && std::memcmp(entry.name, text, length) == 0) {
            severity = entry.severity;
            return true;
        }
    }
    return false;
}

}  // namespace

const char* describe(EConfigurationError error) noexcept {
    switch (error) {
        case EConfigurationError::kNone:
            return "no error";
        case EConfigurationError::kUnreadable:
            return "the file cannot be read or is too large";
        case EConfigurationError::kWrongHeader:
            return "the first line is not CVC-FAULTS 1";
        case EConfigurationError::kWrongChecksum:
            return "the END line is missing or its checksum does not match";
        case EConfigurationError::kMalformedLine:
            return "a line is not <DTC> <severity>";
        case EConfigurationError::kUnknownFault:
            return "a DTC that is not a configurable fault";
        case EConfigurationError::kDuplicateFault:
            return "a DTC listed twice";
        case EConfigurationError::kUnknownSeverity:
            return "a severity other than Info, Warning, Degraded or Critical";
        case EConfigurationError::kBelowMinimum:
            return "a severity below the fault's minimum";
        case EConfigurationError::kMissingFault:
            return "a configurable fault is not listed";
    }
    return "unknown error";
}

CFaultConfiguration::CFaultConfiguration(const SFaultDefinition* definitions, std::size_t count) noexcept {
    for (std::size_t i = 0U; i < count; ++i) {
        assert(definitions[i].dtc != kNoDtc && "a fault has a DTC");
        assert(indexOf(definitions[i].dtc) == count_ && "a fault is defined once");
        assert(definitions[i].defaultSeverity >= definitions[i].minimumSeverity && "the default meets the minimum");
        definitions_[count_] = definitions[i];
        severities_[count_] = definitions[i].defaultSeverity;
        ++count_;
    }
}

EConfigurationResult CFaultConfiguration::load(const char* path) noexcept {
    std::array<char, kMaxFileSize> text{};
    std::size_t length = 0U;
    switch (readSmallFile(path, text.data(), text.size(), length)) {
        case EReadResult::kRead:
            break;
        case EReadResult::kNoFile:
            error_ = EConfigurationError::kNone;
            errorLine_ = 0U;
            return EConfigurationResult::kNoFile;
        case EReadResult::kFailed:
            static_cast<void>(reject(EConfigurationError::kUnreadable, 0U));
            return EConfigurationResult::kInvalid;
    }
    return apply(text.data(), length) ? EConfigurationResult::kLoaded : EConfigurationResult::kInvalid;
}

bool CFaultConfiguration::apply(const char* text, std::size_t length) noexcept {
    const std::size_t headerLength = std::strlen(kHeader);
    if (length < headerLength || std::memcmp(text, kHeader, headerLength) != 0) {
        return reject(EConfigurationError::kWrongHeader, 1U);
    }
    std::size_t contentLength = 0U;
    if (!verifyEndLine(text, length, contentLength) || contentLength < headerLength) {
        return reject(EConfigurationError::kWrongChecksum, 0U);
    }

    std::array<EFaultSeverity, kMaxFaults> severities{};
    std::array<bool, kMaxFaults> listed{};
    const char* cursor = text + headerLength;
    const char* const end = text + contentLength;
    std::size_t line = 1U;
    while (cursor < end) {
        ++line;
        const char* const lineEnd =
            static_cast<const char*>(std::memchr(cursor, '\n', static_cast<std::size_t>(end - cursor)));
        if (lineEnd == nullptr) {
            return reject(EConfigurationError::kMalformedLine, line);
        }
        if (*cursor == '#') {
            cursor = lineEnd + 1;
            continue;
        }

        // "<DTC> <severity>"
        const auto lineLength = static_cast<std::size_t>(lineEnd - cursor);
        if (lineLength < kDtcLength + 2U || cursor[kDtcLength] != ' ') {
            return reject(EConfigurationError::kMalformedLine, line);
        }
        TDtcText dtcText{};
        std::memcpy(dtcText.data(), cursor, kDtcLength);
        TDtcCode dtc = kNoDtc;
        if (!parseDtc(dtcText.data(), dtc)) {
            return reject(EConfigurationError::kMalformedLine, line);
        }
        const std::size_t index = indexOf(dtc);
        if (index == count_) {
            return reject(EConfigurationError::kUnknownFault, line);
        }
        if (listed[index]) {
            return reject(EConfigurationError::kDuplicateFault, line);
        }
        EFaultSeverity severity = EFaultSeverity::kInfo;
        if (!parseSeverity(cursor + kDtcLength + 1U, lineLength - kDtcLength - 1U, severity)) {
            return reject(EConfigurationError::kUnknownSeverity, line);
        }
        if (severity < definitions_[index].minimumSeverity) {
            return reject(EConfigurationError::kBelowMinimum, line);
        }
        severities[index] = severity;
        listed[index] = true;
        cursor = lineEnd + 1;
    }

    for (std::size_t i = 0U; i < count_; ++i) {
        if (!listed[i]) {
            return reject(EConfigurationError::kMissingFault, 0U);
        }
    }
    severities_ = severities;
    error_ = EConfigurationError::kNone;
    errorLine_ = 0U;
    return true;
}

std::optional<EFaultSeverity> CFaultConfiguration::severityOf(TDtcCode dtc) const noexcept {
    const std::size_t index = indexOf(dtc);
    if (index == count_) {
        return std::nullopt;
    }
    return severities_[index];
}

EConfigurationError CFaultConfiguration::error() const noexcept {
    return error_;
}

std::size_t CFaultConfiguration::errorLine() const noexcept {
    return errorLine_;
}

bool CFaultConfiguration::reject(EConfigurationError error, std::size_t line) noexcept {
    error_ = error;
    errorLine_ = line;
    return false;
}

std::size_t CFaultConfiguration::indexOf(TDtcCode dtc) const noexcept {
    for (std::size_t i = 0U; i < count_; ++i) {
        if (definitions_[i].dtc == dtc) {
            return i;
        }
    }
    return count_;
}

}  // namespace cvc::diagnostics
