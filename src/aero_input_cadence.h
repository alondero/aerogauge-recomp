#ifndef AERO_INPUT_CADENCE_H
#define AERO_INPUT_CADENCE_H

#include <chrono>

class AeroInputCadence {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds period{4};

    bool due(Clock::time_point now) {
        if (started && now < next) return false;
        started = true;
        next = now + period;
        return true;
    }

private:
    bool started = false;
    Clock::time_point next{};
};

#endif
