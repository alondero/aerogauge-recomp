#include "aero_harness_report.h"

#include "aero_replay_runtime.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace aero::harness {
namespace {

std::string escape(const std::string& input) {
    std::string output;
    for (const char ch : input) {
        switch (ch) {
            case '"': output += "\\\""; break;
            case '\\': output += "\\\\"; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20) {
                    char encoded[7];
                    std::snprintf(encoded, sizeof(encoded), "\\u%04x", static_cast<unsigned>(ch));
                    output += encoded;
                } else {
                    output.push_back(ch);
                }
                break;
        }
    }
    return output;
}

const char* boolean(bool value) {
    return value ? "true" : "false";
}

bool publish(const std::filesystem::path& output, const std::string& text) {
    std::error_code error;
    if (!output.parent_path().empty()) {
        std::filesystem::create_directories(output.parent_path(), error);
        if (error) return false;
    }
    const auto temporary = output.string() + ".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) return false;
        stream << text;
        stream.flush();
        if (!stream) {
            std::filesystem::remove(temporary);
            return false;
        }
    }
    std::filesystem::rename(temporary, output, error);
    if (error) {
        std::filesystem::remove(temporary);
        return false;
    }
    return true;
}

}

Outcome finalize_outcome(const char* reason, int exit_code) {
    replay_runtime::finalize();
    const auto replay = replay_runtime::status();
    std::string effective_reason = reason ? reason : "";
    if (replay.failed) {
        exit_code = 2;
        const auto terminal = replay_runtime::terminal_reason();
        effective_reason = terminal.empty() ? "replay_failed" : terminal;
    }
    return {effective_reason, exit_code};
}

void write_result(const Snapshot& snapshot, const WarpReport& warp, const Outcome& outcome) {
    const char* value = std::getenv("AERO_HARNESS_RESULT");
    if (value == nullptr || value[0] == '\0') return;
    const auto replay = replay_runtime::status();
    std::ostringstream text;
    text << "{\n"
         << "  \"schema\": 1,\n"
         << "  \"outcome\": \"" << (outcome.exit_code == 0 ? "passed" : "failed") << "\",\n"
         << "  \"reason\": \"" << escape(outcome.reason) << "\",\n"
         << "  \"exit_code\": " << outcome.exit_code << ",\n"
         << "  \"vis\": " << snapshot.vis << ",\n"
         << "  \"swaps\": " << snapshot.swaps << ",\n"
         << "  \"max_state\": " << snapshot.max_state << ",\n"
         << "  \"loaded_track\": " << snapshot.loaded_track << ",\n"
         << "  \"warp\": {\n"
         << "    \"requested\": " << boolean(warp.requested) << ",\n"
         << "    \"applied\": " << boolean(warp.applied) << ",\n"
         << "    \"failed\": " << boolean(warp.failed) << ",\n"
         << "    \"track\": " << warp.track << ",\n"
         << "    \"craft\": " << warp.craft << "\n"
         << "  },\n"
         << "  \"replay\": {\n"
         << "    \"configured\": " << boolean(replay.configured) << ",\n"
         << "    \"recording\": " << boolean(replay.recording) << ",\n"
         << "    \"active\": " << boolean(replay.active) << ",\n"
         << "    \"complete\": " << boolean(replay.complete) << ",\n"
         << "    \"failed\": " << boolean(replay.failed) << ",\n"
         << "    \"total_frames\": " << replay.total_frames << ",\n"
         << "    \"frames_consumed\": " << replay.frames_consumed << "\n"
         << "  }\n"
         << "}\n";
    publish(value, text.str());
}

}
