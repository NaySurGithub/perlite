#include "world/level/end/EndGen.hpp"
#include <array>
#include <cstdio>

// The ten bedrock caps, captured from fresh BDS 1.26.66.1 worlds via Script API.
int main() {
    constexpr std::array<int,10> x{42,33,12,-12,-33,-42,-33,-12,12,33};
    constexpr std::array<int,10> z{0,24,39,39,24,0,-24,-39,-39,-24};
    constexpr std::array<int,10> h42{103,76,82,94,97,100,79,88,85,91};
    constexpr std::array<int,10> h1{85,91,82,97,76,100,94,88,79,103};
    for (int seed : {42,1}) {
        const auto& expected = seed==42?h42:h1;
        const auto& spikes=perlite::theend::Spikes(seed);
        if(spikes.size()!=10) return 1;
        for(size_t i=0;i<10;++i) {
            const auto& s=spikes[i];
            if(s.x!=x[i]||s.z!=z[i]||s.height!=expected[i]) {
                std::fprintf(stderr,"seed %d pillar %zu: expected %d,%d,%d got %d,%d,%d\n",seed,i,x[i],expected[i],z[i],s.x,s.height,s.z);
                return 2;
            }
        }
    }
    std::puts("bedrock_end_pillar_test: 20 BDS centers/heights matched");
}
