"""Writes the fault table, the DTC assignments and the fault configuration file generated from the faults XML.

Run from anywhere: PYTHONPATH=tools python3 -m fault_table_generator
"""

import pathlib
import sys

from fault_table_generator.generator import GeneratorError, generate

_REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
_SOURCE = "config/faults.xml"
_DTC_ASSIGNMENTS = "include/app/dtc_assignments.hpp"
_FAULT_TABLE = "include/app/fault_table.hpp"
_CONFIGURATION = "config/faults.cfg"


def main() -> int:
    try:
        outputs = generate(_REPO_ROOT / _SOURCE, _SOURCE)
    except (GeneratorError, OSError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    (_REPO_ROOT / _DTC_ASSIGNMENTS).write_text(outputs.dtc_assignments, encoding="utf-8", newline="\n")
    (_REPO_ROOT / _FAULT_TABLE).write_text(outputs.fault_table, encoding="utf-8", newline="\n")
    (_REPO_ROOT / _CONFIGURATION).write_text(outputs.configuration, encoding="ascii", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
