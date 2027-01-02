#include "aero_drs.h"

#include <algorithm>
#include <cmath>

namespace aero::drs {
namespace {

float quantized(double scale) { return float(std::floor(scale / kStep + 1e-4) * kStep); }

FrameCost cost_at(const FrameCost& cost, double ratio) {
    const double gpu = cost.gpu_ms * ratio * ratio;
    return {cost.total_ms - cost.gpu_ms + gpu, gpu};
}

}

void Controller::Streak::add(const FrameCost& cost) {
    ++frames;
    total_ms += cost.total_ms;
    gpu_ms += cost.gpu_ms;
}

FrameCost Controller::Streak::average() const {
    const double count = std::max(frames, 1);
    return {total_ms / count, gpu_ms / count};
}

void Controller::hold() {
    slow_ = {};
    fast_ = {};
    stalls_ = 0;
}

void Controller::reset() { *this = {}; }

void Controller::set_scale(float scale) {
    scale_ = scale;
    slow_ = {};
    fast_ = {};
}

void Controller::slow_down(const Limits& limits) {
    const FrameCost cost = slow_.average();
    if (since_raise_ < kLongestWait) wait_ = std::min(wait_ * 2, kLongestWait);
    if (cost.gpu_ms < cost.total_ms * kGpuShare) {
        slow_ = {};
        return;
    }
    const double fixed = cost.total_ms - cost.gpu_ms;
    const double spare = std::max(limits.target_ms * kGoal - fixed, 0.0);
    const double ratio = std::clamp(std::sqrt(spare / cost.gpu_ms), 0.75, 1.0);
    const float wanted = std::min(quantized(scale_ * ratio), scale_ - kStep);
    set_scale(std::max(wanted, limits.minimum));
}

void Controller::speed_up(const Limits& limits) {
    const float wanted = std::min(quantized(scale_ + kStep), limits.maximum);
    const FrameCost predicted = cost_at(fast_.average(), wanted / scale_);
    fast_ = {};
    if (predicted.total_ms > limits.target_ms * kGoal) return;
    set_scale(wanted);
    since_raise_ = 0;
}

float Controller::observe(const FrameCost& cost, const Limits& limits) {
    scale_ = std::clamp(scale_, limits.minimum, std::max(limits.maximum, limits.minimum));
    const bool is_measured = cost.total_ms > 0.0 && std::isfinite(cost.total_ms) && std::isfinite(cost.gpu_ms);
    if (!is_measured || !(limits.target_ms > 0.0)) return scale_;
    if (cost.total_ms > limits.target_ms * kStall && ++stalls_ < kStallFrames) return scale_;
    if (cost.total_ms <= limits.target_ms * kStall) stalls_ = 0;
    if (since_raise_ < kLongestWait && ++since_raise_ == kLongestWait) wait_ = kFastFrames;

    const FrameCost sample{cost.total_ms, std::clamp(cost.gpu_ms, 0.0, cost.total_ms)};
    if (sample.total_ms > limits.target_ms * kSlowLimit) {
        fast_ = {};
        slow_.add(sample);
        if (slow_.frames >= kSlowFrames && scale_ > limits.minimum) slow_down(limits);
    } else {
        slow_ = {};
        if (sample.total_ms >= limits.target_ms * kFastLimit) {
            fast_ = {};
            return scale_;
        }
        fast_.add(sample);
        if (fast_.frames >= wait_ && scale_ < limits.maximum) speed_up(limits);
    }
    return scale_;
}

}
