#pragma once

#include <cstdint>
#include <cstring>

#include "aero_guest.h"
#include "aero_vector.h"

namespace aero::overlay {

inline gpr pointer(uint32_t address) { return static_cast<gpr>(static_cast<int32_t>(address)); }

inline Vector load_vector(uint8_t* rdram, gpr base, int32_t offset) {
    return {aero_guest_load_f32(rdram, base, FIELD_ELEMENT_W(offset, 0)),
            aero_guest_load_f32(rdram, base, FIELD_ELEMENT_W(offset, 1)),
            aero_guest_load_f32(rdram, base, FIELD_ELEMENT_W(offset, 2))};
}

class Writer {
public:
    Writer(uint8_t* rdram, uint32_t start, uint32_t end) : rdram_(rdram), cursor_(start), end_(end) {}

    void command(uint32_t first, uint32_t second) {
        word(first);
        word(second);
    }

    void word(uint32_t value) {
        if (end_ <= cursor_ || end_ - cursor_ < WORD_SIZE) {
            full_ = true;
            return;
        }
        uint8_t* rdram = rdram_;
        POINTEE_W(pointer(cursor_)) = static_cast<int32_t>(value);
        cursor_ += WORD_SIZE;
    }

    uint32_t cursor() const { return cursor_; }
    bool full() const { return full_; }

private:
    uint8_t* rdram_;
    uint32_t cursor_, end_;
    bool full_ = false;
};

struct ImageLoad {
    uint32_t address, width, height, memory, tile;
};

void load_image(Writer& out, const ImageLoad& image);
void store_scaled_matrix(Writer& out, float scale, Vector position);

}
