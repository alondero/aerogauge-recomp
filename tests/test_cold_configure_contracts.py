"""Cold-configure compile-command normalization and target-graph contracts."""
import tempfile
import unittest
from pathlib import Path

from tests import test_cold_configure as cold


class ColdConfigureTests(unittest.TestCase):
    def test_compile_command_drops_output_and_dependency_artifacts(self):
        args = [
            "c++", "-DTEST", "-c", "src/main.cpp", "-o", "main.o",
            "-MD", "-MT", "main.o", "-MF", "main.d", "-Werror",
        ]
        self.assertEqual(
            cold.syntax_arguments(args),
            ["c++", "-DTEST", "src/main.cpp", "-Werror"],
        )

    def test_compile_command_drops_attached_output_arguments(self):
        args = ["c++", "src/main.cpp", "-omain.o", "-MFmain.d"]
        self.assertEqual(cold.syntax_arguments(args), ["c++", "src/main.cpp"])

    def test_rom_backed_inventory_from_a_real_configure_is_rejected_without_generated_output(self):
        with tempfile.TemporaryDirectory(prefix="aero-cold-inventory-") as temporary:
            root = Path(temporary)
            (root / "CTestTestfile.cmake").write_text(
                'add_test(race_intro "cmake" "-E" "true")\n'
                'set_tests_properties(race_intro PROPERTIES LABELS "rom_backed")\n'
                'add_test(host_test "cmake" "-E" "true")\n', encoding="utf-8")
            tests = cold.ctest_inventory(root)
        self.assertEqual(cold.rom_backed_names(tests), ["race_intro"])
        with self.assertRaisesRegex(RuntimeError, "race_intro"):
            cold.reject_rom_backed_tests(tests, generated_output=False)
        cold.reject_rom_backed_tests(tests, generated_output=True)

    def test_empty_inventory_is_rejected(self):
        with self.assertRaisesRegex(RuntimeError, "no tests"):
            cold.reject_rom_backed_tests([], generated_output=False)

    def test_arm64_compile_command_must_keep_fp_contraction_off(self):
        with self.assertRaisesRegex(RuntimeError, "floating-point contraction"):
            cold.require_arm64_fp_policy(["c++"], machine="aarch64")
        cold.require_arm64_fp_policy(["c++", "-ffp-contract=off"], machine="aarch64")
        cold.require_arm64_fp_policy(["c++"], machine="x86_64")


if __name__ == "__main__":
    unittest.main()
