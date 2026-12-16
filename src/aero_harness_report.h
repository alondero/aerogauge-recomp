#ifndef AERO_HARNESS_REPORT_H
#define AERO_HARNESS_REPORT_H

#include <string>

namespace aero::harness {

struct Snapshot {
    int threads = 0;
    int vis = 0;
    bool first_vi = false;
    int max_state = 0;
    int swaps = 0;
    int loaded_track = 0;
};

struct WarpReport {
    bool requested = false;
    bool applied = false;
    bool failed = false;
    int track = 0;
    int craft = 0;
};

struct Outcome {
    std::string reason;
    int exit_code = 0;
};

Outcome finalize_outcome(const char* reason, int exit_code);
void write_result(const Snapshot& snapshot, const WarpReport& warp, const Outcome& outcome);

}

#endif
