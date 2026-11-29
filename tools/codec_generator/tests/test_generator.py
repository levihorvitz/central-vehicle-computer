"""Tests of the message codec generator."""

import pathlib
import tempfile
import types
import unittest
from unittest import mock

from codec_generator import __main__ as command_line
from codec_generator.generator import GeneratorError, generate, generate_from_database

TESTS_DIR = pathlib.Path(__file__).resolve().parent
GOLDEN_DIR = TESTS_DIR / "golden"


def _signal(name, start, length, **overrides):
    attributes = dict(
        name=name,
        start=start,
        length=length,
        byte_order="little_endian",
        is_signed=False,
        is_float=False,
        scale=1,
        offset=0,
        minimum=0,
        maximum=(1 << length) - 1,
        unit=None,
        choices=None,
    )
    attributes.update(overrides)
    return types.SimpleNamespace(**attributes)


def _database(signals=None, alive_counter_start=48, **message_overrides):
    """A database with one valid message, in the shape cantools returns, with the given changes."""
    if signals is None:
        signals = [_signal("Pressure", 8, 12, scale=0.1, maximum=250, unit="bar")]
    e2e = [_signal("AliveCounter", alive_counter_start, 4), _signal("Crc", 56, 8)]
    attributes = dict(name="TEST_MESSAGE", frame_id=0x123, length=8, is_extended_frame=False, signals=signals + e2e)
    attributes.update(message_overrides)
    message = types.SimpleNamespace(**attributes)
    message.is_multiplexed = message_overrides.get("is_multiplexed", lambda: False)
    return types.SimpleNamespace(messages=[message])


class GoldenOutputTest(unittest.TestCase):
    maxDiff = None

    # TOOL_CODEGEN_002, TOOL_CODEGEN_003, TOOL_CODEGEN_004, TOOL_CODEGEN_005
    def test_brake_status_matches_the_reference_codec(self) -> None:
        codec = generate(TESTS_DIR / "brake_status.dbc", "tools/codec_generator/tests/brake_status.dbc")
        self.assertEqual(codec.header, (GOLDEN_DIR / "message_codec.hpp").read_text(encoding="utf-8"))
        self.assertEqual(codec.source, (GOLDEN_DIR / "message_codec.cpp").read_text(encoding="utf-8"))

    # TOOL_CODEGEN_011
    def test_produces_the_same_output_on_every_run(self) -> None:
        first = generate(TESTS_DIR / "brake_status.dbc", "brake_status.dbc")
        second = generate(TESTS_DIR / "brake_status.dbc", "brake_status.dbc")
        self.assertEqual(first, second)


class UnsupportedFeatureTest(unittest.TestCase):
    def assert_stops(self, database, *fragments: str) -> None:
        with self.assertRaises(GeneratorError) as raised:
            generate_from_database(database, "test.dbc")
        for fragment in fragments:
            self.assertIn(fragment, str(raised.exception))

    def test_accepts_the_valid_test_database(self) -> None:
        generate_from_database(_database(), "test.dbc")

    # TOOL_CODEGEN_007
    def test_stops_on_an_extended_identifier(self) -> None:
        self.assert_stops(_database(is_extended_frame=True, frame_id=0x12345), "TEST_MESSAGE", "11-bit")

    # TOOL_CODEGEN_007
    def test_stops_on_a_message_that_is_not_8_bytes(self) -> None:
        self.assert_stops(_database(length=4), "TEST_MESSAGE", "8-byte")

    # TOOL_CODEGEN_007
    def test_stops_on_a_multiplexed_message(self) -> None:
        self.assert_stops(_database(is_multiplexed=lambda: True), "TEST_MESSAGE", "multiplexed")

    # TOOL_CODEGEN_007
    def test_stops_on_a_big_endian_signal(self) -> None:
        signals = [_signal("Pressure", 8, 12, byte_order="big_endian")]
        self.assert_stops(_database(signals), "TEST_MESSAGE.Pressure", "little-endian")

    # TOOL_CODEGEN_007
    def test_stops_on_a_signed_signal(self) -> None:
        self.assert_stops(_database([_signal("Pressure", 8, 12, is_signed=True)]), "TEST_MESSAGE.Pressure", "unsigned")

    # TOOL_CODEGEN_007
    def test_stops_on_a_floating_point_signal(self) -> None:
        self.assert_stops(_database([_signal("Pressure", 8, 32, is_float=True)]), "TEST_MESSAGE.Pressure", "unsigned")

    # TOOL_CODEGEN_008
    def test_stops_when_the_alive_counter_is_misplaced(self) -> None:
        self.assert_stops(_database(alive_counter_start=40), "TEST_MESSAGE", "AliveCounter", "ADR 0007")

    # TOOL_CODEGEN_008
    def test_stops_when_the_crc_is_missing(self) -> None:
        database = _database()
        message = database.messages[0]
        message.signals = [signal for signal in message.signals if signal.name != "Crc"]
        self.assert_stops(database, "TEST_MESSAGE", "Crc", "ADR 0007")

    # TOOL_CODEGEN_009
    def test_stops_when_a_limit_is_not_a_whole_raw_value(self) -> None:
        signals = [_signal("Pressure", 8, 12, scale=0.1, maximum=250.05, unit="bar")]
        self.assert_stops(_database(signals), "TEST_MESSAGE.Pressure", "whole raw value")

    # TOOL_CODEGEN_005
    def test_stops_on_a_unit_that_cannot_be_part_of_a_name(self) -> None:
        signals = [_signal("Pressure", 8, 12, scale=0.1, maximum=250, unit="%")]
        self.assert_stops(_database(signals), "TEST_MESSAGE.Pressure", "unit")

    # TOOL_CODEGEN_004
    def test_stops_on_a_value_table_with_a_gap(self) -> None:
        signals = [_signal("Mode", 0, 2, maximum=2, choices={0: "Off", 2: "On"})]
        self.assert_stops(_database(signals), "TEST_MESSAGE.Mode", "value table")


class CommandLineTest(unittest.TestCase):
    # TOOL_CODEGEN_010
    def test_writes_nothing_and_fails_when_the_generator_stops(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            with (
                mock.patch.object(command_line, "_REPO_ROOT", root),
                mock.patch.object(command_line, "generate", side_effect=GeneratorError("broken")),
                mock.patch("sys.stderr"),
            ):
                self.assertEqual(command_line.main(), 1)
            self.assertEqual(list(root.rglob("*")), [])


if __name__ == "__main__":
    unittest.main()
