"""Generates the C++ message codec from a DBC file."""

import dataclasses
import pathlib
import re

import cantools

_E2E_SIGNALS = ("AliveCounter", "Crc")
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

constexpr SSignalLayout kAliveCounter{48U, 0xFU};
constexpr SSignalLayout kCrc{56U, 0xFFU};
constexpr std::uint64_t kE2eBits = placedMask(kAliveCounter) | placedMask(kCrc);
"""

_LRINT_COMMENT = "// std::lrint rounds halfway values to even in the default rounding mode, as cantools does."


class GeneratorError(Exception):
    """The DBC uses a feature the generator does not support."""


@dataclasses.dataclass(frozen=True)
class GeneratedCodec:
    header: str
    source: str


@dataclasses.dataclass(frozen=True)
class _Signal:
    name: str
    field: str
    start_bit: int
    mask: int
    is_bool: bool
    scale: float
    minimum: float
    maximum: float
    raw_max: int


@dataclasses.dataclass(frozen=True)
class _Message:
    struct: str
    frame_id: int
    signals: tuple[_Signal, ...]


def generate(dbc_path: pathlib.Path, source_name: str) -> GeneratedCodec:
    """Returns the codec for the DBC at dbc_path. source_name is the DBC path written in the generated comment."""
    database = cantools.database.load_file(str(dbc_path))
    messages = [_message(message) for message in database.messages]
    comment = f"// Generated from {source_name}. Do not edit by hand.\n"
    return GeneratedCodec(header=comment + _header(messages), source=comment + _source(messages))


def _message(message) -> _Message:
    signals = tuple(_signal(message.name, signal) for signal in message.signals if signal.name not in _E2E_SIGNALS)
    struct = "S" + "".join(word.capitalize() for word in message.name.split("_"))
    return _Message(struct=struct, frame_id=message.frame_id, signals=signals)


def _signal(message_name: str, signal) -> _Signal:
    where = f"{message_name}.{signal.name}"
    if signal.choices:
        raise GeneratorError(f"{where}: value tables are not supported yet")
    if signal.offset != 0:
        raise GeneratorError(f"{where}: an offset is not supported yet")

    full_raw_max = (1 << signal.length) - 1
    raw_min = _whole_raw(where, signal.minimum, signal.scale)
    raw_max = _whole_raw(where, signal.maximum, signal.scale)
    is_bool = signal.length == 1
    if raw_min != 0:
        raise GeneratorError(f"{where}: a minimum above the lowest raw value is not supported yet")
    if not is_bool and raw_max == full_raw_max:
        raise GeneratorError(f"{where}: a signal without an invalid raw range is not supported yet")

    unit = signal.unit or ""
    if unit and not _UNIT.fullmatch(unit):
        raise GeneratorError(f"{where}: the unit {unit!r} cannot be part of a C++ identifier")
    field = signal.name[0].lower() + signal.name[1:] + unit[:1].upper() + unit[1:]
    return _Signal(
        name=signal.name,
        field=field,
        start_bit=signal.start,
        mask=full_raw_max,
        is_bool=is_bool,
        scale=float(signal.scale),
        minimum=float(signal.minimum),
        maximum=float(signal.maximum),
        raw_max=raw_max,
    )


def _whole_raw(where: str, physical: float, scale: float) -> int:
    raw = physical / scale
    whole = round(raw)
    if abs(raw - whole) > _WHOLE_RAW_TOLERANCE:
        raise GeneratorError(f"{where}: the limit {physical} does not convert to a whole raw value")
    return whole


def _float_literal(value: float) -> str:
    return repr(float(value)) + "F"


def _variable(signal: _Signal) -> str:
    return signal.name[0].lower() + signal.name[1:]


def _header(messages: list[_Message]) -> str:
    blocks = [_HEADER_START] + [_declarations(message) for message in messages]
    return "\n".join(blocks) + "\n}  // namespace cvc::comm\n"


def _declarations(message: _Message) -> str:
    fields = [f"{_INDENT}static constexpr TMessageId kId = 0x{message.frame_id:X}U;"]
    for signal in message.signals:
        field_type = "bool" if signal.is_bool else "std::optional<float>"
        fields.append(f"{_INDENT}{field_type} {signal.field}{{}};")
    lines = [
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
    for signal in message.signals:
        if signal.is_bool:
            continue
        lines += [
            f"constexpr float k{signal.name}Scale = {_float_literal(signal.scale)};",
            f"constexpr float k{signal.name}Min = {_float_literal(signal.minimum)};",
            f"constexpr float k{signal.name}Max = {_float_literal(signal.maximum)};",
            f"constexpr std::uint64_t k{signal.name}RawMax = {signal.raw_max}U;",
        ]
    return "\n".join(lines) + "\n"


def _functions(message: _Message) -> str:
    return _decode(message) + "\n" + _encode(message)


def _decode(message: _Message) -> str:
    paragraphs = [["const std::uint64_t frame = loadIntel(payload);"]]
    bools = [s for s in message.signals if s.is_bool]
    if bools:
        paragraphs.append([f"message.{s.field} = getRaw(frame, k{s.name}) != 0U;" for s in bools])
    for s in message.signals:
        if s.is_bool:
            continue
        raw = f"{_variable(s)}Raw"
        paragraphs.append(
            [
                f"const std::uint64_t {raw} = getRaw(frame, k{s.name});",
                f"if ({raw} <= k{s.name}RawMax) {{",
                f"{_INDENT}message.{s.field} = static_cast<float>({raw}) * k{s.name}Scale;",
                "} else {",
                f"{_INDENT}message.{s.field} = std::nullopt;",
                "}",
            ]
        )
    return _function(f"void decode(const TPayload& payload, {message.struct}& message) noexcept", paragraphs)


def _encode(message: _Message) -> str:
    paragraphs = []
    for s in message.signals:
        if s.is_bool:
            continue
        in_range = f"{_variable(s)}InRange"
        paragraphs.append(
            [
                f"if (!message.{s.field}.has_value()) {{",
                f"{_INDENT}return EEncodeResult::kInvalidValue;",
                "}",
                f"const float {s.field} = *message.{s.field};",
                f"const bool {in_range} = {s.field} >= k{s.name}Min && {s.field} <= k{s.name}Max;",
                f"if (!{in_range}) {{",
                f"{_INDENT}return EEncodeResult::kInvalidValue;",
                "}",
            ]
        )
    paragraphs.append(["std::uint64_t frame = loadIntel(payload) & kE2eBits;"])

    writes = []
    commented = False
    for s in message.signals:
        if s.is_bool:
            writes.append(f"setRaw(frame, k{s.name}, static_cast<std::uint64_t>(message.{s.field}));")
            continue
        if not commented:
            writes.append(_LRINT_COMMENT)
            commented = True
        writes.append(
            f"setRaw(frame, k{s.name}, static_cast<std::uint64_t>(std::lrint({s.field} / k{s.name}Scale)));"
        )
    paragraphs.append(writes)
    paragraphs.append(["storeIntel(frame, payload);", "return EEncodeResult::kOk;"])
    return _function(
        f"EEncodeResult encode(const {message.struct}& message, TPayload& payload) noexcept", paragraphs
    )


def _function(signature: str, paragraphs: list[list[str]]) -> str:
    body = "\n\n".join("\n".join(_INDENT + line for line in paragraph) for paragraph in paragraphs if paragraph)
    return f"{signature} {{\n{body}\n}}\n"
