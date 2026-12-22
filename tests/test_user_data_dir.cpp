#undef NDEBUG
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "aero_paths.h"

int main() {
    using aero::paths::kAppFolderName;
    using aero::paths::app_data_dir;
    using aero::paths::renderer_storage;

    assert(!aero::paths::from_utf8(""));
    const auto ascii = aero::paths::from_utf8("packs with spaces/test.rtz");
    assert(ascii && *ascii == std::filesystem::path("packs with spaces/test.rtz"));
    const std::u8string unicode = u8"packs/\u65e5\u672c\U0001f3ce/pack.rtz";
    const std::string unicode_bytes(reinterpret_cast<const char*>(unicode.data()), unicode.size());
    const auto decoded = aero::paths::from_utf8(unicode_bytes);
    assert(decoded && *decoded == std::filesystem::path(unicode));
    for (const auto& malformed : {std::string("\xff\xfe"), std::string("\xe2\x82"),
                                 std::string("\x80"), std::string("\xc0\xaf"),
                                 std::string("\xed\xa0\x80")}) {
        const auto path = aero::paths::from_utf8(malformed);
#if defined(_WIN32)
        assert(!path && "unconvertible input must be skipped without throwing");
#else
        assert(path && path->native() == malformed);
#endif
    }
    assert(aero::paths::from_utf8(unicode_bytes) == decoded);

    assert(std::string(kAppFolderName) == "AeroGaugeRecomp");

    const auto storage = renderer_storage();
    assert(std::string(storage.app_id) == kAppFolderName);
    assert(!storage.detect_data_path);
    assert(storage.data_path == app_data_dir());

    const auto tmp = std::filesystem::temp_directory_path() /
                     ("aero-user-data-dir-" + std::to_string(
                          std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto executable_dir = tmp / "install";
    const auto override_dir = tmp / "launcher data";
    std::filesystem::create_directories(executable_dir);
    aero::paths::configure_data_root(std::nullopt, executable_dir);
    {
        std::error_code ec;
        assert(!std::filesystem::exists(executable_dir / "portable.txt", ec));
        const auto dir = app_data_dir();
        assert(dir.filename() == kAppFolderName);
    }
    {
        std::ofstream marker(executable_dir / "portable.txt");
        marker << '\n';
    }
    assert(app_data_dir() == executable_dir / "recompdata");
    aero::paths::configure_data_root(override_dir, executable_dir);
    assert(app_data_dir() == override_dir);
    aero::paths::configure_data_root(std::nullopt, std::nullopt);
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    return 0;
}
