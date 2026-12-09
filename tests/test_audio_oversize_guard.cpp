
#include <cstdint>
#include <cstdio>

#include "../src/aero_audio.h"
#include <ultramodern/ultramodern.hpp>

int main() {
    ultramodern::audio_callbacks_t cb{};
    aero::audio::get_callbacks(&cb);


    static int16_t buf[1024] = {};
    const size_t garbage_samples = 0xFFFF5000u / sizeof(int16_t);
    cb.queue_samples(buf, garbage_samples);

    buf[0] = 1234;
    cb.queue_samples(buf, 1024);

    std::puts("PASS test_audio_oversize_guard");
    return 0;
}
