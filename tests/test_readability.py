import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_readability
import gen_guest_functions


def rules(text):
    return [(rule, line) for rule, line, _ in check_readability.findings_in("sample.c", text)]


class ReadabilityScannerTests(unittest.TestCase):
    def test_address_named_function_is_reported(self):
        self.assertEqual(rules("func_8001A2B0(rdram, ctx);\n"), [("function-name", 1)])

    def test_guest_address_is_reported_outside_the_map(self):
        self.assertEqual(rules("x = 0x8013FF90u;\n"), [("raw-address", 1)])
        self.assertEqual(rules("x = AERO_GUEST(0x8013FF90u, 0x8013D010u);\n"), [("raw-address", 1)])

    def test_bit_masks_are_not_addresses(self):
        self.assertEqual(rules("x = 0xFFFFFFFFu; y = 0xBC000002u;\n"), [])

    def test_literal_offsets_are_reported(self):
        for access in ("MEM_W(0x10, car)", "MEM_BU(4 + index, car)", "ADD32(car, 0x98)",
                       "aero_guest_load_f32(rdram, car, 8)"):
            self.assertEqual(rules(f"x = {access};\n"), [("literal-offset", 1)], access)

    def test_named_offsets_are_accepted(self):
        for access in ("MEM_W(CAR_SPEED, car)", "GLOBAL_W(SCENE_PHASE)", "ADD32(CARS, index * CAR_STRIDE)",
                       "MEM_W(STACK_ARGUMENT(4), stack)"):
            self.assertEqual(rules(f"x = {access};\n"), [], access)

    def test_offset_restating_names_are_reported(self):
        self.assertEqual(rules("MEM_B(SETUP_FIELD_1A, setup) = 1;\n"), [("placeholder", 1)])

    def test_two_names_for_one_address_are_reported(self):
        text = ("#define FIRST  AERO_GUEST(0x80010000u, 0x80020000u)\n"
                "#define SECOND AERO_GUEST(0x80010000u, 0x80020000u)\n")
        found = list(check_readability.map_findings("map.h", text))
        self.assertEqual([(rule, line) for rule, line, _ in found], [("duplicate", 2)])


class RepositoryTests(unittest.TestCase):
    def test_exceptions_state_a_reason(self):
        for entry in check_readability.load_exceptions():
            self.assertGreaterEqual(len(entry["reason"].split()), 4, entry["name"])

    def test_function_addresses_are_unique_per_region(self):
        for japanese in (False, True):
            names = gen_guest_functions.entries(japanese)
            self.assertEqual(len(names), len(set(names.values())))


if __name__ == "__main__":
    unittest.main()
