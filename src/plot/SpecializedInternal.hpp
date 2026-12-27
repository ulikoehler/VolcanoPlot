// volcano/plot/SpecializedInternal.hpp — helpers shared across Specialized*.cpp
#pragma once

#include <cstdint>

namespace volcano::plot {

/// Deterministic PRNG for wordcloud/network layout reproducibility.
struct Lcg {
    uint64_t s;
    explicit Lcg(uint64_t seed) : s(seed * 6364136223846793005ull + 1442695040888963407ull) {}
    uint32_t next() { s = s * 6364136223846793005ull + 1442695040888963407ull;
                      return uint32_t(s >> 33); }
    float uniform() { return float(next()) / float(UINT32_MAX); }
};

} // namespace volcano::plot
