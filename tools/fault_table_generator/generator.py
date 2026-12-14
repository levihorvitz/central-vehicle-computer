"""Generates the fault table, the DTC assignments and the fault configuration file from the faults XML."""

import dataclasses
import pathlib
import re
import xml.etree.ElementTree as ElementTree
import zlib

_SEVERITIES = ("Info", "Warning", "Degraded", "Critical")
_DTC = re.compile(r"([PCBU])([0-3][0-9A-F]{3})")
_ID = re.compile(r"k[A-Z][A-Za-z0-9]*")
_REQUIREMENT = re.compile(r"[A-Z]+_[A-Z]+_[0-9]{3}")
_FORMAT_VERSION = "1"
_MAX_FAULTS = 32  # diagnostics::CFaultConfiguration::kMaxFaults.
_MAX_LINE = 120  # .clang-format ColumnLimit.


class GeneratorError(Exception):
    """The faults XML cannot be turned into a fault table."""


@dataclasses.dataclass(frozen=True)
class Fault:
    unit: str
    id: str
    dtc: str
    severity: str
    minimum: str
    configurable: bool
    requirement: str
    description: str


@dataclasses.dataclass(frozen=True)
class Outputs:
    dtc_assignments: str
    fault_table: str
    configuration: str


def _attribute(element, name, fault_id):
    value = element.get(name)
    if value is None:
        raise GeneratorError(f"{fault_id}: missing attribute '{name}'")
    return value


def _severity(value, fault_id, attribute):
    if value not in _SEVERITIES:
        raise GeneratorError(f"{fault_id}: {attribute} '{value}' is not one of {', '.join(_SEVERITIES)}")
    return value


def parse(text):
    """Reads and checks the faults XML; returns the faults in the order of the file."""
    try:
        root = ElementTree.fromstring(text)
    except ElementTree.ParseError as error:
        raise GeneratorError(f"not well-formed XML: {error}") from error
    if root.tag != "faults":
        raise GeneratorError(f"the root element is <{root.tag}>, not <faults>")
    if root.get("version") != _FORMAT_VERSION:
        raise GeneratorError(f"<faults version> is '{root.get('version')}', not '{_FORMAT_VERSION}'")

    faults = []
    for unit in root:
        if unit.tag != "unit" or not unit.get("name"):
            raise GeneratorError(f"<{unit.tag}> where a <unit name=...> was expected")
        for element in unit:
            if element.tag != "fault":
                raise GeneratorError(f"<{element.tag}> in unit {unit.get('name')}, where a <fault> was expected")
            fault_id = element.get("id", "?")
            if not _ID.fullmatch(fault_id):
                raise GeneratorError(f"{fault_id}: the id is not a C++ constant name like kBrakesSilent")
            dtc = _attribute(element, "dtc", fault_id)
            if not _DTC.fullmatch(dtc):
                raise GeneratorError(f"{fault_id}: '{dtc}' is not a DTC like P0217")
            severity = _severity(_attribute(element, "severity", fault_id), fault_id, "severity")
            minimum = _severity(element.get("minimum", "Info"), fault_id, "minimum")
            if _SEVERITIES.index(severity) < _SEVERITIES.index(minimum):
                raise GeneratorError(f"{fault_id}: the severity {severity} is below its minimum {minimum}")
            configurable = element.get("configurable", "true")
            if configurable not in ("true", "false"):
                raise GeneratorError(f"{fault_id}: configurable is '{configurable}', not true or false")
            requirement = _attribute(element, "requirement", fault_id)
            if not _REQUIREMENT.fullmatch(requirement):
                raise GeneratorError(f"{fault_id}: '{requirement}' is not a requirement like SW_BRK_003")
            description = " ".join((element.text or "").split())
            if not description:
                raise GeneratorError(f"{fault_id}: no description")
            if '"' in description or "\\" in description:
                raise GeneratorError(f"{fault_id}: the description has a quote or a backslash")
            faults.append(Fault(unit.get("name"), fault_id, dtc, severity, minimum, configurable == "true",
                                requirement, description))

    for key, name in (("id", "id"), ("dtc", "DTC")):
        seen = set()
        for fault in faults:
            value = getattr(fault, key)
            if value in seen:
                raise GeneratorError(f"the {name} {value} is used twice")
            seen.add(value)
    configurable = [fault for fault in faults if fault.configurable]
    if not configurable:
        raise GeneratorError("no configurable fault")
    if len(configurable) > _MAX_FAULTS:
        raise GeneratorError(f"{len(configurable)} configurable faults; the central computer takes at most {_MAX_FAULTS}")
    return faults


def _make_dtc(dtc):
    return f"makeDtc('{dtc[0]}', 0x{dtc[1:]}U)"


def _check_lines(text, name):
    for number, line in enumerate(text.splitlines(), start=1):
        if len(line) > _MAX_LINE:
            raise GeneratorError(f"{name}:{number} would be longer than {_MAX_LINE} characters; shorten the XML")


def _dtc_assignments(faults, source_name):
    lines = [
        f"// Generated from {source_name} by tools/fault_table_generator. Do not edit by hand.",
        "#pragma once",
        "",
        "#include <array>",
        "",
        '#include "diagnostics/dtc.hpp"',
        "",
        "// The DTC of every fault (SW_DIAG_001). SAE-defined codes where one fits; manufacturer-specific codes",
        "// (first digit 1) for the rest.",
        "namespace cvc::app::dtc {",
        "",
        "using diagnostics::makeDtc;",
        "using diagnostics::TDtcCode;",
    ]
    unit = None
    for fault in faults:
        if fault.unit != unit:
            lines += ["", f"// {fault.unit}."]
            unit = fault.unit
        lines.append(f"inline constexpr TDtcCode {fault.id} = {_make_dtc(fault.dtc)};")
    lines += [
        "",
        "struct SDescription {",
        "    TDtcCode code;",
        "    const char* text;",
        "};",
        "",
        f"inline constexpr std::array<SDescription, {len(faults)}> kDescriptions{{{{",
    ]
    lines += [f'    {{{fault.id}, "{fault.description}"}},' for fault in faults]
    lines += [
        "}};",
        "",
        "// The description of a code, or nullptr for a code not assigned here.",
        "[[nodiscard]]",
        "inline const char* describe(TDtcCode code) noexcept {",
        "    for (const SDescription& description : kDescriptions) {",
        "        if (description.code == code) {",
        "            return description.text;",
        "        }",
        "    }",
        "    return nullptr;",
        "}",
        "",
        "}  // namespace cvc::app::dtc",
        "",
    ]
    return "\n".join(lines)


def _fault_table(faults, source_name):
    configurable = [fault for fault in faults if fault.configurable]
    fixed = [fault for fault in faults if not fault.configurable]
    lines = [
        f"// Generated from {source_name} by tools/fault_table_generator. Do not edit by hand.",
        "#pragma once",
        "",
        "#include <array>",
        "",
        '#include "app/dtc_assignments.hpp"',
        '#include "diagnostics/fault_configuration.hpp"',
        '#include "faults/fault_severity.hpp"',
        "",
        "// The configurable faults of the central computer, by DTC: the severity each has without a fault",
        "// configuration file, and the lowest severity a file may give it (ADR 0023). The defaults are the severities",
        "// the requirements of each manager state.",
        "namespace cvc::app {",
        "",
        f"inline constexpr std::array<diagnostics::SFaultDefinition, {len(configurable)}> kFaultDefinitions{{{{",
    ]
    unit = None
    for fault in configurable:
        if fault.unit != unit:
            lines.append(f"    // {fault.unit}.")
            unit = fault.unit
        lines.append(f"    // {fault.dtc} {fault.description}. {fault.requirement}")
        lines.append(
            f"    {{dtc::{fault.id}, faults::EFaultSeverity::k{fault.severity}, faults::EFaultSeverity::k{fault.minimum}}},"
        )
    lines += ["}};", ""]
    for fault in fixed:
        lines.append(f"// {fault.dtc} {fault.description}: not in the configuration file. {fault.requirement}")
        name = f"k{fault.id[1:]}Severity"
        lines.append(f"inline constexpr faults::EFaultSeverity {name} = faults::EFaultSeverity::k{fault.severity};")
        lines.append("")
    lines += ["}  // namespace cvc::app", ""]
    return "\n".join(lines)


def _configuration(faults, source_name):
    lines = [
        "CVC-FAULTS 1",
        f"# Generated from {source_name}: the default severities (ADR 0023).",
        "# One line per configurable fault: <DTC> <severity>, severity Info, Warning, Degraded or Critical.",
        "# After any change, the END line needs the new CRC-32 of everything above it: scripts/update_checksum.py.",
    ]
    for fault in faults:
        if not fault.configurable:
            continue
        at_least = f" (at least {fault.minimum})" if fault.minimum != "Info" else ""
        lines.append(f"# {fault.description}{at_least}")
        lines.append(f"{fault.dtc} {fault.severity}")
    content = "\n".join(lines) + "\n"
    return f"{content}END {zlib.crc32(content.encode('ascii')) & 0xFFFFFFFF:08x}\n"


def generate_from_text(text, source_name):
    """The three outputs for the faults XML text; source_name is the path written in their first line."""
    faults = parse(text)
    outputs = Outputs(_dtc_assignments(faults, source_name), _fault_table(faults, source_name),
                      _configuration(faults, source_name))
    _check_lines(outputs.dtc_assignments, "dtc_assignments.hpp")
    _check_lines(outputs.fault_table, "fault_table.hpp")
    try:
        outputs.configuration.encode("ascii")
    except UnicodeEncodeError as error:
        raise GeneratorError("the configuration file must be ASCII; a description is not") from error
    return outputs


def generate(path, source_name):
    """The three outputs for the faults XML file at path."""
    return generate_from_text(pathlib.Path(path).read_text(encoding="utf-8"), source_name)
