"""Tests of the fault table generator."""

import pathlib
import tempfile
import unittest
import zlib
from unittest import mock

from fault_table_generator import __main__ as command_line
from fault_table_generator.generator import GeneratorError, generate, generate_from_text

REPO_ROOT = pathlib.Path(__file__).resolve().parents[3]


def _xml(faults, unit="Brakes", version="1"):
    """A faults XML with one unit holding the given <fault> elements."""
    return f'<faults version="{version}"><unit name="{unit}">{faults}</unit></faults>'


_SILENT = ('<fault id="kBrakesSilent" dtc="U0121" severity="Critical" minimum="Critical" '
           'requirement="SW_BRK_003">Lost communication with ABS control module</fault>')
_ABS = '<fault id="kAbsFault" dtc="C1001" severity="Degraded" requirement="SW_BRK_004">ABS fault reported</fault>'
_FIXED = ('<fault id="kInvalidConfiguration" dtc="P0602" severity="Warning" configurable="false" '
          'requirement="SW_HLT_007">Control module programming error</fault>')


class OutputTest(unittest.TestCase):
    """TOOL_FAULTGEN_002, TOOL_FAULTGEN_003"""

    def setUp(self):
        self.outputs = generate_from_text(_xml(_SILENT + _ABS + _FIXED), "config/test.xml")

    def test_every_output_names_its_source(self):
        for text in (self.outputs.dtc_assignments, self.outputs.fault_table):
            self.assertTrue(text.startswith("// Generated from config/test.xml by tools/fault_table_generator. "
                                            "Do not edit by hand.\n"))
        self.assertIn("# Generated from config/test.xml", self.outputs.configuration)

    def test_every_fault_has_a_dtc_and_a_description(self):
        text = self.outputs.dtc_assignments
        self.assertIn("inline constexpr TDtcCode kBrakesSilent = makeDtc('U', 0x0121U);", text)
        self.assertIn("inline constexpr TDtcCode kInvalidConfiguration = makeDtc('P', 0x0602U);", text)
        self.assertIn("std::array<SDescription, 3> kDescriptions", text)
        self.assertIn('{kAbsFault, "ABS fault reported"},', text)
        self.assertIn("inline const char* describe(TDtcCode code) noexcept", text)

    def test_the_table_holds_the_configurable_faults_with_default_and_minimum(self):
        text = self.outputs.fault_table
        self.assertIn("std::array<diagnostics::SFaultDefinition, 2> kFaultDefinitions", text)
        self.assertIn("{dtc::kBrakesSilent, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},",
                      text)
        self.assertIn("{dtc::kAbsFault, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},", text)
        self.assertNotIn("{dtc::kInvalidConfiguration", text)

    def test_a_fault_that_is_not_configurable_gets_a_constant(self):
        self.assertIn("inline constexpr faults::EFaultSeverity kInvalidConfigurationSeverity = "
                      "faults::EFaultSeverity::kWarning;", self.outputs.fault_table)

    def test_the_configuration_lists_the_configurable_faults_with_their_checksum(self):
        text = self.outputs.configuration
        self.assertTrue(text.startswith("CVC-FAULTS 1\n"))
        self.assertIn("\n# Lost communication with ABS control module (at least Critical)\nU0121 Critical\n", text)
        self.assertIn("\nC1001 Degraded\n", text)
        self.assertNotIn("P0602", text)
        content, end_line = text[: text.rindex("END ")], text[text.rindex("END "):]
        self.assertEqual(end_line, f"END {zlib.crc32(content.encode('ascii')):08x}\n")

    def test_the_faults_keep_the_order_of_the_file(self):
        text = self.outputs.fault_table
        self.assertLess(text.index("dtc::kBrakesSilent"), text.index("dtc::kAbsFault"))


class CheckTest(unittest.TestCase):
    """TOOL_FAULTGEN_004"""

    def assert_rejected(self, text, message):
        with self.assertRaises(GeneratorError) as raised:
            generate_from_text(text, "test.xml")
        self.assertIn(message, str(raised.exception))

    def test_not_xml(self):
        self.assert_rejected("<faults", "not well-formed")

    def test_wrong_version(self):
        self.assert_rejected(_xml(_SILENT, version="2"), "version")

    def test_dtc_used_twice(self):
        self.assert_rejected(_xml(_SILENT + _SILENT.replace("kBrakesSilent", "kOther")), "DTC U0121 is used twice")

    def test_id_used_twice(self):
        self.assert_rejected(_xml(_SILENT + _ABS.replace("kAbsFault", "kBrakesSilent")), "id kBrakesSilent")

    def test_not_a_dtc(self):
        self.assert_rejected(_xml(_ABS.replace("C1001", "X1001")), "is not a DTC")

    def test_unknown_severity(self):
        self.assert_rejected(_xml(_ABS.replace('"Degraded"', '"Severe"')), "severity 'Severe'")

    def test_default_below_its_minimum(self):
        self.assert_rejected(_xml(_SILENT.replace('severity="Critical"', 'severity="Warning"')), "below its minimum")

    def test_missing_requirement(self):
        self.assert_rejected(_xml(_ABS.replace(' requirement="SW_BRK_004"', "")), "missing attribute 'requirement'")

    def test_missing_description(self):
        self.assert_rejected(_xml(_ABS.replace("ABS fault reported", "")), "no description")

    def test_quote_in_description(self):
        self.assert_rejected(_xml(_ABS.replace("ABS fault reported", "ABS &quot;fault&quot;")), "quote")

    def test_no_configurable_fault(self):
        self.assert_rejected(_xml(_FIXED), "no configurable fault")

    def test_too_many_configurable_faults(self):
        faults = "".join(_ABS.replace("kAbsFault", f"kFault{i}").replace("C1001", f"C1{i:03d}") for i in range(33))
        self.assert_rejected(_xml(faults), "at most 32")


class RepositoryTest(unittest.TestCase):
    """TOOL_FAULTGEN_005, TOOL_FAULTGEN_006"""

    def test_the_committed_files_are_the_generated_ones(self):
        outputs = generate(REPO_ROOT / "config/faults.xml", "config/faults.xml")
        self.assertEqual(outputs.dtc_assignments, (REPO_ROOT / "include/app/dtc_assignments.hpp").read_text())
        self.assertEqual(outputs.fault_table, (REPO_ROOT / "include/app/fault_table.hpp").read_text())
        self.assertEqual(outputs.configuration, (REPO_ROOT / "config/faults.cfg").read_text())

    def test_the_output_is_the_same_on_every_run(self):
        first = generate(REPO_ROOT / "config/faults.xml", "config/faults.xml")
        second = generate(REPO_ROOT / "config/faults.xml", "config/faults.xml")
        self.assertEqual(first, second)


class CommandLineTest(unittest.TestCase):
    """TOOL_FAULTGEN_007"""

    def test_an_error_writes_nothing(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            (root / "config").mkdir()
            (root / "config/faults.xml").write_text(_xml(_SILENT.replace("U0121", "bad")))
            with mock.patch.object(command_line, "_REPO_ROOT", root), mock.patch("sys.stderr"):
                self.assertEqual(command_line.main(), 1)
            self.assertEqual(sorted(path.name for path in root.rglob("*")), ["config", "faults.xml"])


if __name__ == "__main__":
    unittest.main()
