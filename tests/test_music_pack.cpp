#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

static std::vector<uint8_t> queued_bytes;
static std::mutex queue_mutex;
static SDL_AudioFormat device_format = AUDIO_S16LSB;
static SDL_AudioDeviceID open_device(const char*, int, const SDL_AudioSpec*, SDL_AudioSpec* obtained, int) {
    *obtained = {};
    obtained->freq = 48000;
    obtained->format = device_format;
    obtained->channels = 2;
    obtained->samples = 480;
    return 1;
}
static void pause_device(SDL_AudioDeviceID, int) {}
static void clear_audio(SDL_AudioDeviceID) {}
static int queue_audio(SDL_AudioDeviceID, const void* data, Uint32 bytes) {
    std::lock_guard lock(queue_mutex);
    const auto* source = static_cast<const uint8_t*>(data);
    queued_bytes.insert(queued_bytes.end(), source, source + bytes);
    return 0;
}
static Uint32 queued_audio(SDL_AudioDeviceID) { return 48000; }
static void close_device(SDL_AudioDeviceID) {}
#define SDL_OpenAudioDevice open_device
#define SDL_PauseAudioDevice pause_device
#define SDL_ClearQueuedAudio clear_audio
#define SDL_QueueAudio queue_audio
#define SDL_GetQueuedAudioSize queued_audio
#define SDL_CloseAudioDevice close_device
#include "../src/aero_audio.cpp"
#include "aero_music_player.h"
#include "aero_race_layout.h"
#include "aero_settings.h"
#include "aero_sound_numbers.h"

namespace music = aero::music;
namespace fs = std::filesystem;

static void require(bool condition, const char* message) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

static void set_environment(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

constexpr uint32_t kRate = 48000;
constexpr size_t kBlock = 800;

static void put(std::ofstream& file, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) file.put(char(value >> (8 * i)));
}

static void write_wav(const fs::path& path, uint32_t rate, double seconds, const std::function<double(double)>& wave) {
    const uint32_t frames = uint32_t(rate * seconds);
    std::ofstream file(path, std::ios::binary);
    file << "RIFF";
    put(file, 36 + frames * 4, 4);
    file << "WAVEfmt ";
    put(file, 16, 4);
    put(file, 1, 2);
    put(file, 2, 2);
    put(file, rate, 4);
    put(file, rate * 4, 4);
    put(file, 4, 2);
    put(file, 16, 2);
    file << "data";
    put(file, frames * 4, 4);
    for (uint32_t i = 0; i < frames; ++i) {
        const auto sample = uint16_t(int16_t(std::lround(wave(double(i) / rate) * 32767.0)));
        put(file, sample, 2);
        put(file, sample, 2);
    }
}

static std::function<double(double)> tone(double frequency, double size) {
    return [=](double t) { return size * std::sin(2.0 * std::numbers::pi * frequency * t); };
}

static double energy(const std::vector<float>& stereo, double frequency, double rate) {
    double real = 0.0, imaginary = 0.0;
    const size_t frames = stereo.size() / 2;
    for (size_t i = 0; i < frames; ++i) {
        const double angle = 2.0 * std::numbers::pi * frequency * double(i) / rate;
        const double window = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * double(i) / double(frames));
        real += stereo[i * 2] * std::cos(angle) * window;
        imaginary += stereo[i * 2] * std::sin(angle) * window;
    }
    return 4.0 * std::sqrt(real * real + imaginary * imaginary) / double(frames);
}

static double peak_frequency(const std::vector<float>& stereo) {
    double best = 0.0, found = 0.0;
    for (double frequency = 100.0; frequency <= 4000.0; frequency += 5.0) {
        const double size = energy(stereo, frequency, kRate);
        if (size > best) { best = size; found = frequency; }
    }
    return found;
}

static double loudness(const std::vector<float>& stereo, size_t from, size_t frames) {
    double sum = 0.0;
    for (size_t i = from * 2; i < (from + frames) * 2; ++i) sum += double(stereo[i]) * stereo[i];
    return std::sqrt(sum / double(frames * 2));
}

static float largest_step(const std::vector<float>& stereo) {
    float step = 0.0f;
    for (size_t i = 2; i < stereo.size(); ++i) step = std::max(step, std::fabs(stereo[i] - stereo[i - 2]));
    return step;
}

static std::vector<float> render(music::Player& player, size_t frames) {
    std::vector<float> all, block(kBlock * 2);
    for (size_t done = 0; done < frames; done += kBlock) {
        std::fill(block.begin(), block.end(), 0.0f);
        if (!player.render(block.data(), kBlock, kRate)) std::fill(block.begin(), block.end(), 0.0f);
        all.insert(all.end(), block.begin(), block.end());
    }
    return all;
}

static AeroMusicState state(AeroMusicChange change, uint32_t song, float level = 1.0f) {
    return {change, song, 1, level};
}

static bool settles(const std::function<bool()>& condition) {
    for (int i = 0; i < 500; ++i) {
        if (condition()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

static bool sounds(music::Player& player) {
    std::vector<float> block(kBlock * 2);
    return settles([&] { return player.render(block.data(), kBlock, kRate) && loudness(block, 0, kBlock) > 0.001; });
}

static fs::path make_pack(const fs::path& root, const char* name, const std::string& manifest) {
    fs::create_directories(root / name);
    std::ofstream(root / name / music::kManifestName) << manifest;
    return root / name;
}

static void test_manifests(const fs::path& root) {
    std::string error;
    const auto good = make_pack(root, "good", R"({"schema":1,"id":"good","name":"Good","author":"Test","tracks":{
        "RUSHING_WIND":{"file":"wind.wav","loop_start_ms":100,"loop_end_ms":600.5,"gain_db":-3},
        "song_city_2065":"sub/city.flac","23":"goal.ogg"}})");
    const auto pack = music::read_pack(good, error);
    require(pack && pack->id == "good" && pack->tracks.size() == 3, "a complete manifest must load");
    const auto& wind = pack->tracks.at(SONG_RUSHING_WIND);
    require(wind.loop_start_ms == 100.0 && wind.loop_end_ms == 600.5 && wind.gain_db == -3.0f && wind.loop,
            "track options must be read");
    require(pack->tracks.at(SONG_CITY_2065).file == good / "sub" / "city.flac", "a track may be a plain file name");
    require(!pack->tracks.at(SONG_GOAL_IN).loop, "jingles must play once");
    for (const char* bad : {
             "", "[]", "{", R"({"schema":2,"tracks":{"0":"a.wav"}})", R"({"schema":1})", R"({"schema":1,"tracks":{}})",
             R"({"schema":1,"tracks":["a.wav","b.wav"]})", R"({"schema":1,"tracks":"a.wav"})",
             R"({"schema":1,"tracks":{"26":"a.wav"}})", R"({"schema":1,"tracks":{"NO_SONG":"a.wav"}})",
             R"({"schema":1,"tracks":{"0":"../a.wav"}})", R"({"schema":1,"tracks":{"0":"/a.wav"}})",
             R"({"schema":1,"tracks":{"0":{"file":"a.wav","gain_db":90}}})",
             R"({"schema":1,"tracks":{"0":{"file":"a.wav","gain_db":"loud"}}})",
             R"({"schema":1,"tracks":{"0":{"file":"a.wav","loop_start_ms":-1}}})",
             R"({"schema":1,"tracks":{"0":{"file":"a.wav","loop_start_ms":9,"loop_end_ms":9}}})",
             R"({"schema":1,"tracks":{"0":{"loop_start_ms":9}}})", R"({"schema":1,"tracks":{"0":7}})"}) {
        const auto directory = make_pack(root, "bad", bad);
        require(!music::read_pack(directory, error), bad);
    }
    for (uint32_t song = 0; song < SONG_COUNT; ++song)
        require(music::find_song(music::song_name(song)) == song, "every song name must resolve to its number");
    require(music::is_final_lap(SONG_CITY_2065_FINAL_LAP) && !music::is_final_lap(SONG_CITY_2065),
            "final-lap songs must be recognized");
    const auto packs = music::find_packs({root, root / "missing"});
    require(packs.size() == 1 && packs[0].id == "good", "only valid packs may be listed");
}

static void test_formats(const fs::path& fixtures) {
    for (const char* name : {"tone.ogg", "tone.flac", "tone.mp3"}) {
        music::Pack pack{"formats", "", "", {{SONG_RUSHING_WIND, {fixtures / name}}}};
        music::Player player;
        player.select(pack);
        require(player.follow(state(AERO_MUSIC_PLAY, SONG_RUSHING_WIND), 400), "a replaced song must mute the original");
        require(sounds(player), name);
        require(std::fabs(peak_frequency(render(player, 16000)) - 440.0) <= 5.0, "a decoded tone must stay at 440 Hz");
    }
}

static void test_corrupt_files(const fs::path& root, const fs::path& fixtures) {
    const auto wav = root / "whole.wav";
    write_wav(wav, 44100, 0.2, tone(440.0, 0.5));
    std::vector<fs::path> broken{root / "missing.wav"};
    for (const fs::path& source : {wav, fixtures / "tone.ogg", fixtures / "tone.flac"}) {
        std::ifstream file(source, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(file)), {});
        const auto cut = root / ("cut" + source.extension().string());
        std::ofstream(cut, std::ios::binary) << bytes.substr(0, 20);
        broken.push_back(cut);
        for (size_t i = 200; i < bytes.size(); i += 97) bytes[i] = char(bytes[i] ^ (i * 31));
        const auto noise = root / ("noise" + source.extension().string());
        std::ofstream(noise, std::ios::binary) << bytes;
        music::Pack pack{"noise", "", "", {{SONG_RUSHING_WIND, {noise}}}};
        music::Player player;
        player.select(pack);
        player.follow(state(AERO_MUSIC_PLAY, SONG_RUSHING_WIND), 400);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        render(player, 48000);
    }
    write_wav(root / "large.wav", 44100, 0.2, tone(440.0, 0.5));
    fs::resize_file(root / "large.wav", music::kLargestFile + 1);
    broken.push_back(root / "large.wav");
    std::ofstream(root / "text.wav") << "this is not audio at all, only words in a file";
    broken.push_back(root / "text.wav");
    for (const auto& file : broken) {
        music::Pack pack{"broken", "", "", {{SONG_RUSHING_WIND, {file}}}};
        music::Player player;
        player.select(pack);
        player.follow(state(AERO_MUSIC_PLAY, SONG_RUSHING_WIND), 400);
        require(settles([&] { return !player.follow(state(AERO_MUSIC_KEEP, SONG_RUSHING_WIND), 400); }),
                "a broken file must give the song back to the original");
        require(!player.follow(state(AERO_MUSIC_PLAY, SONG_RUSHING_WIND), 400), "a broken file must not be tried again");
    }
}

static void test_loops(const fs::path& root) {
    write_wav(root / "loop.wav", 44100, 1.0, [](double t) {
        return t < 0.6 ? tone(400.0, 0.5)(t) : 0.9 * std::sin(9000.0 * t);
    });
    music::Track track{root / "loop.wav", 100.0, 500.0};
    music::Player player;
    player.select(music::Pack{"loop", "", "", {{SONG_RUSHING_WIND, track}}});
    player.follow(state(AERO_MUSIC_PLAY, SONG_RUSHING_WIND), 400);
    require(sounds(player), "the loop never started");
    const auto heard = render(player, 5 * kRate);
    const float smooth = float(2.0 * std::numbers::pi * 400.0 / kRate * 0.25);
    require(largest_step(heard) < smooth * 1.05f, "the loop point must not click");
    require(loudness(heard, 4 * kRate, kRate) > 0.15, "the loop must keep playing");

    track.loop = false;
    track.loop_end_ms.reset();
    write_wav(root / "once.wav", 44100, 0.3, tone(400.0, 0.5));
    track.file = root / "once.wav";
    music::Player once;
    once.select(music::Pack{"once", "", "", {{SONG_GOAL_IN, track}}});
    once.follow(state(AERO_MUSIC_PLAY, SONG_GOAL_IN), 400);
    require(sounds(once), "the jingle never started");
    require(loudness(render(once, kRate), kRate / 2, kRate / 4) == 0.0, "a jingle must play once");
    require(once.follow(state(AERO_MUSIC_KEEP, SONG_GOAL_IN), 400), "a finished jingle must not bring back the original");
}

static void test_switching(const fs::path& root) {
    write_wav(root / "low.wav", 44100, 1.0, tone(440.0, 0.5));
    write_wav(root / "high.wav", 48000, 1.0, tone(1000.0, 0.5));
    const music::Pack pack{"switch", "", "", {{SONG_CITY_2065, {root / "low.wav"}},
                                              {SONG_CITY_2065_FINAL_LAP, {root / "high.wav"}}}};
    music::Player player;
    player.select(pack);
    require(!player.follow(state(AERO_MUSIC_PLAY, SONG_GRAND_PRIX), 400), "a song outside the pack must stay original");
    require(player.follow(state(AERO_MUSIC_PLAY, SONG_CITY_2065), 400), "a song in the pack must be replaced");
    require(sounds(player), "the song never started");
    player.follow(state(AERO_MUSIC_STOP, SONG_CITY_2065), 400);
    player.follow(state(AERO_MUSIC_PLAY, SONG_CITY_2065_FINAL_LAP), 400);
    std::vector<float> heard;
    require(settles([&] {
        const auto block = render(player, kBlock);
        if (energy(block, 1000.0, kRate) < 0.005) return false;
        heard = block;
        return true;
    }), "the final lap never started");
    const auto rest = render(player, kRate);
    heard.insert(heard.end(), rest.begin(), rest.end());
    const std::vector<float> middle(heard.begin() + 2 * 6400, heard.begin() + 2 * 11200);
    require(energy(middle, 440.0, kRate) > 0.02 && energy(middle, 1000.0, kRate) > 0.02,
            "the final lap must cross-fade");
    const std::vector<float> after(heard.end() - 2 * 9600, heard.end());
    require(energy(after, 440.0, kRate) < 0.001 && energy(after, 1000.0, kRate) > 0.2,
            "the first song must be gone after the cross-fade");
    for (size_t i = 0; i + 4800 < heard.size() / 2; i += 4800)
        require(loudness(heard, i, 4800) > 0.1 && loudness(heard, i, 4800) < 0.3, "a cross-fade must keep its level");
    require(largest_step(heard) < 0.08f, "a cross-fade must not click");

    float last = 1.0f;
    double quieter = 1.0;
    for (int i = 0; i < 20; ++i) {
        last -= 0.05f;
        player.follow(state(AERO_MUSIC_KEEP, SONG_CITY_2065_FINAL_LAP, std::max(last, 0.0f)), 400);
        const double size = loudness(render(player, kBlock * 3), kBlock * 2, kBlock);
        require(size < quieter, "a game fade must keep getting quieter");
        quieter = size;
    }
    player.follow(state(AERO_MUSIC_STOP, SONG_CITY_2065_FINAL_LAP), 400);
    const auto tail = render(player, kRate / 4);
    require(loudness(tail, 0, kRate / 4) < 0.001, "stopping after a fade must not bring the song back");

    player.follow(state(AERO_MUSIC_PLAY, SONG_CITY_2065), 400);
    require(sounds(player), "the song never restarted");
    for (int i = 0; i < 60; ++i) player.follow(state(AERO_MUSIC_KEEP, SONG_CITY_2065_FINAL_LAP), 400);
    require(settles([&] { return energy(render(player, 9600), 1000.0, kRate) > 0.2; }),
            "a restored save state must bring back its own song");
    player.select(std::nullopt);
    require(!player.follow(state(AERO_MUSIC_KEEP, SONG_CITY_2065_FINAL_LAP), 400),
            "choosing the original soundtrack must take effect at once");
}

static std::vector<float> play_through_device(ultramodern::audio_callbacks_t& callbacks, double guest_tone, double size,
                                              int blocks) {
    constexpr uint32_t kGuestRate = 22050;
    static uint64_t position = 0;
    { std::lock_guard lock(queue_mutex); queued_bytes.clear(); }
    std::vector<int16_t> pcm(368 * 2);
    for (int block = 0; block < blocks; ++block) {
        for (size_t i = 0; i < pcm.size(); i += 2) {
            const double angle = 2.0 * std::numbers::pi * guest_tone * double(position++) / kGuestRate;
            pcm[i] = pcm[i + 1] = int16_t(std::lround(size * std::sin(angle)));
        }
        callbacks.queue_samples(pcm.data(), pcm.size());
    }
    std::lock_guard lock(queue_mutex);
    std::vector<float> out;
    if (queued_bytes.empty()) return out;
    if (device_format == AUDIO_F32SYS) {
        out.resize(queued_bytes.size() / sizeof(float));
        std::memcpy(out.data(), queued_bytes.data(), out.size() * sizeof(float));
    } else {
        std::vector<int16_t> samples(queued_bytes.size() / sizeof(int16_t));
        std::memcpy(samples.data(), queued_bytes.data(), samples.size() * sizeof(int16_t));
        for (const int16_t sample : samples) out.push_back(float(sample) / 32768.0f);
    }
    return out;
}

static int32_t follow_guest(AeroMusicChange change, int32_t volume = MUSIC_FULL_VOLUME) {
    const AeroMusicState guest = {change, SONG_RUSHING_WIND, 1, 0.0f};
    return aero_music_bus_volume(&guest, volume);
}

static void set_volume(const char* name, const char* value) {
    set_environment(name, value);
    aero_settings_reload();
}

static void test_buses() {
    for (const char* name : {"AERO_VOLUME_MUSIC", "AERO_VOLUME_SFX", "AERO_VOLUME_ENGINE", "AERO_VOLUME_ANNOUNCER"})
        set_environment(name, nullptr);
    aero_settings_reload();
    for (uint32_t slot = 0; slot < 7; ++slot)
        for (uint32_t sound = 0; sound <= SOUND_MOVE_CURSOR; ++sound)
            require(aero_effect_bus_volume(slot, sound, 0x6E15) == 0x6E15, "full buses must keep the original volume");
    require(follow_guest(AERO_MUSIC_KEEP, 0x6E15) == 0x6E15, "a full music bus must keep the original volume");
    set_volume("AERO_VOLUME_ENGINE", "0");
    require(aero_effect_bus_volume(0, SOUND_FIRST_ENGINE + 9, 1000) == 0 &&
            aero_effect_bus_volume(4, SOUND_FIRST_ENGINE, 1000) == 0, "engines and their echoes must use the engine bus");
    require(aero_effect_bus_volume(2, SOUND_FIRST_FRICTION, 1000) == 1000 && aero_effect_bus_volume(6, SOUND_GO, 1000) == 1000,
            "the engine bus must leave other sounds alone");
    set_volume("AERO_VOLUME_ANNOUNCER", "50");
    require(aero_effect_bus_volume(6, SOUND_GO, 1000) == 500 && aero_effect_bus_volume(6, SOUND_MOVE_CURSOR, 1000) == 1000,
            "the announcer bus must cover speech only");
    set_volume("AERO_VOLUME_SFX", "25");
    require(aero_effect_bus_volume(2, SOUND_DRIFT_DASH, 1000) == 250 && aero_effect_bus_volume(6, SOUND_MOVE_CURSOR, 1000) == 250,
            "the effects bus must cover the remaining sounds");
    set_volume("AERO_VOLUME_MUSIC", "10");
    require(follow_guest(AERO_MUSIC_KEEP, 1000) == 100, "the music bus must scale the original song");
    for (const char* name : {"AERO_VOLUME_MUSIC", "AERO_VOLUME_SFX", "AERO_VOLUME_ENGINE", "AERO_VOLUME_ANNOUNCER"})
        set_environment(name, nullptr);
    aero_settings_reload();
}

static void test_device(const fs::path& root, SDL_AudioFormat format) {
    device_format = format;
    write_wav(root / "concert.wav", 44100, 1.0, tone(440.0, 0.8));
    const auto pack = make_pack(root / "device", "pack", R"({"schema":1,"tracks":{"RUSHING_WIND":"../concert.wav"}})");
    std::string error;
    require(!music::read_pack(pack, error), "a pack must not reach outside its folder");
    fs::copy_file(root / "concert.wav", pack / "concert.wav", fs::copy_options::overwrite_existing);
    std::ofstream(pack / music::kManifestName) << R"({"schema":1,"tracks":{"RUSHING_WIND":{"file":"concert.wav","gain_db":0}}})";

    set_environment("AERO_HEADLESS", "0");
    ultramodern::audio_callbacks_t callbacks{};
    aero::audio::get_callbacks(&callbacks);
    aero::audio::init(kRate);
    callbacks.set_frequency(22050);
    aero::audio::set_master_gain(1.0f);
    const auto untouched = energy(play_through_device(callbacks, 2000.0, 8000.0, 60), 2000.0, kRate);

    music::select_pack(pack.string());
    music::start();
    require(follow_guest(AERO_MUSIC_PLAY) == 0, "the original song must be silent while a track replaces it");
    require(settles([&] {
        follow_guest(AERO_MUSIC_KEEP);
        return energy(play_through_device(callbacks, 2000.0, 0.0, 4), 440.0, kRate) > 0.1;
    }), "the track never reached the device");
    auto heard = play_through_device(callbacks, 2000.0, 0.0, 60);
    require(peak_frequency(heard) == 440.0, "the track must reach the device at 440 Hz");
    heard = play_through_device(callbacks, 2000.0, 8000.0, 60);
    const double effects = energy(heard, 2000.0, kRate);
    require(energy(heard, 440.0, kRate) > 0.3 && effects > untouched * 0.95, "music and effects must mix");

    set_volume("AERO_VOLUME_MUSIC", "0");
    require(follow_guest(AERO_MUSIC_KEEP) == 0, "a muted track must not bring back the original");
    play_through_device(callbacks, 2000.0, 8000.0, 4);
    heard = play_through_device(callbacks, 2000.0, 8000.0, 60);
    require(energy(heard, 440.0, kRate) < 0.0001, "a zero music volume must silence the track");
    require(energy(heard, 2000.0, kRate) > untouched * 0.95, "a zero music volume must leave effects alone");
    set_volume("AERO_VOLUME_MUSIC", nullptr);
    follow_guest(AERO_MUSIC_KEEP);

    aero::audio::set_master_gain(0.0f);
    play_through_device(callbacks, 2000.0, 8000.0, 4);
    for (const float sample : play_through_device(callbacks, 2000.0, 8000.0, 10)) require(sample == 0.0f, "mute must silence everything");
    aero::audio::set_master_gain(1.0f);

    play_through_device(callbacks, 440.0, 32767.0, 4);
    heard = play_through_device(callbacks, 440.0, 32767.0, 200);
    for (const float sample : heard) require(std::fabs(sample) <= 1.0f, "loud mixes must stay in range");
    require(largest_step(heard) < 0.25f, "loud mixes must saturate without wrapping");

    aero::audio::set_suspended(true);
    require(play_through_device(callbacks, 440.0, 1000.0, 4).empty(), "suspension must stop the music too");
    aero::audio::set_suspended(false);

    music::select_pack("");
    require(follow_guest(AERO_MUSIC_KEEP) == MUSIC_FULL_VOLUME, "the original song must return without a pack");
    play_through_device(callbacks, 2000.0, 0.0, 30);
    const auto again = play_through_device(callbacks, 2000.0, 8000.0, 60);
    require(std::fabs(energy(again, 2000.0, kRate) - untouched) < untouched * 0.05,
            "removing a pack must restore the plain mix");
    aero::audio::shutdown();
}

static void test_contention(const fs::path& root) {
    device_format = AUDIO_S16LSB;
    ultramodern::audio_callbacks_t callbacks{};
    aero::audio::get_callbacks(&callbacks);
    aero::audio::init(kRate);
    callbacks.set_frequency(22050);
    music::select_pack((root / "device" / "pack").string());
    std::atomic<bool> done{false};
    std::vector<std::thread> threads;
    threads.emplace_back([&] {
        std::vector<int16_t> pcm(736, 5000);
        while (!done) { callbacks.queue_samples(pcm.data(), pcm.size()); callbacks.get_frames_remaining(); }
    });
    threads.emplace_back([&] {
        for (uint32_t i = 0; !done; ++i) {
            const AeroMusicState guest = {AeroMusicChange(i % 3), i % SONG_COUNT, int(i & 1), 0.0f};
            aero_music_bus_volume(&guest, int32_t(i % MUSIC_FULL_VOLUME));
            std::this_thread::yield();
        }
    });
    threads.emplace_back([&] {
        for (int i = 0; !done; ++i) {
            aero::audio::set_suspended(i % 2 == 0);
            aero::audio::set_master_gain(float(i % 3) * 0.5f);
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
    });
    threads.emplace_back([&] {
        for (int i = 0; !done; ++i) {
            music::select_pack(i % 2 == 0 ? "" : (root / "device" / "pack").string());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    std::this_thread::sleep_for(std::chrono::seconds(2));
    done = true;
    for (auto& thread : threads) thread.join();
    static int followed;
    aero_set_music_follower([](const AeroMusicState*) { return ++followed; });
    music::shutdown();
    const AeroMusicState playing = state(AERO_MUSIC_KEEP, SONG_RUSHING_WIND);
    require(aero_music_bus_volume(&playing, MUSIC_FULL_VOLUME) != 0 && followed == 0,
            "shutting down must hand the music back to the game");
    aero::audio::shutdown();
}

int main(int argc, char** argv) {
    require(argc == 2, "usage: test_music_pack FIXTURES");
    const fs::path fixtures = argv[1];
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path root = fs::temp_directory_path() / ("aero-music-pack-test-" + std::to_string(stamp));
    fs::create_directories(root);
    test_manifests(root);
    test_formats(fixtures);
    test_corrupt_files(root, fixtures);
    test_loops(root);
    test_switching(root);
    test_buses();
    test_device(root, AUDIO_S16LSB);
    test_device(root, AUDIO_F32SYS);
    test_contention(root);
    std::error_code ec;
    fs::remove_all(root, ec);
    std::puts("PASS music packs and audio buses");
}
