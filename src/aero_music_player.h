#ifndef AERO_MUSIC_PLAYER_H
#define AERO_MUSIC_PLAYER_H

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <thread>
#include <vector>

#include "aero_audio_buses.h"
#include "aero_music_pack.h"

namespace aero::music {

inline constexpr uint64_t kLargestFile = 64ull * 1024 * 1024;

class Voice;

class Player {
public:
    Player();
    ~Player();

    void select(std::optional<Pack> pack);
    bool follow(const AeroMusicState& state, uint32_t crossfade_ms);
    bool render(float* stereo, size_t frames, uint32_t rate);
    void close();

private:
    struct Request {
        uint64_t ticket;
        uint32_t song;
        Track track;
        uint32_t fade_in_ms;
    };

    void play(uint32_t song, uint32_t crossfade_ms);
    void silence(uint32_t fade_ms);
    void load_tracks();
    void finish_loading(const Request& request, std::unique_ptr<Voice> voice);

    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread loader_;
    std::optional<Request> request_;
    std::optional<Pack> pack_;
    std::set<uint32_t> broken_;
    std::unique_ptr<Voice> voice_;
    std::vector<std::unique_ptr<Voice>> leaving_;
    std::optional<uint32_t> song_;
    std::vector<float> scratch_;
    uint64_t ticket_ = 0;
    uint32_t unexpected_updates_ = 0;
    uint32_t fade_after_load_ms_ = 0;
    float level_ = 0.0f;
    bool replacing_ = false;
    bool closing_ = false;
};

void start();
void select_pack(const std::string& id);
std::vector<Pack> installed_packs();
void shutdown();

}

#endif
