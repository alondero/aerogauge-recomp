import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_readability
import gen_guest_functions


def rules(text):
    return [(rule, line) for rule, line, _ in check_readability.findings_in("sample.c", text)]


def duplicates(*texts):
    files = [(f"map{index}.h", text) for index, text in enumerate(texts)]
    return [line for rule, _, line, _ in check_readability.map_findings(files) if rule == "duplicate"]


class ReadabilityScannerTests(unittest.TestCase):
    def test_address_named_function_is_reported(self):
        self.assertEqual(rules("func_8001A2B0(rdram, ctx);\n"), [("function-name", 1)])

    def test_guest_address_is_reported_outside_the_map(self):
        self.assertEqual(rules("x = 0x8013FF90u;\n"), [("raw-address", 1)])
        self.assertEqual(rules("x = AERO_GUEST(0x8013FF90u, 0x8013D010u);\n"), [("raw-address", 1)])

    def test_sign_extended_guest_address_is_reported(self):
        for address in ("0xFFFFFFFF80000000ull", "0xffffffff8013ff90", "0x8013FF90ul"):
            self.assertEqual(rules(f"x = {address};\n"), [("raw-address", 1)], address)

    def test_bit_masks_are_not_addresses(self):
        self.assertEqual(rules("x = 0xFFFFFFFFu; y = 0xBC000002u;\n"), [])
        self.assertEqual(rules("x = 0xFFFFFFFF00000000ull;\n"), [])

    def test_literal_offsets_are_reported(self):
        for access in ("MEM_W(0x10, car)", "MEM_W(0, car)", "MEM_BU(4 + index, car)", "ADD32(car, 0x98)",
                       "aero_guest_load_f32(rdram, car, 8)"):
            self.assertEqual(rules(f"x = {access};\n"), [("literal-offset", 1)], access)

    def test_named_offsets_are_accepted(self):
        for access in ("MEM_W(CAR_SPEED, car)", "GLOBAL_W(SCENE_PHASE)", "ADD32(CARS, index * CAR_STRIDE)",
                       "MEM_W(STACK_ARGUMENT(4), stack)"):
            self.assertEqual(rules(f"x = {access};\n"), [], access)

    def test_literal_offset_in_a_macro_is_reported(self):
        self.assertEqual(rules("#define SPEED(car) MEM_W(0x10, car)\n"), [("literal-offset", 1)])
        self.assertEqual(rules("#define SPEED(car) \\\n    MEM_W(0x10, car)\n"), [("literal-offset", 2)])

    def test_accessors_may_be_defined_with_a_literal_offset(self):
        text = "#define GLOBAL_W(name) MEM_W(0, name)\n"
        self.assertEqual(list(check_readability.findings_in("src/aero_guest.h", text)), [])

    def test_offset_restating_names_are_reported(self):
        self.assertEqual(rules("MEM_B(SETUP_FIELD_1A, setup) = 1;\n"), [("placeholder", 1)])

    def test_two_names_for_one_address_are_reported(self):
        text = ("#define FIRST  AERO_GUEST(0x80010000u, 0x80020000u)\n"
                "#define SECOND AERO_GUEST(0x80010000u, 0x80020000u)\n")
        self.assertEqual(duplicates(text), [2])

    def test_duplicate_assets_are_reported(self):
        self.assertEqual(duplicates("#define FIRST  AERO_ASSET(0x80350000u, 0x80340000u)\n"
                                    "#define SECOND AERO_ASSET(0x80350000u, 0x80340000u)\n"), [2])
        self.assertEqual(duplicates("#define FIRST  AERO_SAME_ASSET(0x01004E68u)\n"
                                    "#define SECOND 0x01004E68u\n"), [2])
        self.assertEqual(duplicates("#define FIRST 0x01004E68u\n#define SECOND 0x01004E68u\n"), [2])

    def test_duplicates_are_found_across_the_map_headers(self):
        self.assertEqual(duplicates("#define AERO_US_aero_boot 0x80000400u\n",
                                    "#define BOOT AERO_GUEST(0x80000400u, 0x80000500u)\n"), [1])

    def test_one_shared_region_is_enough_for_a_duplicate(self):
        self.assertEqual(duplicates("#define FIRST  AERO_GUEST(0x80010000u, 0x80020000u)\n"
                                    "#define SECOND AERO_GUEST(0x80011000u, 0x80020000u)\n"), [2])

    def test_regions_do_not_share_addresses(self):
        for text in ("#define FIRST AERO_GUEST_US(0x80010000u)\n#define SECOND AERO_GUEST_JP(0x80010000u)\n",
                     "#define NOTICE_FULL_US 0x8033C698u\n#define NOTICE_FULL_JP 0x8033C698u\n",
                     "#define FIRST AERO_ASSET(0x80010000u, 0)\n#define SECOND AERO_ASSET(0, 0x80010000u)\n"):
            self.assertEqual(duplicates(text), [], text)

    def test_other_forms_of_one_name_are_accepted(self):
        self.assertEqual(duplicates("#define ORDER AERO_GUEST(0x80010000u, 0x80020000u)\n"
                                    "#define ORDER_PAIR AERO_ASSET(0x80010000u, 0x80020000u)\n"), [])
        self.assertEqual(duplicates("#define LOGO_ADDRESS 0x01004E68u\n"
                                    "#define LOGO AERO_SAME_ASSET(LOGO_ADDRESS)\n"), [])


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
