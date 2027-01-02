#ifndef AERO_VERSION_H
#define AERO_VERSION_H

#include <string>

namespace aero::version {

inline constexpr int kMajor = 1;
inline constexpr int kMinor = 0;
inline constexpr int kPatch = 0;

inline std::string text() {
    return std::to_string(kMajor) + "." + std::to_string(kMinor) + "." + std::to_string(kPatch);
}

}

#endif
