#undef NDEBUG
#include <cassert>
#include <chrono>
#include <filesystem>
#include <string>

#include "aero_controller_db.h"

int main() {
    using aero::controller_db::candidate_paths;
    using aero::controller_db::kDatabaseFilename;

    assert(std::string(kDatabaseFilename) == "gamecontrollerdb.txt");

    assert(candidate_paths({}, {}).empty());

    const auto tmp = std::filesystem::temp_directory_path() /
                     ("aero-controller-db-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto exe_dir = tmp / "exe";
    const auto data_dir = tmp / "data";
    std::filesystem::create_directories(exe_dir);
    std::filesystem::create_directories(data_dir);

    {
        const auto paths = candidate_paths(data_dir, {});
        assert(paths.size() == 1);
        assert(paths[0] == data_dir / kDatabaseFilename);
    }

    {
        const auto paths = candidate_paths(data_dir, exe_dir);
        assert(paths.size() == 2);
        assert(paths[0] == exe_dir / kDatabaseFilename);
        assert(paths[1] == data_dir / kDatabaseFilename);
    }

    {
        const auto exe_with_slash = exe_dir / "";
        const auto paths = candidate_paths(exe_dir, exe_with_slash);
        assert(paths.size() == 1);
    }

    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    return 0;
}
