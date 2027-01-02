// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef AERO_AUDIO_H
#define AERO_AUDIO_H

#include <cstddef>
#include <cstdint>

namespace ultramodern {
struct audio_callbacks_t;
}

namespace aero::audio {

void init(uint32_t desired_sample_rate);

void get_callbacks(ultramodern::audio_callbacks_t* out);

void shutdown();

void set_suspended(bool suspended);
uint32_t playback_rebuffers();

using MusicSource = bool (*)(float* stereo, size_t frames, uint32_t rate);

void set_music_source(MusicSource source);
float soft_limit(float sample);

void set_master_gain(float gain);
float master_gain();

int16_t scale_sample(int16_t sample, float gain);

void apply_master_gain(int16_t* samples, size_t count, float gain);

}

#endif
