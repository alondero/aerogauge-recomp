#pragma once

#include <filesystem>

namespace aero::pak {
void configure(const std::filesystem::path& path, bool enabled = true);
}
