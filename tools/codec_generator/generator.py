"""Generates the C++ message codec from a DBC file."""

import dataclasses
import pathlib


@dataclasses.dataclass(frozen=True)
class GeneratedCodec:
    header: str
    source: str


def generate(dbc_path: pathlib.Path, source_name: str) -> GeneratedCodec:
    """Returns the codec for the DBC at dbc_path. source_name is the DBC path written in the generated comment."""
    return GeneratedCodec(header="", source="")
