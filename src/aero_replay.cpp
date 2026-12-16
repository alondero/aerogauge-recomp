#include "aero_replay.h"

#include <algorithm>
#include <fstream>
#include <set>
#include <utility>

namespace aero::replay {
namespace {

constexpr std::int64_t max_trace_frames = 10000000;

struct Value {
    enum class Kind { string, integer } kind = Kind::integer;
    std::string string;
    std::int64_t integer = 0;
};

using Object = std::vector<std::pair<std::string, Value>>;

class Parser {
public:
    explicit Parser(const std::string& input) : input_(input) {}

    bool parse(Object& output) {
        whitespace();
        if (!consume('{')) return false;
        whitespace();
        if (consume('}')) {
            whitespace();
            return position_ == input_.size();
        }
        std::set<std::string> keys;
        while (true) {
            std::string key;
            if (!string_value(key) || !keys.insert(key).second) return false;
            whitespace();
            if (!consume(':')) return false;
            whitespace();
            Value value;
            if (peek() == '"') {
                value.kind = Value::Kind::string;
                if (!string_value(value.string)) return false;
            } else {
                value.kind = Value::Kind::integer;
                if (!integer_value(value.integer)) return false;
            }
            output.emplace_back(std::move(key), value);
            whitespace();
            if (consume('}')) break;
            if (!consume(',')) return false;
            whitespace();
        }
        whitespace();
        return position_ == input_.size();
    }

private:
    char peek() const {
        return position_ < input_.size() ? input_[position_] : '\0';
    }

    void whitespace() {
        while (position_ < input_.size() &&
               (input_[position_] == ' ' || input_[position_] == '\t' || input_[position_] == '\r')) {
            ++position_;
        }
    }

    bool consume(char expected) {
        if (peek() != expected) return false;
        ++position_;
        return true;
    }

    bool string_value(std::string& output) {
        if (!consume('"')) return false;
        output.clear();
        while (position_ < input_.size()) {
            const char ch = input_[position_++];
            if (ch == '"') return true;
            if (static_cast<unsigned char>(ch) < 0x20) return false;
            if (ch != '\\') {
                output.push_back(ch);
                continue;
            }
            if (position_ >= input_.size()) return false;
            const char escape = input_[position_++];
            switch (escape) {
                case '"': output.push_back('"'); break;
                case '\\': output.push_back('\\'); break;
                case '/': output.push_back('/'); break;
                case 'b': output.push_back('\b'); break;
                case 'f': output.push_back('\f'); break;
                case 'n': output.push_back('\n'); break;
                case 'r': output.push_back('\r'); break;
                case 't': output.push_back('\t'); break;
                default: return false;
            }
        }
        return false;
    }

    bool integer_value(std::int64_t& output) {
        const std::size_t start = position_;
        if (peek() == '-') ++position_;
        if (position_ >= input_.size() || input_[position_] < '0' || input_[position_] > '9') return false;
        while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
        if (position_ < input_.size() &&
            (input_[position_] == '.' || input_[position_] == 'e' || input_[position_] == 'E')) {
            return false;
        }
        try {
            output = std::stoll(input_.substr(start, position_ - start));
        } catch (...) {
            return false;
        }
        return true;
    }

    const std::string& input_;
    std::size_t position_ = 0;
};

const Value* field(const Object& object, const std::string& name) {
    const auto it = std::find_if(object.begin(), object.end(), [&](const auto& entry) {
        return entry.first == name;
    });
    return it == object.end() ? nullptr : &it->second;
}

bool exact_keys(const Object& object, std::initializer_list<const char*> keys) {
    if (object.size() != keys.size()) return false;
    return std::all_of(keys.begin(), keys.end(), [&](const char* key) {
        return field(object, key) != nullptr;
    });
}

bool string_field(const Object& object, const char* key, const char* expected) {
    const Value* value = field(object, key);
    return value && value->kind == Value::Kind::string && value->string == expected;
}

bool integer_field(const Object& object, const char* key, std::int64_t minimum,
                   std::int64_t maximum, std::int64_t& output) {
    const Value* value = field(object, key);
    if (!value || value->kind != Value::Kind::integer || value->integer < minimum ||
        value->integer > maximum) {
        return false;
    }
    output = value->integer;
    return true;
}

}

Trace::Trace(std::vector<InputFrame> frames) : frames_(std::move(frames)) {}

std::size_t Trace::total_frames() const {
    return frames_.size();
}

bool Trace::frame_at(std::size_t index, InputFrame& output) const {
    if (index >= frames_.size()) return false;
    output = frames_[index];
    return true;
}

LoadResult load_trace(const std::filesystem::path& path) {
    LoadResult result;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        result.error = "cannot open input trace";
        return result;
    }

    std::vector<InputFrame> frames;
    std::string line;
    std::size_t line_number = 0;
    bool header_seen = false;
    bool end_seen = false;
    std::int64_t declared_end_frames = 0;
    const auto fail = [&](const std::string& error) {
        result.error = "line " + std::to_string(line_number) + ": " + error;
    };

    while (std::getline(input, line)) {
        ++line_number;
        Object object;
        if (!Parser(line).parse(object)) {
            fail("record is not a flat JSON object with string and integer values");
            return result;
        }
        const Value* type = field(object, "type");
        if (!type) {
            fail("record is missing type");
            return result;
        }
        if (type->kind != Value::Kind::string) {
            fail("record type must be a string");
            return result;
        }
        if (!header_seen) {
            if (type->string != "header" ||
                !exact_keys(object, {"type", "format", "version", "clock", "ports"}) ||
                !string_field(object, "format", "aero-input-trace") ||
                !string_field(object, "clock", "input-read")) {
                fail("invalid input trace header");
                return result;
            }
            std::int64_t version = 0;
            std::int64_t ports = 0;
            if (!integer_field(object, "version", 1, 1, version) ||
                !integer_field(object, "ports", 1, 1, ports)) {
                fail("unsupported input trace version or port count");
                return result;
            }
            header_seen = true;
            continue;
        }
        if (end_seen) {
            fail("record appears after end");
            return result;
        }
        if (type->string == "run") {
            if (!exact_keys(object, {"type", "frames", "buttons", "stick_x", "stick_y"})) {
                fail("invalid run keys");
                return result;
            }
            std::int64_t count = 0;
            std::int64_t buttons = 0;
            std::int64_t stick_x = 0;
            std::int64_t stick_y = 0;
            if (!integer_field(object, "frames", 1, max_trace_frames, count) ||
                !integer_field(object, "buttons", 0, 0xffff, buttons) ||
                !integer_field(object, "stick_x", -80, 80, stick_x) ||
                !integer_field(object, "stick_y", -80, 80, stick_y)) {
                fail("invalid run value");
                return result;
            }
            if (frames.size() + static_cast<std::size_t>(count) > static_cast<std::size_t>(max_trace_frames)) {
                fail("input trace is too long");
                return result;
            }
            frames.insert(frames.end(), static_cast<std::size_t>(count),
                          InputFrame{static_cast<std::uint16_t>(buttons),
                                     static_cast<std::int8_t>(stick_x),
                                     static_cast<std::int8_t>(stick_y)});
            continue;
        }
        if (type->string != "end" || !exact_keys(object, {"type", "frames"})) {
            fail("unknown or invalid record");
            return result;
        }
        if (!integer_field(object, "frames", 0, max_trace_frames, declared_end_frames)) {
            fail("invalid end frame count");
            return result;
        }
        end_seen = true;
    }

    if (!header_seen) {
        result.error = "input trace is missing a header";
        return result;
    }
    if (!end_seen) {
        result.error = "input trace is missing an end record";
        return result;
    }
    if (declared_end_frames != static_cast<std::int64_t>(frames.size())) {
        result.error = "end frame count does not match run frame count";
        return result;
    }
    result.trace = std::make_unique<Trace>(std::move(frames));
    return result;
}

Recorder::Recorder(const std::filesystem::path& path) : path_(path) {
    if (path_.empty()) {
        ready_ = false;
        error_ = "recording path is empty";
    }
}

bool Recorder::ready() const {
    return ready_;
}

bool Recorder::observe(const InputFrame& frame) {
    if (!ready_ || finalized_) return false;
    if (!runs_.empty() && runs_.back().frame == frame) {
        ++runs_.back().frames;
    } else {
        runs_.push_back(PendingRun{frame, 1});
    }
    ++total_frames_;
    return true;
}

bool Recorder::finalize() {
    if (!ready_ || finalized_) return false;
    finalized_ = true;
    std::error_code error;
    const auto parent = path_.parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, error);
    if (error) {
        error_ = error.message();
        ready_ = false;
        return false;
    }
    const auto temporary = path_.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error_ = "cannot open temporary recording";
            ready_ = false;
            return false;
        }
        output << "{\"type\":\"header\",\"format\":\"aero-input-trace\",\"version\":1,"
                  "\"clock\":\"input-read\",\"ports\":1}\n";
        for (const PendingRun& run : runs_) {
            output << "{\"type\":\"run\",\"frames\":" << run.frames
                   << ",\"buttons\":" << run.frame.buttons
                   << ",\"stick_x\":" << static_cast<int>(run.frame.stick_x)
                   << ",\"stick_y\":" << static_cast<int>(run.frame.stick_y) << "}\n";
        }
        output << "{\"type\":\"end\",\"frames\":" << total_frames_ << "}\n";
        if (!output) {
            error_ = "cannot write temporary recording";
            ready_ = false;
            return false;
        }
    }
    std::filesystem::rename(temporary, path_, error);
    if (error) {
        error_ = error.message();
        ready_ = false;
        std::filesystem::remove(temporary);
        return false;
    }
    return true;
}

std::size_t Recorder::total_frames() const {
    return total_frames_;
}

const std::string& Recorder::error() const {
    return error_;
}

}
