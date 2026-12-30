#include "aero_music_decoder.h"

#include <algorithm>
#include <cstring>
#include <utility>

#define DR_FLAC_NO_STDIO
#define DR_WAV_NO_STDIO
#define DR_MP3_NO_STDIO
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_HEADER_ONLY
#include "dr_flac.h"
#include "dr_mp3.h"
#include "dr_wav.h"
#include "stb_vorbis.c"

namespace aero::music {
namespace {

constexpr uint32_t kLowestRate = 8000;
constexpr uint32_t kHighestRate = 192000;
constexpr uint32_t kMostChannels = 8;
constexpr size_t kChunkFrames = 1024;

bool supported(uint32_t rate, uint32_t channels) {
    return rate >= kLowestRate && rate <= kHighestRate && channels >= 1 && channels <= kMostChannels;
}

template <typename Read>
size_t read_as_stereo(float* stereo, size_t frames, uint32_t channels, Read read) {
    float chunk[kChunkFrames * kMostChannels];
    size_t done = 0;
    while (done < frames) {
        const size_t wanted = std::min(frames - done, kChunkFrames);
        const size_t got = size_t(read(chunk, wanted));
        for (size_t i = 0; i < got; ++i) {
            stereo[(done + i) * 2] = chunk[i * channels];
            stereo[(done + i) * 2 + 1] = chunk[i * channels + (channels > 1 ? 1 : 0)];
        }
        done += got;
        if (got < wanted) break;
    }
    return done;
}

class FlacDecoder final : public Decoder {
public:
    explicit FlacDecoder(std::vector<uint8_t> file)
        : file_(std::move(file)), flac_(drflac_open_memory(file_.data(), file_.size(), nullptr)) {}
    ~FlacDecoder() override { if (flac_ != nullptr) drflac_close(flac_); }
    bool ready() const { return flac_ != nullptr && supported(flac_->sampleRate, flac_->channels); }
    uint32_t rate() const override { return flac_->sampleRate; }
    uint64_t length() const override { return flac_->totalPCMFrameCount; }
    size_t read(float* stereo, size_t frames) override {
        return read_as_stereo(stereo, frames, flac_->channels, [this](float* out, size_t count) {
            return drflac_read_pcm_frames_f32(flac_, count, out);
        });
    }
    bool seek(uint64_t frame) override { return drflac_seek_to_pcm_frame(flac_, frame) == DRFLAC_TRUE; }

private:
    std::vector<uint8_t> file_;
    drflac* flac_;
};

class WavDecoder final : public Decoder {
public:
    explicit WavDecoder(std::vector<uint8_t> file)
        : file_(std::move(file)), open_(drwav_init_memory(&wav_, file_.data(), file_.size(), nullptr) == DRWAV_TRUE) {}
    ~WavDecoder() override { if (open_) drwav_uninit(&wav_); }
    bool ready() const { return open_ && supported(wav_.sampleRate, wav_.channels); }
    uint32_t rate() const override { return wav_.sampleRate; }
    uint64_t length() const override { return wav_.totalPCMFrameCount; }
    size_t read(float* stereo, size_t frames) override {
        return read_as_stereo(stereo, frames, wav_.channels, [this](float* out, size_t count) {
            return drwav_read_pcm_frames_f32(&wav_, count, out);
        });
    }
    bool seek(uint64_t frame) override { return drwav_seek_to_pcm_frame(&wav_, frame) == DRWAV_TRUE; }

private:
    std::vector<uint8_t> file_;
    drwav wav_{};
    bool open_;
};

class Mp3Decoder final : public Decoder {
public:
    explicit Mp3Decoder(std::vector<uint8_t> file)
        : file_(std::move(file)), open_(drmp3_init_memory(&mp3_, file_.data(), file_.size(), nullptr) == DRMP3_TRUE) {
        if (open_) length_ = drmp3_get_pcm_frame_count(&mp3_);
    }
    ~Mp3Decoder() override { if (open_) drmp3_uninit(&mp3_); }
    bool ready() const { return open_ && supported(mp3_.sampleRate, mp3_.channels); }
    uint32_t rate() const override { return mp3_.sampleRate; }
    uint64_t length() const override { return length_; }
    size_t read(float* stereo, size_t frames) override {
        return read_as_stereo(stereo, frames, mp3_.channels, [this](float* out, size_t count) {
            return drmp3_read_pcm_frames_f32(&mp3_, count, out);
        });
    }
    bool seek(uint64_t frame) override { return drmp3_seek_to_pcm_frame(&mp3_, frame) == DRMP3_TRUE; }

private:
    std::vector<uint8_t> file_;
    drmp3 mp3_{};
    bool open_;
    uint64_t length_ = 0;
};

class VorbisDecoder final : public Decoder {
public:
    explicit VorbisDecoder(std::vector<uint8_t> file) : file_(std::move(file)) {
        int error = 0;
        vorbis_ = stb_vorbis_open_memory(file_.data(), int(file_.size()), &error, nullptr);
        if (vorbis_ == nullptr) return;
        info_ = stb_vorbis_get_info(vorbis_);
        length_ = stb_vorbis_stream_length_in_samples(vorbis_);
    }
    ~VorbisDecoder() override { if (vorbis_ != nullptr) stb_vorbis_close(vorbis_); }
    bool ready() const { return vorbis_ != nullptr && supported(info_.sample_rate, uint32_t(info_.channels)); }
    uint32_t rate() const override { return info_.sample_rate; }
    uint64_t length() const override { return length_; }
    size_t read(float* stereo, size_t frames) override {
        return read_as_stereo(stereo, frames, uint32_t(info_.channels), [this](float* out, size_t count) {
            return stb_vorbis_get_samples_float_interleaved(vorbis_, info_.channels, out, int(count) * info_.channels);
        });
    }
    bool seek(uint64_t frame) override {
        return frame == 0 ? stb_vorbis_seek_start(vorbis_) != 0 : stb_vorbis_seek(vorbis_, unsigned(frame)) != 0;
    }

private:
    std::vector<uint8_t> file_;
    stb_vorbis* vorbis_ = nullptr;
    stb_vorbis_info info_{};
    uint64_t length_ = 0;
};

template <typename Format>
std::unique_ptr<Decoder> open_as(std::vector<uint8_t> file) {
    auto decoder = std::make_unique<Format>(std::move(file));
    if (!decoder->ready() || decoder->length() == 0) return nullptr;
    return decoder;
}

bool starts_with(const std::vector<uint8_t>& file, const char* magic) {
    const size_t size = std::strlen(magic);
    return file.size() > size && std::memcmp(file.data(), magic, size) == 0;
}

}

std::unique_ptr<Decoder> open_decoder(std::vector<uint8_t> file) {
    if (starts_with(file, "OggS")) return open_as<VorbisDecoder>(std::move(file));
    if (starts_with(file, "fLaC")) return open_as<FlacDecoder>(std::move(file));
    if (starts_with(file, "RIFF") || starts_with(file, "RF64")) return open_as<WavDecoder>(std::move(file));
    if (starts_with(file, "ID3") || (file.size() > 1 && file[0] == 0xFF && (file[1] & 0xE0) == 0xE0))
        return open_as<Mp3Decoder>(std::move(file));
    return nullptr;
}

}
