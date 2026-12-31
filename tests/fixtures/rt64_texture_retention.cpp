#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#define WORKLOAD_QUEUE_SIZE 4

struct Texture {};
struct Scale { float x, y; };
using AccessList = std::list<std::pair<uint32_t, uint64_t>>;

struct ReplacementMap {
    int released = 0;
    void decrementReference(Texture*) { ++released; }
};

struct TextureMap {
    std::unordered_map<uint64_t, uint32_t> hashMap;
    std::vector<Texture*> textures, textureReplacements, evictedTextures;
    std::vector<bool> textureReplacementShiftedByHalf, textureReplacementReferenceCounted;
    std::vector<Scale> textureScales;
    std::vector<uint64_t> hashes, creationFrames;
    std::vector<uint32_t> freeSpaces;
    AccessList accessList;
    std::vector<AccessList::iterator> listIterators;
    ReplacementMap replacementMap;
    bool evict(uint64_t submissionFrame, std::vector<uint64_t>& evictedHashes);

    void add(uint64_t frame, Texture* replacement) {
        const auto index = static_cast<uint32_t>(textures.size());
        static Texture texture;
        hashMap[index + 1] = index;
        textures.push_back(&texture);
        textureReplacements.push_back(replacement);
        textureReplacementShiftedByHalf.push_back(false);
        textureReplacementReferenceCounted.push_back(replacement != nullptr);
        textureScales.push_back({1.0f, 1.0f});
        hashes.push_back(index + 1);
        creationFrames.push_back(frame);
        accessList.push_front({index, frame});
        listIterators.push_back(accessList.begin());
    }
};

@PRODUCTION@

int main() {
    TextureMap map;
    Texture replacement;
    std::vector<uint64_t> evicted;
    std::string command;
    uint64_t value;
    uint64_t frame = 0;
    while (std::cin >> command >> value) {
        if (command == "add") {
            for (uint64_t i = 0; i < value; ++i) map.add(frame, nullptr);
        } else if (command == "replaced") {
            for (uint64_t i = 0; i < value; ++i) map.add(frame, &replacement);
        } else {
            frame = value;
            map.evict(frame, evicted);
            std::cout << map.hashMap.size() << ' ' << (evicted.empty() ? 0 : evicted.front()) << ' '
                      << map.replacementMap.released << '\n';
        }
    }
}
