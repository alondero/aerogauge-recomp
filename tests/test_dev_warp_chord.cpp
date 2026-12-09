#include "aero_devkeys.h"

#include <cstdio>
#include <cstdlib>

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static aero::devkeys::WarpChord chord_with(int digit) {
    aero::devkeys::WarpChord chord;
    chord.ctrl = true;
    chord.shift = true;
    if (digit >= 0) chord.digit[digit] = true;
    return chord;
}

int main() {
    aero::devkeys::WarpChordTracker tracker;

    aero::devkeys::WarpChord digit_only;
    digit_only.digit[0] = true;
    require(tracker.update(digit_only) == -1, "a bare digit must not start a race");
    require(tracker.update(digit_only) == -1, "a held bare digit must not start a race");

    aero::devkeys::WarpChord ctrl_only;
    ctrl_only.ctrl = true;
    ctrl_only.digit[0] = true;
    require(tracker.update(ctrl_only) == -1, "Ctrl+digit must not start a race");
    aero::devkeys::WarpChord shift_only;
    shift_only.shift = true;
    shift_only.digit[0] = true;
    require(tracker.update(shift_only) == -1, "Shift+digit must not start a race");

    require(tracker.update(chord_with(2)) == 2, "Ctrl+Shift+3 must select track index 2");
    require(tracker.update(chord_with(2)) == -1, "a held chord must not repeat the warp");

    require(tracker.update(chord_with(-1)) == -1, "releasing the digit selects nothing");
    require(tracker.update(chord_with(2)) == 2, "the chord selects again after a release");

    require(tracker.update(chord_with(-1)) == -1, "releasing the digit selects nothing");
    aero::devkeys::WarpChord ctrl_shift_digit;
    ctrl_shift_digit.ctrl = true;
    ctrl_shift_digit.shift = true;
    ctrl_shift_digit.digit[2] = true;
    require(tracker.update(ctrl_shift_digit) == 2, "the chord selects track index 2");
    aero::devkeys::WarpChord digit_held = ctrl_shift_digit;
    digit_held.ctrl = false;
    require(tracker.update(digit_held) == -1, "dropping Ctrl must not select");
    digit_held.ctrl = true;
    require(tracker.update(digit_held) == 2, "restoring Ctrl re-arms and selects again");

    for (int digit = 0; digit < aero::devkeys::kWarpSlots; ++digit) {
        aero::devkeys::WarpChordTracker slot_tracker;
        require(slot_tracker.update(chord_with(digit)) == digit,
                "each digit must select its own track index");
    }

    aero::devkeys::WarpChordTracker pair_tracker;
    aero::devkeys::WarpChord pair = chord_with(4);
    pair.digit[1] = true;
    require(pair_tracker.update(pair) == 1, "simultaneous digits must resolve to the lowest index");

    std::puts("PASS dev warp chord: modifiers required, one press per warp, re-armed on release");
    return 0;
}
