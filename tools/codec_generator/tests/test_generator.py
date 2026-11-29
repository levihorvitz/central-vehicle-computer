"""Tests of the message codec generator."""

import pathlib
import unittest

from codec_generator.generator import generate

TESTS_DIR = pathlib.Path(__file__).resolve().parent
GOLDEN_DIR = TESTS_DIR / "golden"


class GoldenOutputTest(unittest.TestCase):
    maxDiff = None

    def test_brake_status_matches_the_reference_codec(self) -> None:
        codec = generate(TESTS_DIR / "brake_status.dbc", "tools/codec_generator/tests/brake_status.dbc")
        self.assertEqual(codec.header, (GOLDEN_DIR / "message_codec.hpp").read_text(encoding="utf-8"))
        self.assertEqual(codec.source, (GOLDEN_DIR / "message_codec.cpp").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
