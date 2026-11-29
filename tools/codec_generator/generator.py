"""Generates the C++ message codec from a DBC file."""

import dataclasses
import pathlib
import re

import cantools

_E2E_LAYOUT = {"AliveCounter": (48, 4), "Crc": (56, 8)}
_E2E_SIGNALS = tuple(_E2E_LAYOUT)
_MAX_STANDARD_ID = 0x7FF
_PAYLOAD_LENGTH = 8
_UNIT = re.compile(r"[A-Za-z][A-Za-z0-9]*")
_WHOLE_RAW_TOLERANCE = 1e-6
_INDENT = "    "

_HEADER_START = """\
#pragma once

#include <cstdint>
#include <optional>

#include "comm/can_frame.hpp"

namespace cvc::comm {

enum class EEncodeResult : std::uint8_t {
    kOk,
    kInvalidValue,
};
"""

_SOURCE_START = """\
#include "comm/message_codec.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>

namespace cvc::comm {

namespace {

static_assert(std::tuple_size_v<TPayload> == sizeof(std::uint64_t));

struct SSignalLayout {
    std::uint8_t startBit;
    std::uint64_t mask;
};

[[nodiscard]]
constexpr std::uint64_t placedMask(const SSignalLayout& signal) noexcept {
    return signal.mask << signal.startBit;
}

[[nodiscard]]
std::uint64_t loadIntel(const TPayload& payload) noexcept {
    std::uint64_t frame = 0U;
    for (std::size_t i = 0U; i < payload.size(); ++i) {
        frame |= static_cast<std::uint64_t>(payload[i]) << (8U * i);
    }
    return frame;
}

void storeIntel(std::uint64_t frame, TPayload& payload) noexcept {
    for (std::size_t i = 0U; i < payload.size(); ++i) {
        payload[i] = static_cast<std::uint8_t>(frame >> (8U * i));
    }
}

[[nodiscard]]
std::uint64_t getRaw(std::uint64_t frame, const SSignalLayout& signal) noexcept {
    return (frame >> signal.startBit) & signal.mask;
}

void setRaw(std::uint64_t& frame, const SSignalLayout& signal, std::uint64_t raw) noexcept {
    frame |= (raw & signal.mask) << signal.startBit;
}

[[nodiscard]]
float toPhysical(std::uint64_t raw, float scale, float offset) noexcept {
    return static_cast<float>(raw) * scale + offset;
}

[[nodiscard]]
std::uint64_t toRaw(float physical, float scale, float offset) noexcept {
    // std::lrint rounds halfway values to even in the default rounding mode, as cantools does.
    return static_cast<std::uint64_t>(std::lrint((physical - offset) / scale));
}

constexpr SSignalLayout kAliveCounter{48U, 0xFU};
constexpr SSignalLayout kCrc{56U, 0xFFU};
constexpr std::uint64_t kE2eBits = placedMask(kAliveCounter) | placedMask(kCrc);
"""

_MAX_LINE_LENGTH = 120
_MAX_ENUM_LENGTH = 8


class GeneratorError(Exception):
    """The DBC uses a feature the generator does not support, or breaks a rule of the codec."""


@dataclasses.dataclass(frozen=True)
class GeneratedCodec:
    header: str
    source: str


@dataclasses.dataclass(frozen=True)
class _Signal:
    name: str
    field: str
    kind: str  # "bool", "enum" or "float"
    start_bit: int
    mask: int
    optional: bool
    scale: float
    offset: float
    minimum: float
    maximum: float
    raw_max: int
    enumerators: tuple[tuple[str, int], ...]

    @property
    def variable(self) -> str:
        return self.name[0].lower() + self.name[1:]

    @property
    def enum(self) -> str:
        return f"E{self.name}"

    @property
    def value_type(self) -> str:
        return {"bool": "bool", "enum": self.enum, "float": "float"}[self.kind]


@dataclasses.dataclass(frozen=True)
class _Message:
    struct: str
    frame_id: int
    signals: tuple[_Signal, ...]


def generate(dbc_path: pathlib.Path, source_name: str) -> GeneratedCodec:
    """Returns the codec for the DBC at dbc_path. source_name is the DBC path written in the generated comment."""
    return generate_from_database(cantools.database.load_file(str(dbc_path)), source_name)


def generate_from_database(database, source_name: str) -> GeneratedCodec:
    """Returns the codec for a database loaded by cantools."""
    messages = [_message(message) for message in database.messages]
    comment = f"// Generated from {source_name}. Do not edit by hand.\n"
    codec = GeneratedCodec(header=comment + _header(messages), source=comment + _source(messages))
    for text in (codec.header, codec.source):
        for line in text.splitlines():
            if len(line) > _MAX_LINE_LENGTH:
                raise GeneratorError(f"generated line longer than {_MAX_LINE_LENGTH} characters: {line.strip()}")
    return codec


def _message(message) -> _Message:
    if message.is_extended_frame or message.frame_id > _MAX_STANDARD_ID:
        raise GeneratorError(f"{message.name}: only 11-bit identifiers are supported")
    if message.length != _PAYLOAD_LENGTH:
        raise GeneratorError(f"{message.name}: only {_PAYLOAD_LENGTH}-byte messages are supported")
    if message.is_multiplexed():
        raise GeneratorError(f"{message.name}: multiplexed messages are not supported")
    _check_e2e(message)
    signals = tuple(_signal(message.name, signal) for signal in message.signals if signal.name not in _E2E_SIGNALS)
    struct = "S" + "".join(word.capitalize() for word in message.name.split("_"))
    return _Message(struct=struct, frame_id=message.frame_id, signals=signals)


def _check_e2e(message) -> None:
    signals = {signal.name: signal for signal in message.signals}
    for name, (start, length) in _E2E_LAYOUT.items():
        signal = signals.get(name)
        if signal is None or signal.start != start or signal.length != length:
            raise GeneratorError(
                f"{message.name}: {name} must be at start bit {start} with length {length} (ADR 0007)"
            )


def _signal(message_name: str, signal) -> _Signal:
    where = f"{message_name}.{signal.name}"
    if signal.byte_order != "little_endian":
        raise GeneratorError(f"{where}: only little-endian (Intel) signals are supported")
    if signal.is_signed or signal.is_float:
        raise GeneratorError(f"{where}: only unsigned integer signals are supported")
    scale = float(signal.scale)
    offset = float(signal.offset)
    full_raw_max = (1 << signal.length) - 1
    raw_min = _whole_raw(where, signal.minimum, scale, offset)
    raw_max = _whole_raw(where, signal.maximum, scale, offset)
    if raw_min != 0:
        raise GeneratorError(f"{where}: a minimum above the lowest raw value is not supported yet")

    enumerators: tuple[tuple[str, int], ...] = ()
    if signal.choices:
        kind = "enum"
        enumerators = _enumerators(where, signal, raw_max)
    elif signal.length == 1:
        kind = "bool"
    else:
        kind = "float"
    if kind != "float" and (scale != 1.0 or offset != 0.0):
        raise GeneratorError(f"{where}: a {kind} signal must have scale 1 and offset 0")

    unit = signal.unit or ""
    if unit and not _UNIT.fullmatch(unit):
        raise GeneratorError(f"{where}: the unit {unit!r} cannot be part of a C++ identifier")
    field = signal.name[0].lower() + signal.name[1:] + unit[:1].upper() + unit[1:]
    return _Signal(
        name=signal.name,
        field=field,
        kind=kind,
        start_bit=signal.start,
        mask=full_raw_max,
        optional=kind != "bool" and raw_max < full_raw_max,
        scale=scale,
        offset=offset,
        minimum=float(signal.minimum),
        maximum=float(signal.maximum),
        raw_max=raw_max,
        enumerators=enumerators,
    )


def _enumerators(where: str, signal, raw_max: int) -> tuple[tuple[str, int], ...]:
    if signal.length > _MAX_ENUM_LENGTH:
        raise GeneratorError(f"{where}: a signal with a value table can be at most {_MAX_ENUM_LENGTH} bits long")
    if sorted(signal.choices) != list(range(raw_max + 1)):
        raise GeneratorError(f"{where}: the value table must name every raw value from 0 to {raw_max}")
    enumerators = []
    for value in sorted(signal.choices):
        words = re.split(r"[^A-Za-z0-9]+", str(signal.choices[value]))
        name = "".join(word.capitalize() if word.isupper() else word[:1].upper() + word[1:] for word in words)
        if not name or not name[0].isalpha():
            raise GeneratorError(f"{where}: the value name {str(signal.choices[value])!r} is not a valid C++ name")
        enumerators.append((f"k{name}", value))
    return tuple(enumerators)


def _whole_raw(where: str, physical: float, scale: float, offset: float) -> int:
    raw = (physical - offset) / scale
    whole = round(raw)
    if abs(raw - whole) > _WHOLE_RAW_TOLERANCE:
        raise GeneratorError(f"{where}: the limit {physical} does not convert to a whole raw value")
    return whole


def _float_literal(value: float) -> str:
    return repr(float(value)) + "F"


def _header(messages: list[_Message]) -> str:
    blocks = [_HEADER_START] + [_declarations(message) for message in messages]
    return "\n".join(blocks) + "\n}  // namespace cvc::comm\n"


def _declarations(message: _Message) -> str:
    lines = []
    for signal in message.signals:
        if signal.kind == "enum":
            lines += [f"enum class {signal.enum} : std::uint8_t {{"]
            lines += [f"{_INDENT}{name} = {value}U," for name, value in signal.enumerators]
            lines += ["};", ""]
    fields = [f"{_INDENT}static constexpr TMessageId kId = 0x{message.frame_id:X}U;"]
    for signal in message.signals:
        field_type = f"std::optional<{signal.value_type}>" if signal.optional else signal.value_type
        fields.append(f"{_INDENT}{field_type} {signal.field}{{}};")
    lines += [
        "// [SW_CODEC_001] [SW_CODEC_006]",
        f"struct {message.struct} {{",
        *fields,
        "};",
        "",
        "// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]",
        f"void decode(const TPayload& payload, {message.struct}& message) noexcept;",
        "",
        "// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]",
        "[[nodiscard]]",
        f"EEncodeResult encode(const {message.struct}& message, TPayload& payload) noexcept;",
    ]
    return "\n".join(lines) + "\n"


def _source(messages: list[_Message]) -> str:
    constants = [_constants(message) for message in messages]
    functions = [_functions(message) for message in messages]
    return (
        "\n".join([_SOURCE_START, *constants])
        + "\n}  // namespace\n\n"
        + "\n".join(functions)
        + "\n}  // namespace cvc::comm\n"
    )


def _constants(message: _Message) -> str:
    lines = [f"constexpr SSignalLayout k{s.name}{{{s.start_bit}U, 0x{s.mask:X}U}};" for s in message.signals]
    for s in message.signals:
        if s.kind == "float":
            lines += [
                f"constexpr float k{s.name}Scale = {_float_literal(s.scale)};",
                f"constexpr float k{s.name}Offset = {_float_literal(s.offset)};",
                f"constexpr float k{s.name}Min = {_float_literal(s.minimum)};",
                f"constexpr float k{s.name}Max = {_float_literal(s.maximum)};",
            ]
        if s.optional or s.kind == "enum":
            lines.append(f"constexpr std::uint64_t k{s.name}RawMax = {s.raw_max}U;")
    return "\n".join(lines) + "\n"


def _functions(message: _Message) -> str:
    return _decode(message) + "\n" + _encode(message)


def _physical(s: _Signal, raw: str) -> str:
    if s.kind == "bool":
        return f"{raw} != 0U"
    if s.kind == "enum":
        return f"static_cast<{s.enum}>({raw})"
    return f"toPhysical({raw}, k{s.name}Scale, k{s.name}Offset)"


def _decode(message: _Message) -> str:
    paragraphs = [["const std::uint64_t frame = loadIntel(payload);"]]
    direct = [s for s in message.signals if not s.optional]
    if direct:
        paragraphs.append([f"message.{s.field} = {_physical(s, f'getRaw(frame, k{s.name})')};" for s in direct])
    for s in message.signals:
        if not s.optional:
            continue
        raw = f"{s.variable}Raw"
        paragraphs.append(
            [
                f"const std::uint64_t {raw} = getRaw(frame, k{s.name});",
                f"if ({raw} <= k{s.name}RawMax) {{",
                f"{_INDENT}message.{s.field} = {_physical(s, raw)};",
                "} else {",
                f"{_INDENT}message.{s.field} = std::nullopt;",
                "}",
            ]
        )
    return _function(f"void decode(const TPayload& payload, {message.struct}& message) noexcept", paragraphs)


def _check(s: _Signal) -> list[str]:
    reject = [f"{_INDENT}return EEncodeResult::kInvalidValue;", "}"]
    lines = []
    if s.optional:
        lines += [f"if (!message.{s.field}.has_value()) {{", *reject]
    value = f"*message.{s.field}" if s.optional else f"message.{s.field}"
    if s.kind == "enum":
        raw = f"{s.variable}Raw"
        lines += [
            f"const std::uint64_t {raw} = static_cast<std::uint64_t>({value});",
            f"if ({raw} > k{s.name}RawMax) {{",
            *reject,
        ]
    else:
        in_range = f"{s.variable}InRange"
        lines += [
            f"const float {s.field} = {value};",
            f"const bool {in_range} = {s.field} >= k{s.name}Min && {s.field} <= k{s.name}Max;",
            f"if (!{in_range}) {{",
            *reject,
        ]
    return lines


def _raw(s: _Signal) -> str:
    if s.kind == "bool":
        return f"static_cast<std::uint64_t>(message.{s.field})"
    if s.kind == "enum":
        return f"{s.variable}Raw"
    return f"toRaw({s.field}, k{s.name}Scale, k{s.name}Offset)"


def _encode(message: _Message) -> str:
    paragraphs = [_check(s) for s in message.signals if s.kind != "bool"]
    paragraphs.append(["std::uint64_t frame = loadIntel(payload) & kE2eBits;"])
    paragraphs.append([f"setRaw(frame, k{s.name}, {_raw(s)});" for s in message.signals])
    paragraphs.append(["storeIntel(frame, payload);", "return EEncodeResult::kOk;"])
    return _function(
        f"EEncodeResult encode(const {message.struct}& message, TPayload& payload) noexcept", paragraphs
    )


def _function(signature: str, paragraphs: list[list[str]]) -> str:
    body = "\n\n".join("\n".join(_INDENT + line for line in paragraph) for paragraph in paragraphs if paragraph)
    return f"{signature} {{\n{body}\n}}\n"
