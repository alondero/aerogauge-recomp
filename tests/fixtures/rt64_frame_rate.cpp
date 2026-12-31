#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>

struct VIHistory {
    std::array<uint32_t, 3> factors{};
    int factorCursor = 0;
    void pushFactor(uint32_t factor);
    uint32_t logicalRateFromFactors();
};

@PRODUCTION@

int main() {
    VIHistory history;
    uint32_t factor;
    while (std::cin >> factor) {
        history.pushFactor(factor);
        std::cout << history.logicalRateFromFactors() << ' ';
    }
}
