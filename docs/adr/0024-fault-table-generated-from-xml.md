# 0024. The fault table, the DTCs and the default fault configuration are generated from one XML file

- **Status:** Proposed
- **Date:** 2026-12-14

## Context

After ADR 0023 every fault was described in three files kept by hand: its DTC and description in `app/dtc_assignments.hpp`, its default and minimum severity in `app/fault_table.hpp`, and its default severity again in `config/faults.cfg`, whose CRC had to be recomputed after every change. A fault added to one and forgotten in another is caught only by a test, after the build. ADR 0023 named a generator as the next step, as the message codec is generated from the DBC (ADR 0011). In AUTOSAR, diagnostic events are configured once and a tool generates the code; in defence systems, BIT definitions are kept in XML.

## Decision

- **One source.** `config/faults.xml` lists every fault, grouped by unit: its C++ constant (`id`), its `dtc`, its default `severity`, its `minimum` (Info if left out), whether it is `configurable`, the `requirement` that states it, and its description.
- **A generator.** `tools/fault_table_generator` (Python, standard library only) checks the XML and writes `include/app/dtc_assignments.hpp`, `include/app/fault_table.hpp` and `config/faults.cfg`, with its CRC. The C++ files start with a "generated, do not edit" comment and pass clang-format as written.
- **Committed and checked.** The generated files are committed, so building needs no Python. CI runs the generator's tests and fails if the committed files differ from its output (`codegen.yml`, renamed "Generated code").
- **What stays by hand.** Which fault of which manager a DTC belongs to (`app/detail/unit_fault_dtcs.cpp`) is wiring, not data; it stays in code until a wiring generator.
- **The field still edits the `.cfg`.** Changing a severity on a delivered system needs no XML and no build (ADR 0023); the XML is the developers' source of the defaults.

## Alternatives considered

- **Keep the three files by hand.** A test catches a mismatch, but only after the build, and the CRC is recomputed by hand.
- **Generate at build time with CMake.** Every build would need Python, and the generated code would not be in review.
- **YAML or JSON.** XML is the format of BIT definitions in the defence industry and of AUTOSAR configuration, and Python reads it with the standard library.
- **Validate with an XML schema (XSD).** The standard library cannot; the generator checks the same rules itself and names the fault at fault.

## Consequences

- Adding a fault is one line in `config/faults.xml`, one run of the generator, and the code that detects it.
- Editing a generated file by hand fails CI.
- `scripts/update_checksum.py` remains for a `.cfg` edited by hand in the field.
