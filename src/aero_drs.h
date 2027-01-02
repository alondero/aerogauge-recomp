#ifndef AERO_DRS_H
#define AERO_DRS_H

namespace aero::drs {

struct Limits {
    double target_ms = 1000.0 / 60.0;
    float minimum = 0.60f;
    float maximum = 1.00f;
};

struct FrameCost {
    double total_ms = 0.0;
    double gpu_ms = 0.0;
};

inline constexpr float kStep = 0.05f;
inline constexpr int kSlowFrames = 3;
inline constexpr int kFastFrames = 30;
inline constexpr int kLongestWait = 480;
inline constexpr int kStallFrames = 4;
inline constexpr double kSlowLimit = 1.08;
inline constexpr double kFastLimit = 0.85;
inline constexpr double kGoal = 0.94;
inline constexpr double kGpuShare = 0.40;
inline constexpr double kStall = 4.0;

class Controller {
public:
    float observe(const FrameCost& cost, const Limits& limits);
    void hold();
    void reset();
    float scale() const { return scale_; }

private:
    struct Streak {
        int frames = 0;
        double total_ms = 0.0;
        double gpu_ms = 0.0;

        void add(const FrameCost& cost);
        FrameCost average() const;
    };

    void set_scale(float scale);
    void slow_down(const Limits& limits);
    void speed_up(const Limits& limits);

    float scale_ = 1.0f;
    Streak slow_;
    Streak fast_;
    int stalls_ = 0;
    int wait_ = kFastFrames;
    int since_raise_ = kLongestWait;
};

}

#endif
