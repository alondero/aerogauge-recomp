#include "aero_music_player.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <numbers>
#include <utility>

#include "aero_audio.h"
#include "aero_log.h"
#include "aero_music_decoder.h"
#include "aero_paths.h"
#include "aero_settings.h"

namespace aero::music {
namespace {

constexpr float kHeadroom = 0.5f;
constexpr uint32_t kClickFreeMs = 30;
constexpr uint32_t kUnexpectedUpdateLimit = 60;
constexpr size_t kChunkFrames = 1024;
constexpr size_t kChannels = 2;

std::vector<uint8_t> read_file(const std::filesystem::path& path) {
    std::error_code ec;
    const uint64_t size = std::filesystem::file_size(path, ec);
    if (ec || size == 0) return {};
    if (size > kLargestFile) {
        AERO_LOG_WARN("music", "%s is larger than %u MiB\n", path.string().c_str(), unsigned(kLargestFile >> 20));
        return {};
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(size))) return {};
    return bytes;
}

class Resampler {
public:
    void set_rates(uint32_t from, uint32_t to) {
        if (from == from_ && to == to_) return;
        from_ = from;
        to_ = to;
        phase_ = 0;
        const double cutoff = std::min(1.0, double(to) / double(from));
        kernel_.resize((kPhases + 1) * kTaps);
        for (size_t phase = 0; phase <= kPhases; ++phase) {
            float* row = &kernel_[phase * kTaps];
            double sum = 0.0;
            for (size_t tap = 0; tap < kTaps; ++tap) {
                const double distance = double(tap) - double(kReach - 1) - double(phase) / double(kPhases);
                const double angle = std::numbers::pi * distance * cutoff;
                const double sinc = std::fabs(angle) < 1e-9 ? 1.0 : std::sin(angle) / angle;
                const double edge = std::cos(std::numbers::pi * distance / double(2 * kReach));
                row[tap] = float(sinc * edge * edge);
                sum += row[tap];
            }
            for (size_t tap = 0; tap < kTaps; ++tap) row[tap] = float(row[tap] / sum);
        }
    }

    template <typename Source>
    size_t read(float* stereo, size_t frames, Source&& source) {
        for (size_t i = 0; i < frames; ++i) {
            while (!ended_ && input_.size() < (first_ + kTaps) * kChannels) refill(source);
            if (ended_ && first_ + kReach - 1 >= real_frames_) return i;
            const double place = double(phase_) * double(kPhases) / double(to_);
            const size_t row = size_t(place);
            const float blend = float(place - double(row));
            const float* low = &kernel_[row * kTaps];
            const float* high = low + kTaps;
            const float* input = &input_[first_ * kChannels];
            float left = 0.0f, right = 0.0f;
            for (size_t tap = 0; tap < kTaps; ++tap) {
                const float weight = low[tap] + (high[tap] - low[tap]) * blend;
                left += input[tap * kChannels] * weight;
                right += input[tap * kChannels + 1] * weight;
            }
            stereo[i * kChannels] = left;
            stereo[i * kChannels + 1] = right;
            phase_ += from_;
            first_ += size_t(phase_ / to_);
            phase_ %= to_;
        }
        return frames;
    }

private:
    static constexpr size_t kReach = 16;
    static constexpr size_t kTaps = 2 * kReach;
    static constexpr size_t kPhases = 256;

    template <typename Source>
    void refill(Source&& source) {
        const size_t used = std::min(first_, real_frames_);
        input_.erase(input_.begin(), input_.begin() + std::ptrdiff_t(used * kChannels));
        first_ -= used;
        real_frames_ -= used;
        input_.resize((real_frames_ + kChunkFrames) * kChannels);
        const size_t got = source(&input_[real_frames_ * kChannels], kChunkFrames);
        real_frames_ += got;
        ended_ = got == 0;
        input_.resize((real_frames_ + (ended_ ? first_ + kTaps : 0)) * kChannels, 0.0f);
        if (ended_) std::fill(input_.begin() + std::ptrdiff_t(real_frames_ * kChannels), input_.end(), 0.0f);
    }

    std::vector<float> kernel_;
    std::vector<float> input_ = std::vector<float>((kReach - 1) * kChannels, 0.0f);
    size_t real_frames_ = kReach - 1;
    size_t first_ = 0;
    uint64_t phase_ = 0;
    uint32_t from_ = 0;
    uint32_t to_ = 0;
    bool ended_ = false;
};

uint64_t frame_at(double milliseconds, uint32_t rate) {
    return uint64_t(std::llround(milliseconds * rate / 1000.0));
}

}

class Voice {
public:
    static std::unique_ptr<Voice> open(const Track& track) {
        auto decoder = open_decoder(read_file(track.file));
        if (decoder == nullptr) return nullptr;
        const uint64_t length = decoder->length();
        const uint64_t start = frame_at(track.loop_start_ms, decoder->rate());
        const uint64_t end = track.loop_end_ms ? std::min(length, frame_at(*track.loop_end_ms, decoder->rate())) : length;
        if (track.loop && start >= end) return nullptr;
        return std::unique_ptr<Voice>(new Voice(std::move(decoder), track, start, track.loop ? end : length));
    }

    void fade_in(uint32_t milliseconds, float level) {
        envelope_ = 0.0f;
        heard_level_ = level_ = level;
        fade_to(1.0f, milliseconds);
    }

    void fade_out(uint32_t milliseconds) { fade_to(0.0f, milliseconds); }

    void set_level(float level) { level_ = level; }

    bool finished() const { return drained_ || (target_ == 0.0f && envelope_ == 0.0f); }

    void mix(float* out, std::vector<float>& scratch, size_t frames, uint32_t rate) {
        const size_t got = read(scratch.data(), frames, rate);
        const float step = fade_ms_ == 0 ? 1.0f : 1000.0f / (float(fade_ms_) * float(rate));
        const float level_step = (level_ - heard_level_) / float(frames);
        for (size_t i = 0; i < got; ++i) {
            const float level = i + 1 == frames ? level_ : heard_level_ + level_step * float(i + 1);
            if (envelope_ < target_) envelope_ = std::min(target_, envelope_ + step);
            else if (envelope_ > target_) envelope_ = std::max(target_, envelope_ - step);
            const float fade = envelope_ == 1.0f ? 1.0f : std::sin(envelope_ * std::numbers::pi_v<float> * 0.5f);
            for (size_t channel = 0; channel < kChannels; ++channel)
                out[i * kChannels + channel] += scratch[i * kChannels + channel] * gain_ * fade * level;
        }
        heard_level_ = level_;
    }

private:
    Voice(std::unique_ptr<Decoder> decoder, const Track& track, uint64_t start, uint64_t end)
        : decoder_(std::move(decoder)), gain_(kHeadroom * std::pow(10.0f, track.gain_db / 20.0f)), loop_(track.loop),
          start_(start), end_(end) {}

    void fade_to(float target, uint32_t milliseconds) {
        target_ = target;
        fade_ms_ = milliseconds;
    }

    size_t decode(float* stereo, size_t frames) {
        size_t filled = 0;
        bool wrapped_empty = false;
        while (filled < frames) {
            const uint64_t left = end_ > position_ ? end_ - position_ : 0;
            const size_t wanted = size_t(std::min<uint64_t>(frames - filled, left));
            const size_t got = wanted == 0 ? 0 : decoder_->read(stereo + filled * kChannels, wanted);
            filled += got;
            position_ += got;
            if (got != 0) wrapped_empty = false;
            if (got == wanted && position_ < end_) continue;
            if (!loop_ || wrapped_empty || !decoder_->seek(start_)) {
                source_ended_ = true;
                break;
            }
            wrapped_empty = true;
            position_ = start_;
        }
        return filled;
    }

    size_t read(float* stereo, size_t frames, uint32_t rate) {
        resampler_.set_rates(decoder_->rate(), rate);
        const size_t got = resampler_.read(stereo, frames, [this](float* out, size_t wanted) {
            return source_ended_ ? 0 : decode(out, wanted);
        });
        if (got < frames) drained_ = true;
        return got;
    }

    std::unique_ptr<Decoder> decoder_;
    Resampler resampler_;
    float gain_;
    bool loop_;
    uint64_t start_;
    uint64_t end_;
    uint64_t position_ = 0;
    float level_ = 0.0f;
    float heard_level_ = 0.0f;
    float envelope_ = 0.0f;
    float target_ = 0.0f;
    uint32_t fade_ms_ = 0;
    bool source_ended_ = false;
    bool drained_ = false;
};

Player::Player() = default;

Player::~Player() { close(); }

void Player::close() {
    {
        std::lock_guard lock(mutex_);
        closing_ = true;
        request_.reset();
    }
    wake_.notify_all();
    if (loader_.joinable()) loader_.join();
    std::lock_guard lock(mutex_);
    ++ticket_;
    voice_.reset();
    leaving_.clear();
    pack_.reset();
    replacing_ = false;
}

void Player::select(std::optional<Pack> pack) {
    std::lock_guard lock(mutex_);
    if (closing_) return;
    pack_ = std::move(pack);
    broken_.clear();
    if (song_) play(*song_, kClickFreeMs);
}

void Player::silence(uint32_t fade_ms) {
    if (voice_ == nullptr) return;
    voice_->fade_out(fade_ms);
    leaving_.push_back(std::move(voice_));
}

void Player::play(uint32_t song, uint32_t crossfade_ms) {
    song_ = song;
    ++ticket_;
    request_.reset();
    fade_after_load_ms_ = 0;
    const bool crossfade = is_final_lap(song);
    const uint32_t fade = crossfade ? crossfade_ms : kClickFreeMs;
    const Track* track = nullptr;
    if (pack_ && !broken_.contains(song)) {
        const auto found = pack_->tracks.find(song);
        if (found != pack_->tracks.end()) track = &found->second;
    }
    replacing_ = track != nullptr;
    if (!replacing_ || !crossfade) silence(fade);
    if (!replacing_) return;
    if (crossfade) {
        for (auto& voice : leaving_) voice->fade_out(fade);
        fade_after_load_ms_ = fade;
    }
    request_ = Request{ticket_, song, *track, fade};
    if (!loader_.joinable()) loader_ = std::thread(&Player::load_tracks, this);
    wake_.notify_all();
}

bool Player::follow(const AeroMusicState& state, uint32_t crossfade_ms) {
    std::lock_guard lock(mutex_);
    if (closing_) return false;
    level_ = std::clamp(state.level, 0.0f, 1.0f);
    switch (state.change) {
        case AERO_MUSIC_PLAY:
            play(state.song, crossfade_ms);
            break;
        case AERO_MUSIC_STOP:
            song_.reset();
            ++ticket_;
            request_.reset();
            silence(kClickFreeMs);
            replacing_ = false;
            break;
        case AERO_MUSIC_KEEP:
            if (state.playing && song_ != state.song) {
                if (++unexpected_updates_ >= kUnexpectedUpdateLimit) play(state.song, crossfade_ms);
                else return replacing_;
            }
            break;
    }
    unexpected_updates_ = 0;
    if (voice_ != nullptr) voice_->set_level(level_);
    return replacing_;
}

void Player::load_tracks() {
    std::unique_lock lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return closing_ || request_; });
        if (closing_) return;
        const Request request = std::move(*request_);
        request_.reset();
        lock.unlock();
        auto voice = Voice::open(request.track);
        lock.lock();
        finish_loading(request, std::move(voice));
    }
}

void Player::finish_loading(const Request& request, std::unique_ptr<Voice> voice) {
    if (closing_ || request.ticket != ticket_) return;
    silence(request.fade_in_ms);
    if (voice == nullptr) {
        AERO_LOG_WARN("music", "%s cannot be played from %s; using the original song\n", song_name(request.song),
                      request.track.file.string().c_str());
        broken_.insert(request.song);
        replacing_ = false;
        return;
    }
    AERO_LOG_INFO("music", "playing %s from the music pack\n", song_name(request.song));
    voice->fade_in(fade_after_load_ms_, level_);
    voice_ = std::move(voice);
}

bool Player::render(float* stereo, size_t frames, uint32_t rate) {
    if (frames == 0 || rate == 0) return false;
    std::lock_guard lock(mutex_);
    if (voice_ == nullptr && leaving_.empty()) return false;
    std::fill(stereo, stereo + frames * kChannels, 0.0f);
    scratch_.resize(frames * kChannels);
    if (voice_ != nullptr && !voice_->finished()) voice_->mix(stereo, scratch_, frames, rate);
    for (auto& voice : leaving_) voice->mix(stereo, scratch_, frames, rate);
    std::erase_if(leaving_, [](const auto& voice) { return voice->finished(); });
    return true;
}

namespace {

Player& player() {
    static Player instance;
    return instance;
}

int follow_guest(const AeroMusicState* state) {
    return player().follow(*state, uint32_t(aero_setting_int(AERO_SETTING_MUSIC_CROSSFADE_MS))) ? 1 : 0;
}

bool render_music(float* stereo, size_t frames, uint32_t rate) { return player().render(stereo, frames, rate); }

}

std::vector<Pack> installed_packs() {
    const auto root = paths::app_data_dir();
    return find_packs({root / "music", root / "mods"});
}

void select_pack(const std::string& id) {
    if (id.empty()) {
        player().select(std::nullopt);
        return;
    }
    for (auto& pack : installed_packs()) {
        if (pack.id != id) continue;
        AERO_LOG_INFO("music", "music pack %s replaces %zu songs\n", pack.id.c_str(), pack.tracks.size());
        player().select(std::move(pack));
        return;
    }
    std::string error;
    if (const auto directory = paths::from_utf8(id); directory && directory->is_absolute()) {
        if (auto pack = read_pack(*directory, error)) {
            AERO_LOG_INFO("music", "music pack %s replaces %zu songs\n", pack->id.c_str(), pack->tracks.size());
            player().select(std::move(pack));
            return;
        }
    }
    AERO_LOG_WARN("music", "music pack %s is not installed; using the original songs. %s\n", id.c_str(), error.c_str());
    player().select(std::nullopt);
}

void start() {
    aero::audio::set_music_source(render_music);
    aero_set_music_follower(follow_guest);
}

void shutdown() {
    aero_set_music_follower(nullptr);
    aero::audio::set_music_source(nullptr);
    player().close();
}

}
