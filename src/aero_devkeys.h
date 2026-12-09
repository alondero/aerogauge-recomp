#ifndef AERO_DEVKEYS_H
#define AERO_DEVKEYS_H


namespace aero::devkeys {

inline constexpr int kWarpSlots = 6;

struct WarpChord {
    bool ctrl = false;
    bool shift = false;
    bool digit[kWarpSlots] = {false, false, false, false, false, false};
};

inline bool warp_chord_held(const WarpChord& chord) {
    return chord.ctrl && chord.shift;
}

class WarpChordTracker {
public:
    int update(const WarpChord& chord) {
        const bool held = warp_chord_held(chord);
        int selected = -1;
        for (int i = 0; i < kWarpSlots; ++i) {
            const bool down = held && chord.digit[i];
            if (down && !armed_[i] && selected < 0) selected = i;
            armed_[i] = down;
        }
        return selected;
    }

private:
    bool armed_[kWarpSlots] = {false, false, false, false, false, false};
};

}

#endif
