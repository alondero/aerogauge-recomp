#include "render/rt64_shader_cache_file.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using File = RT64::ShaderCacheFile;
using Result = RT64::ShaderCacheFile::Result;

static constexpr uint32_t kDescriptionSize = 20;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static std::vector<uint8_t> read_all(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

static void write_all(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}

static RT64::ShaderCacheKey sample_key() {
    RT64::ShaderCacheKey key;
    key.graphicsAPI = 1;
    key.vendor = 0x10DE;
    key.device = File::hashText("Example GPU");
    key.driverVersion = 0x8D400000;
    key.shaderLibrary = 0x1234567890ABCDEF;
    key.sampleCount = 4;
    return key;
}

static RT64::ShaderCacheContents sample_contents() {
    RT64::ShaderCacheContents contents;
    for (uint32_t i = 0; i < kDescriptionSize * 7; ++i) contents.descriptions.push_back(uint8_t(i * 31));
    for (uint32_t i = 0; i < 3000; ++i) contents.pipelines.push_back(uint8_t(i * 17 + i / 256));
    return contents;
}

static Result load(const std::filesystem::path& path, const RT64::ShaderCacheKey& key,
                   RT64::ShaderCacheContents& contents) {
    return File::load(path, key, kDescriptionSize, contents);
}

static void require_rejected(const std::filesystem::path& path, const RT64::ShaderCacheKey& key, Result expected,
                             const char* message) {
    RT64::ShaderCacheContents contents = sample_contents();
    require(load(path, key, contents) == expected, message);
    require(contents.descriptions.empty() && contents.pipelines.empty(), "a rejected cache yields nothing");
}

static void check_round_trip(const std::filesystem::path& path) {
    const auto key = sample_key();
    require_rejected(path, key, Result::Missing, "a first launch has no cache");

    const auto saved = sample_contents();
    require(File::save(path, key, kDescriptionSize, saved), "the cache directory is created on demand");
    RT64::ShaderCacheContents loaded;
    require(load(path, key, loaded) == Result::Loaded, "a saved cache loads");
    require(loaded.descriptions == saved.descriptions && loaded.pipelines == saved.pipelines,
            "a saved cache returns the same bytes");

    const RT64::ShaderCacheContents nothing;
    require(File::save(path, key, kDescriptionSize, nothing), "an empty cache can be saved");
    require(load(path, key, loaded) == Result::Loaded && loaded.descriptions.empty(), "an empty cache loads");
}

static void check_atomic_write(const std::filesystem::path& path) {
    const auto key = sample_key();
    require(File::save(path, key, kDescriptionSize, sample_contents()), "the cache is saved");
    const auto before = read_all(path);
    const auto files = [&] {
        return std::distance(std::filesystem::directory_iterator(path.parent_path()), std::filesystem::directory_iterator());
    };
    require(files() == 1, "no temporary file is left behind");

    require(!File::save(path / "below-a-file.bin", key, kDescriptionSize, {}), "a write that cannot start is reported");
    const auto blocked = path.parent_path() / "blocked.bin";
    std::filesystem::create_directories(blocked / "occupied");
    require(!File::save(blocked, key, kDescriptionSize, sample_contents()), "a file that cannot be replaced is reported");
    require(files() == 2, "a failed write removes its temporary file");
    std::filesystem::remove_all(blocked);
    require(read_all(path) == before, "a failed write leaves the previous cache untouched");

    const auto previous = std::filesystem::current_path();
    std::filesystem::current_path(path.parent_path());
    const bool is_saved = File::save("relative.bin", key, kDescriptionSize, sample_contents());
    std::filesystem::current_path(previous);
    require(is_saved, "a file name without a directory is saved");
    std::filesystem::remove(path.parent_path() / "relative.bin");

    RT64::ShaderCacheContents partial = sample_contents();
    partial.descriptions.pop_back();
    require(!File::save(path, key, kDescriptionSize, partial), "a partial description is never written");
    require(read_all(path) == before, "a refused write leaves the previous cache untouched");
}

static void check_damage(const std::filesystem::path& path) {
    const auto key = sample_key();
    require(File::save(path, key, kDescriptionSize, sample_contents()), "the cache is saved");
    const auto intact = read_all(path);

    for (size_t size = 0; size < intact.size(); size += size < 128 ? 1 : 61) {
        write_all(path, {intact.begin(), intact.begin() + std::ptrdiff_t(size)});
        require_rejected(path, key, Result::Corrupt, "a truncated cache is rejected");
    }

    auto longer = intact;
    longer.push_back(0);
    write_all(path, longer);
    require_rejected(path, key, Result::Corrupt, "trailing bytes are rejected");

    for (size_t at = 0; at < intact.size(); at += at < 128 ? 1 : 37) {
        auto damaged = intact;
        damaged[at] ^= 0x40;
        write_all(path, damaged);
        RT64::ShaderCacheContents contents = sample_contents();
        const Result result = load(path, key, contents);
        require(result == Result::Corrupt || result == Result::Outdated, "a flipped bit is rejected");
        require(contents.descriptions.empty() && contents.pipelines.empty(), "a damaged cache yields nothing");
    }

    write_all(path, intact);
    RT64::ShaderCacheContents contents;
    require(load(path, key, contents) == Result::Loaded, "the intact bytes still load");
}

static void check_invalidation(const std::filesystem::path& path) {
    const auto key = sample_key();
    require(File::save(path, key, kDescriptionSize, sample_contents()), "the cache is saved");
    const std::pair<const char*, std::function<void(RT64::ShaderCacheKey&)>> changes[] = {
        {"another graphics API", [](auto& k) { k.graphicsAPI = 0; }},
        {"another vendor", [](auto& k) { k.vendor = 0x1002; }},
        {"another GPU", [](auto& k) { k.device = File::hashText("Other GPU"); }},
        {"another driver", [](auto& k) { k.driverVersion += 1; }},
        {"another shader library", [](auto& k) { k.shaderLibrary ^= 1; }},
        {"another sample count", [](auto& k) { k.sampleCount = 1; }},
        {"another framebuffer precision", [](auto& k) { k.usesHDR = 1; }},
    };
    for (const auto& [name, change] : changes) {
        auto other = key;
        change(other);
        require_rejected(path, other, Result::Outdated, name);
    }
    RT64::ShaderCacheContents contents;
    require(File::load(path, key, kDescriptionSize + 4, contents) == Result::Outdated,
            "another description layout");
}

static void check_file_name() {
    const auto key = sample_key();
    const auto name = File::fileName(key, "1.0.0+a/b").string();
    require(name.starts_with("shaders_vulkan_10de_"), "the name shows the API and vendor");
    require(name.ends_with("_8d400000_1.0.0-a-b.bin"), "the name shows the driver and a build without separators");
    auto other = key;
    other.device = File::hashText("Other GPU");
    require(File::fileName(other, "1.0.0+a/b") != name, "each GPU has its own file");
}

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() / ("aero_shader_cache_" + std::to_string(stamp));
    const auto path = root / "cache" / File::fileName(sample_key(), "test");
    check_round_trip(path);
    check_atomic_write(path);
    check_damage(path);
    check_invalidation(path);
    check_file_name();
    std::filesystem::remove_all(root);
    std::puts("PASS shader cache: round trip, atomic write, damage and invalidation");
}
