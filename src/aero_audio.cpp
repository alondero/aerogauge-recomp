
#include "aero_audio.h"

#include <SDL.h>
#include <ultramodern/ultramodern.hpp>
#include "recomp.h"

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#include "aero_log.h"

namespace {

SDL_AudioDeviceID g_dev = 0;
SDL_AudioSpec     g_obtained{};
uint32_t         g_desired_rate = 0;
SDL_AudioStream*  g_stream = nullptr;
uint32_t          g_stream_src_rate = 0;
uint64_t          g_stream_generation = 0;
uint64_t          g_generation = 0;
bool              g_suspended = false;
bool              g_playback_started = false;
uint32_t          g_playback_rebuffers = 0;
bool              g_playback_stats = false;
std::atomic<bool> g_device_opened{false};
std::atomic<bool> g_init_logged{false};
std::atomic<bool> g_first_hit_logged{false};
std::atomic<bool> g_first_nonsilent_logged{false};

std::atomic<float> g_master_gain{1.0f};

std::mutex g_lifecycle_mtx;
std::mutex g_state_mtx;
std::mutex g_stream_mtx;

constexpr size_t kMaxAiSamples = (256u * 1024u) / sizeof(int16_t);

void ai_fifo_queue_locked(size_t stereo_frames);

bool drop_oversize(size_t sample_count) {
    if (sample_count <= kMaxAiSamples) {
        return false;
    }
    static std::atomic<bool> s_oversize_logged{false};
    bool exp = false;
    if (s_oversize_logged.compare_exchange_strong(exp, true)) {
        AERO_LOG_WARN("probe", "audio: dropped oversize submit (%zu samples > AI max)\n",
                     sample_count);
    }
    return true;
}

void log_opened_once(const SDL_AudioSpec& obtained) {
    bool expected = false;
    if (g_init_logged.compare_exchange_strong(expected, true)) {
        AERO_LOG_INFO("probe", "audio: opened SDL2 device freq=%u fmt=%d ch=%u samples=%u\n",
                     (unsigned)obtained.freq, (int)obtained.format,
                     (unsigned)obtained.channels, (unsigned)obtained.samples);
    }
}

uint32_t playback_buffer_frames() {
    return std::max((uint32_t)g_obtained.freq / 10,
                    (uint32_t)g_obtained.samples * 3);
}

void queue_output_locked(const void* data, uint32_t bytes) {
    if (g_playback_started && SDL_GetQueuedAudioSize(g_dev) == 0) {
        SDL_PauseAudioDevice(g_dev, 1);
        g_playback_started = false;
        ++g_playback_rebuffers;
        if (g_playback_stats) {
            AERO_LOG_WARN("probe", "audio: playback starved; rebuffers=%u\n", g_playback_rebuffers);
        }
    }
    if (SDL_QueueAudio(g_dev, data, bytes) != 0) {
        AERO_LOG_WARN("probe", "audio: SDL_QueueAudio failed: %s\n", SDL_GetError());
        return;
    }
    const uint32_t frames = playback_buffer_frames();
    const uint32_t target_bytes = frames * g_obtained.channels *
                                 (SDL_AUDIO_BITSIZE(g_obtained.format) / 8);
    if (!g_playback_started && SDL_GetQueuedAudioSize(g_dev) >= target_bytes) {
        SDL_PauseAudioDevice(g_dev, 0);
        g_playback_started = true;
        if (g_playback_stats) {
            AERO_LOG_INFO("probe", "audio: playback started; rebuffers=%u\n", g_playback_rebuffers);
        }
    }
}

void queue_if_current(uint64_t generation, const void* data, uint32_t bytes) {
    std::lock_guard<std::mutex> lock(g_state_mtx);
    if (g_suspended || g_dev == 0 || generation != g_generation) return;
    queue_output_locked(data, bytes);
}

void submit(const int16_t* pcm, size_t sample_count) {
    if (pcm == nullptr || sample_count == 0) {
        return;
    }
    if (drop_oversize(sample_count)) return;
    SDL_AudioSpec obtained{};
    bool device_opened;
    uint32_t desired_rate;
    uint64_t generation;
    {
        std::lock_guard<std::mutex> lock(g_state_mtx);
        if (g_suspended) return;
        device_opened = g_device_opened.load() && g_dev != 0;
        obtained = g_obtained;
        desired_rate = g_desired_rate;
        generation = g_generation;
    }
    if (!g_first_nonsilent_logged.load() && sample_count <= kMaxAiSamples) {
        for (size_t i = 0; i < sample_count; i++) {
            if (pcm[i] != 0) {
                bool exp2 = false;
                if (g_first_nonsilent_logged.compare_exchange_strong(exp2, true)) {
                    AERO_LOG_INFO("probe", "audio: first NON-SILENT buffer (sample[%zu]=%d of %zu)\n",
                                 i, (int)pcm[i], sample_count);
                }
                break;
            }
        }
    }
    if (!device_opened) {
        return;
    }
    const uint32_t byte_count = (uint32_t)(sample_count * sizeof(int16_t));

    thread_local std::vector<int16_t> swapped;
    swapped.resize(sample_count);
    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        swapped[i + 0] = pcm[i + 1];
        swapped[i + 1] = pcm[i + 0];
    }
    if (sample_count & 1) {
        swapped[sample_count - 1] = pcm[sample_count - 1];
    }

    aero::audio::apply_master_gain(swapped.data(), sample_count,
                                   g_master_gain.load(std::memory_order_relaxed));

    const bool native_rate  = (uint32_t)obtained.freq == desired_rate;
    const bool native_fmt   = obtained.format == AUDIO_S16LSB;
    const bool native_chan  = obtained.channels == 2;
    if (native_rate && native_fmt && native_chan) {
        queue_if_current(generation, swapped.data(), byte_count);
    } else {
        std::unique_lock<std::mutex> stream_lock(g_stream_mtx);
        if (g_stream == nullptr || g_stream_src_rate != desired_rate || g_stream_generation != generation) {
            if (g_stream != nullptr) {
                SDL_FreeAudioStream(g_stream);
            }
            g_stream = SDL_NewAudioStream(AUDIO_S16LSB, 2, (int)desired_rate,
                                          obtained.format, obtained.channels,
                                          obtained.freq);
            g_stream_src_rate = desired_rate;
            g_stream_generation = generation;
            if (g_stream == nullptr) {
                AERO_LOG_ERROR("probe", "audio: SDL_NewAudioStream failed: %s\n",
                             SDL_GetError());
            }
        }
        if (g_stream == nullptr) {
            stream_lock.unlock();
            queue_if_current(generation, swapped.data(), byte_count);
            return;
        }
        if (SDL_AudioStreamPut(g_stream, swapped.data(), (int)byte_count) != 0) {
            AERO_LOG_WARN("probe", "audio: SDL_AudioStreamPut failed: %s\n", SDL_GetError());
            return;
        }
        const int avail = SDL_AudioStreamAvailable(g_stream);
        if (avail > 0) {
            thread_local std::vector<uint8_t> out;
            out.resize((size_t)avail);
            const int got = SDL_AudioStreamGet(g_stream, out.data(), avail);
            stream_lock.unlock();
            if (got > 0) {
                queue_if_current(generation, out.data(), (Uint32)got);
            }
        }
    }

    bool expected = false;
    if (g_first_hit_logged.compare_exchange_strong(expected, true)) {
        const uint32_t frames = (uint32_t)(sample_count / 2);
        AERO_LOG_INFO("probe", "audio: first osAiSetNextBuffer routed (%u samples, %u frames)\n",
                     (unsigned)sample_count, (unsigned)frames);
    }
}

void queue_samples(int16_t* pcm, size_t sample_count) {
    if (pcm == nullptr || drop_oversize(sample_count)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_state_mtx);
        if (!g_suspended) ai_fifo_queue_locked(sample_count / 2);
    }
    static int rms_probe = -1;
    if (rms_probe < 0) rms_probe = (std::getenv("AERO_AUDIO_RMS") != nullptr) ? 1 : 0;
    if (rms_probe == 1) {
        static uint64_t acc = 0, n = 0, block = 0;
        for (size_t i = 0; i < sample_count; i++) {
            int64_t s = pcm[i];
            acc += (uint64_t)(s * s);
            n++;
        }
        if (n >= 44100) {
            double rms = n ? __builtin_sqrt((double)acc / (double)n) : 0.0;
            AERO_LOG_DEBUG("rms", "t=%llus rms=%.0f\n", (unsigned long long)block, rms);
            block++;
            acc = 0;
            n = 0;
        }
    }
    submit(pcm, sample_count);
}

std::chrono::steady_clock::time_point g_ai_fifo_end{};

void ai_fifo_queue_locked(size_t stereo_frames) {
    if (g_desired_rate == 0) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (g_ai_fifo_end < now) {
        g_ai_fifo_end = now;
    }
    g_ai_fifo_end += std::chrono::nanoseconds(
        (uint64_t)stereo_frames * 1'000'000'000ull / g_desired_rate);
}

size_t get_frames_remaining() {
    std::lock_guard<std::mutex> lock(g_state_mtx);
    if (g_suspended || g_desired_rate == 0) {
        return 0;
    }
    if (g_device_opened.load() && g_dev != 0) {
        // Convert obtained-device bytes to guest stereo frames. Reserve host
        // buffering separately so SDL callback/resampler bursts do not starve
        // playback or make the guest throttle while the host queue is empty.
        const uint32_t bytes_per_frame = g_obtained.channels *
                                        (SDL_AUDIO_BITSIZE(g_obtained.format) / 8);
        if (bytes_per_frame == 0 || g_obtained.freq == 0) {
            return 0;
        }
        const uint32_t queued_frames = SDL_GetQueuedAudioSize(g_dev) / bytes_per_frame;
        const uint32_t reserve = playback_buffer_frames();
        const size_t remaining = queued_frames > reserve
            ? (uint64_t)(queued_frames - reserve) * g_desired_rate / g_obtained.freq
            : 0;
        // func_80001CA0 subtracts this from a one-VI target, aligns with 0xFFF0,
        // then clamps to its minimum. A large SDL batch can underflow that
        // subtraction BEFORE the clamp. One VI already selects the minimum;
        // reporting more adds no backpressure and can request a garbage task.
        return std::min(remaining, (size_t)g_desired_rate / 60);
    }
    const auto now = std::chrono::steady_clock::now();
    if (g_ai_fifo_end <= now) {
        return 0;
    }
    const uint64_t ns = (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
        g_ai_fifo_end - now).count();
    const size_t remaining = (size_t)(ns * g_desired_rate / 1'000'000'000ull);
    return std::min(remaining, (size_t)g_desired_rate / 60);
}

void set_frequency(uint32_t freq) {
    std::lock_guard<std::mutex> lock(g_state_mtx);
    if (freq != g_desired_rate) {
        AERO_LOG_DEBUG("probe", "audio: set_frequency %u -> %u\n", g_desired_rate, freq);
    }
    if (freq != g_desired_rate) ++g_generation;
    g_desired_rate = freq;
}

}

namespace aero::audio {

void init(uint32_t desired_sample_rate) {
    std::lock_guard<std::mutex> lifecycle(g_lifecycle_mtx);
    uint32_t requested_rate;
    {
        std::lock_guard<std::mutex> lock(g_state_mtx);
        if (g_device_opened.load()) return;
        g_desired_rate = desired_sample_rate ? desired_sample_rate : 48000;
        requested_rate = g_desired_rate;
    }

    {
        const char* headless = std::getenv("AERO_HEADLESS");
        if (headless && headless[0] && headless[0] != '0') {
            AERO_LOG_INFO("probe", "audio: headless -- no SDL device (ideal-drain sink)\n");
            return;
        }
    }

#if defined(_WIN32)
    SDL_setenv("SDL_AUDIODRIVER", "wasapi", true);
#endif

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        AERO_LOG_ERROR("probe", "audio: SDL_InitSubSystem(SDL_INIT_AUDIO) failed: %s\n",
                     SDL_GetError());
        return;
    }

    SDL_AudioSpec want{};
    want.freq     = (int)requested_rate;
    want.format   = AUDIO_S16LSB;
    want.channels = 2;
    want.samples  = 0x100;
    want.callback = nullptr;

    SDL_AudioSpec obtained{};
    const SDL_AudioDeviceID opened = SDL_OpenAudioDevice(nullptr, 0,
                                &want, &obtained,
                                SDL_AUDIO_ALLOW_ANY_CHANGE);
    if (opened == 0) {
        AERO_LOG_ERROR("probe", "audio: SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
        return;
    }
    std::lock_guard<std::mutex> lock(g_state_mtx);
    g_dev = opened;
    g_obtained = obtained;
    ++g_generation;
    g_playback_started = false;
    g_playback_rebuffers = 0;
    g_playback_stats = std::getenv("AERO_AUDIO_STATS") != nullptr;
    g_device_opened.store(true);
    log_opened_once(obtained);
}

void get_callbacks(ultramodern::audio_callbacks_t* out) {
    out->queue_samples        = &queue_samples;
    out->get_frames_remaining = &get_frames_remaining;
    out->set_frequency        = &set_frequency;
}

void set_suspended(bool suspended) {
    std::lock_guard<std::mutex> lock(g_state_mtx);
    if (g_suspended == suspended) return;
    g_suspended = suspended;
    ++g_generation;
    g_ai_fifo_end = {};
    g_playback_started = false;
    if (g_dev != 0) {
        SDL_PauseAudioDevice(g_dev, 1);
        SDL_ClearQueuedAudio(g_dev);
    }
}

void shutdown() {
    std::lock_guard<std::mutex> lifecycle(g_lifecycle_mtx);
    SDL_AudioDeviceID detached;
    {
        std::lock_guard<std::mutex> lock(g_state_mtx);
        detached = g_dev;
        g_dev = 0;
        ++g_generation;
        g_device_opened.store(false);
        g_playback_started = false;
        g_ai_fifo_end = {};
    }
    if (detached != 0) SDL_CloseAudioDevice(detached);
    std::lock_guard<std::mutex> stream_lock(g_stream_mtx);
    if (g_stream != nullptr) SDL_FreeAudioStream(g_stream);
    g_stream = nullptr;
    g_stream_src_rate = 0;
}

void set_master_gain(float gain) {
    if (!(gain >= 0.0f)) {
        gain = 0.0f;
    }
    if (gain > 1.0f) {
        gain = 1.0f;
    }
    const float previous = g_master_gain.exchange(gain, std::memory_order_relaxed);
    if ((previous <= 0.0f) != (gain <= 0.0f)) {
        AERO_LOG_INFO("probe", "audio: %s (gain %.3f)\n",
                     gain <= 0.0f ? "muted" : "unmuted", (double)gain);
    }
}

float master_gain() {
    return g_master_gain.load(std::memory_order_relaxed);
}

int16_t scale_sample(int16_t sample, float gain) {
    if (gain >= 1.0f) {
        return sample;
    }
    if (gain <= 0.0f) {
        return 0;
    }
    const long scaled = std::lround(static_cast<double>(sample) *
                                    static_cast<double>(gain));
    if (scaled > 32767) {
        return 32767;
    }
    if (scaled < -32768) {
        return -32768;
    }
    return static_cast<int16_t>(scaled);
}

void apply_master_gain(int16_t* samples, size_t count, float gain) {
    if (samples == nullptr || count == 0) {
        return;
    }
    if (gain >= 1.0f) {
        return;
    }
    if (gain <= 0.0f) {
        std::memset(samples, 0, count * sizeof(int16_t));
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        samples[i] = scale_sample(samples[i], gain);
    }
}

}
