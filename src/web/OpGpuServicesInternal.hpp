// src/web/OpGpuServicesInternal.hpp — helpers shared across the
// OpGpuServices*.cpp translation units.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>

namespace volcano::web {

/// Cheap content fingerprint: element count plus a strided sample of
/// the values (up to 64 probes + first/last). Binning results are
/// cached per fingerprint, so identical re-renders cost no GPU work —
/// while any real data change invalidates the cache.
inline uint64_t fpFloats(std::span<const float> a,
                         std::span<const float> b = {}) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    auto sample = [&mix](std::span<const float> v) {
        mix(v.size());
        if (v.empty()) return;
        const size_t step = std::max<size_t>(1, v.size() / 64);
        for (size_t i = 0; i < v.size(); i += step) {
            uint32_t bits;
            std::memcpy(&bits, &v[i], sizeof(bits));
            mix(bits);
        }
        uint32_t last;
        std::memcpy(&last, &v.back(), sizeof(last));
        mix(last);
    };
    sample(a);
    sample(b);
    return h;
}

} // namespace volcano::web
