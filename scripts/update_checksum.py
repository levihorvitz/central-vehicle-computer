#!/usr/bin/env python3
"""Rewrites the END line of a central computer text file after it was edited by hand.

The fault configuration (ADR 0023) and the stored DTCs (ADR 0013) end with "END <crc>": the CRC-32 of
everything before that line, in 8 lowercase hex digits. Without the right CRC the central computer rejects
the file.

Usage: scripts/update_checksum.py <file>
"""

import pathlib
import sys
import zlib


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    path = pathlib.Path(sys.argv[1])
    lines = path.read_bytes().decode("ascii").splitlines(keepends=True)
    if lines and lines[-1].startswith("END "):
        lines.pop()
    content = "".join(lines)
    if content and not content.endswith("\n"):
        content += "\n"
    crc = zlib.crc32(content.encode("ascii")) & 0xFFFFFFFF
    path.write_bytes(f"{content}END {crc:08x}\n".encode("ascii"))
    print(f"{path}: END {crc:08x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
