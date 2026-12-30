#ifndef AERO_MUSIC_DECODER_H
#define AERO_MUSIC_DECODER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace aero::music {

class Decoder {
public:
    virtual ~Decoder() = default;
    virtual uint32_t rate() const = 0;
    virtual uint64_t length() const = 0;
    virtual size_t read(float* stereo, size_t frames) = 0;
    virtual bool seek(uint64_t frame) = 0;
};

std::unique_ptr<Decoder> open_decoder(std::vector<uint8_t> file);

}

#endif
