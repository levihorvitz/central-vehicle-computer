#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "diagnostics/dtc.hpp"
#include "faults/fault_severity.hpp"

namespace cvc::diagnostics {

// One configurable fault: its DTC, the severity it has without a configuration file, and the lowest severity
// a file may give it (ADR 0023).
struct SFaultDefinition {
    TDtcCode dtc = kNoDtc;
    faults::EFaultSeverity defaultSeverity = faults::EFaultSeverity::kInfo;
    faults::EFaultSeverity minimumSeverity = faults::EFaultSeverity::kInfo;
};

enum class EConfigurationResult : std::uint8_t {
    kLoaded,
    kNoFile,   // No file: the defaults are used.
    kInvalid,  // The file was rejected: the defaults are used; error() says why.
};

enum class EConfigurationError : std::uint8_t {
    kNone,
    kUnreadable,       // The file cannot be read, or is larger than kMaxFileSize.
    kWrongHeader,      // The first line is not "CVC-FAULTS 1".
    kWrongChecksum,    // No END line, or its CRC does not match.
    kMalformedLine,    // A line is not "<DTC> <severity>" or a comment.
    kUnknownFault,     // A DTC that is not a configurable fault.
    kDuplicateFault,   // A DTC listed twice.
    kUnknownSeverity,  // Not Info, Warning, Degraded or Critical.
    kBelowMinimum,     // A severity lower than the fault's minimum.
    kMissingFault,     // A configurable fault the file does not list.
};

[[nodiscard]]
const char* describe(EConfigurationError error) noexcept;

// The severity of every configurable fault: the defaults, replaced by those of a fault configuration file
// when the whole file is valid (SW_CFG_001 to SW_CFG_004). Loaded once at start-up, before the managers are
// initialised; uses only fixed buffers.
//
// File format: a header line "CVC-FAULTS 1", then one line "<DTC> <severity>" for every configurable fault,
// in any order, with comment lines starting with '#' allowed, and last the line "END <crc>" of every file of
// the central computer (checksummed_text.hpp).
class CFaultConfiguration final {
public:
    static constexpr std::size_t kMaxFaults = 32U;
    static constexpr std::size_t kMaxFileSize = 4096U;

    template <std::size_t kCount>
    explicit CFaultConfiguration(const std::array<SFaultDefinition, kCount>& definitions) noexcept
        : CFaultConfiguration(definitions.data(), kCount) {
        static_assert(kCount <= kMaxFaults, "at most kMaxFaults configurable faults");
    }

    // Reads the file at path and applies it if it is valid; otherwise the severities stay as they were.
    // [SW_CFG_001] [SW_CFG_002] [SW_CFG_003]
    [[nodiscard]]
    EConfigurationResult load(const char* path) noexcept;

    // Applies the text of a configuration file if it is valid, whole or not at all.
    // [SW_CFG_001] [SW_CFG_002] [SW_CFG_004]
    [[nodiscard]]
    bool apply(const char* text, std::size_t length) noexcept;

    // The severity of the fault with this DTC; empty if it is not a configurable fault.
    [[nodiscard]]
    std::optional<faults::EFaultSeverity> severityOf(TDtcCode dtc) const noexcept;

    // Why the last load() or apply() rejected the file, and the line, counted from 1; 0 if not about a line.
    [[nodiscard]]
    EConfigurationError error() const noexcept;
    [[nodiscard]]
    std::size_t errorLine() const noexcept;

private:
    CFaultConfiguration(const SFaultDefinition* definitions, std::size_t count) noexcept;

    [[nodiscard]]
    bool reject(EConfigurationError error, std::size_t line) noexcept;

    // The index of the definition of dtc, or count_ if none.
    [[nodiscard]]
    std::size_t indexOf(TDtcCode dtc) const noexcept;

    std::array<SFaultDefinition, kMaxFaults> definitions_{};
    std::array<faults::EFaultSeverity, kMaxFaults> severities_{};
    std::size_t count_ = 0U;
    EConfigurationError error_ = EConfigurationError::kNone;
    std::size_t errorLine_ = 0U;
};

}  // namespace cvc::diagnostics
