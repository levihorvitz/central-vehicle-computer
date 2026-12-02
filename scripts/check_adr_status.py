#!/usr/bin/env python3
"""Checks the status of every ADR in docs/adr.

Fails if an ADR is still Proposed, has no valid status, or has a status that differs from the index
in docs/adr/README.md. Main holds only decided ADRs: an ADR becomes Accepted when its pull request
is merged (docs/adr/README.md).

Usage: scripts/check_adr_status.py
"""

import pathlib
import re
import sys

ADR_DIR = pathlib.Path(__file__).resolve().parent.parent / "docs" / "adr"
STATUS_LINE = re.compile(r"^- \*\*Status:\*\* (.+)$", re.MULTILINE)
VALID_STATUS = re.compile(r"^(Accepted|Superseded by \d{4})$")
INDEX_ROW = re.compile(r"^\| \[(\d{4})\]\([^)]*\) \| .* \| (.+?) \|$", re.MULTILINE)


def main() -> int:
    errors = []
    index = dict(INDEX_ROW.findall((ADR_DIR / "README.md").read_text(encoding="utf-8")))

    adrs = sorted(ADR_DIR.glob("[0-9][0-9][0-9][0-9]-*.md"))
    for path in adrs:
        number = path.name[:4]
        # The first status line is the ADR's own; the body may contain other lines that look alike.
        match = STATUS_LINE.search(path.read_text(encoding="utf-8"))
        if match is None:
            errors.append(f"{path.name}: no '- **Status:**' line")
            continue
        status = match.group(1).strip()
        if status == "Proposed":
            errors.append(f"{path.name}: still Proposed; accept it in its pull request before merging")
        elif not VALID_STATUS.match(status):
            errors.append(f"{path.name}: unknown status '{status}'")
        if number not in index:
            errors.append(f"{path.name}: missing from the index in docs/adr/README.md")
        elif index[number] != status:
            errors.append(f"{path.name}: status '{status}', but the index says '{index[number]}'")

    numbers = {path.name[:4] for path in adrs}
    errors += [f"docs/adr/README.md: index lists ADR {number}, which has no file" for number in index
               if number not in numbers]

    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    if errors:
        return 1
    print(f"{len(adrs)} ADRs checked: all decided and matching the index")
    return 0


if __name__ == "__main__":
    sys.exit(main())
