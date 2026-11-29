"""Writes the message codec generated from the DBC. Run from anywhere: PYTHONPATH=tools python -m codec_generator"""

import pathlib
import sys

from codec_generator.generator import GeneratorError, generate

_REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
_DBC = "icd/central_vehicle_computer.dbc"
_HEADER = "include/comm/message_codec.hpp"
_SOURCE = "src/comm/message_codec.cpp"


def main() -> int:
    try:
        codec = generate(_REPO_ROOT / _DBC, _DBC)
    except GeneratorError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    (_REPO_ROOT / _HEADER).write_text(codec.header, encoding="utf-8", newline="\n")
    (_REPO_ROOT / _SOURCE).write_text(codec.source, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
