// tests/test_compute.cpp — parity tests for the volcano::compute layer.
//
// Each test feeds deterministic data (with NaNs, boundaries, duplicates)
// through the GPU span op and the cpu:: reference, then compares. GPU
// tests skip cleanly when no Vulkan device is available (e.g. CI
// without a GPU — lavapipe usually works).
#include <volcano/compute/Ops.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

namespace volcano::compute {
namespace {

const float kNaN = std::numeric_limits<float>::quiet_NaN();
const double kNaNd = std::numeric_limits<double>::quiet_NaN();

/// Deterministic PRNG (no <random> engine state worries).
uint32_t lcg(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return s >> 8;
}

std::vector<float> randF32(size_t n, uint32_t seed,
                           float lo = -10.f, float hi = 10.f,
                           float nanFrac = 0.05f) {
    std::vector<float> v(n);
    uint32_t s = seed;
    for (auto& x : v) {
        float r = float(lcg(s) & 0xFFFFFF) / float(0xFFFFFF);
        if (r < nanFrac) x = kNaN;
        else x = lo + (hi - lo) * r;
    }
    return v;
}

std::vector<double> randF64(size_t n, uint32_t seed,
                            double lo = -1e6, double hi = 1e6,
                            double nanFrac = 0.0) {
    std::vector<double> v(n);
    uint32_t s = seed;
    for (auto& x : v) {
        double r = double(lcg(s) & 0xFFFFFF) / double(0xFFFFFF);
        if (r < nanFrac) x = kNaNd;
        else x = lo + (hi - lo) * r;
    }
    return v;
}

bool feq(float a, float b) {
    if (std::isnan(a) && std::isnan(b)) return true;
    if (a == b) return true;
    return std::fabs(a - b) <= 1e-5 * std::max({1.f, std::fabs(a), std::fabs(b)});
}
bool deq(double a, double b) {
    if (std::isnan(a) && std::isnan(b)) return true;
    if (a == b) return true;
    if (std::isinf(a) && std::isinf(b)) return std::signbit(a) == std::signbit(b);
    return std::fabs(a - b) <= 1e-9 * std::max({1.0, std::fabs(a), std::fabs(b)});
}

/// Reduce sums can legitimately be NaN (inf + -inf) or ±inf.
bool sumEq(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return std::isnan(a) && std::isnan(b);
    if (a == b) return true;
    if (std::isinf(a) || std::isinf(b))
        return std::isinf(a) && std::isinf(b) &&
               std::signbit(a) == std::signbit(b);
    return std::fabs(a - b) <= 1e-3 * std::max(1.0, std::fabs(b));
}

class ComputeTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        ctx_ = Context::shared();
        if (!ctx_) return;
        ctx_->setBackend(Backend::Gpu);  // force GPU; skip if it fails
        // Probe: tiny median5 must succeed or every GPU test skips.
        std::vector<float> in{1,2,3,4,5,6,7,8}, out(8);
        gpuOk_ = median5(*ctx_, in, out);
        if (gpuOk_) {
            std::vector<double> din{1,2,3}, dout(3);
            fp64Ok_ = scanF64(*ctx_, din, dout);
        }
    }
    static std::shared_ptr<Context> ctx_;
    static bool gpuOk_;
    static bool fp64Ok_;
};
std::shared_ptr<Context> ComputeTest::ctx_;
bool ComputeTest::gpuOk_ = false;
bool ComputeTest::fp64Ok_ = false;

TEST_F(ComputeTest, Median5Parity) {
    if (!ctx_ || !gpuOk_) GTEST_SKIP() << "no GPU compute";
    for (size_t n : {size_t(1), size_t(2), size_t(7), size_t(1000),
                     size_t(5000)}) {
        auto in = randF32(n, 42 + uint32_t(n), -5.f, 5.f, 0.15f);
        // sprinkle exact duplicates + infinities
        if (n > 10) {
            in[3] = in[4] = in[5] = 1.5f;
            in[7] = std::numeric_limits<float>::infinity();
            in[11] = -std::numeric_limits<float>::infinity();
        }
        std::vector<float> gpu(n), ref(n);
        ASSERT_TRUE(median5(*ctx_, in, gpu));
        cpu::median5(in, ref);
        for (size_t i = 0; i < n; ++i)
            EXPECT_TRUE(feq(gpu[i], ref[i]))
                << "n=" << n << " i=" << i << " gpu=" << gpu[i]
                << " ref=" << ref[i];
    }
}

TEST_F(ComputeTest, RangeOpParity) {
    if (!ctx_ || !gpuOk_) GTEST_SKIP() << "no GPU compute";
    auto in = randF32(3000, 7, -20.f, 20.f, 0.1f);
    for (RangeMode mode : {RangeMode::Blank, RangeMode::Clamp}) {
        std::vector<float> gpu(in.size()), ref(in.size());
        ASSERT_TRUE(rangeOp(*ctx_, in, gpu, -8.f, 8.f, mode));
        cpu::rangeOp(in, ref, -8.f, 8.f, mode);
        for (size_t i = 0; i < in.size(); ++i)
            EXPECT_TRUE(feq(gpu[i], ref[i])) << "mode=" << int(mode)
                << " i=" << i;
    }
}

TEST_F(ComputeTest, ReduceF32Parity) {
    if (!ctx_ || !gpuOk_) GTEST_SKIP() << "no GPU compute";
    for (size_t n : {size_t(1), size_t(300), size_t(100000)}) {
        auto in = randF32(n, 99, -100.f, 100.f, 0.2f);
        if (n > 5) { in[2] = std::numeric_limits<float>::infinity();
                     in[4] = -std::numeric_limits<float>::infinity(); }
        ReduceResult gpu, ref;
        ASSERT_TRUE(reduce(*ctx_, in, gpu));
        ref = cpu::reduce(in);
        EXPECT_DOUBLE_EQ(gpu.count, ref.count) << "n=" << n;
        EXPECT_TRUE(sumEq(gpu.sum, ref.sum)) << "n=" << n
            << " gpu=" << gpu.sum << " ref=" << ref.sum;
        EXPECT_DOUBLE_EQ(gpu.min, ref.min) << "n=" << n;
        EXPECT_DOUBLE_EQ(gpu.max, ref.max) << "n=" << n;
    }
    // all-NaN edge
    std::vector<float> allNaN(100, kNaN);
    ReduceResult gpu, ref;
    ASSERT_TRUE(reduce(*ctx_, allNaN, gpu));
    ref = cpu::reduce(allNaN);
    EXPECT_DOUBLE_EQ(gpu.count, 0.0);
    EXPECT_DOUBLE_EQ(gpu.min, ref.min);
    EXPECT_DOUBLE_EQ(gpu.max, ref.max);
}

TEST_F(ComputeTest, ReduceF64Parity) {
    if (!ctx_ || !gpuOk_ || !fp64Ok_) GTEST_SKIP() << "no GPU compute";
    auto in = randF64(50000, 5, -1e3, 1e3, 0.1);
    ReduceResult gpu, ref;
    ASSERT_TRUE(reduce(*ctx_, in, gpu));
    ref = cpu::reduce(in);
    EXPECT_DOUBLE_EQ(gpu.count, ref.count);
    EXPECT_TRUE(sumEq(gpu.sum, ref.sum)) << gpu.sum << " vs " << ref.sum;
    EXPECT_DOUBLE_EQ(gpu.min, ref.min);
    EXPECT_DOUBLE_EQ(gpu.max, ref.max);
}

TEST_F(ComputeTest, ScanU32Parity) {
    if (!ctx_ || !gpuOk_) GTEST_SKIP() << "no GPU compute";
    for (size_t n : {size_t(1), size_t(255), size_t(256), size_t(257),
                     size_t(5000), size_t(70000)}) {
        std::vector<uint32_t> in(n), gpu(n), ref(n);
        uint32_t s = 1234;
        for (auto& x : in) x = lcg(s) & 0xFFFF;   // small values, no overflow
        ASSERT_TRUE(scanU32(*ctx_, in, gpu));
        cpu::scanU32(in, ref);
        EXPECT_EQ(gpu, ref) << "n=" << n;
    }
}

TEST_F(ComputeTest, ScanF64Parity) {
    if (!ctx_ || !gpuOk_ || !fp64Ok_) GTEST_SKIP() << "no GPU compute";
    size_t n = 9000;
    auto in = randF64(n, 31, -100.0, 100.0);
    std::vector<double> gpu(n), ref(n);
    ASSERT_TRUE(scanF64(*ctx_, in, gpu));
    cpu::scanF64(in, ref);
    for (size_t i = 0; i < n; ++i)
        EXPECT_NEAR(gpu[i], ref[i], 1e-6 * std::max(1.0, std::fabs(ref[i])))
            << "i=" << i;
}

TEST_F(ComputeTest, CompactF32Parity) {
    if (!ctx_ || !gpuOk_) GTEST_SKIP() << "no GPU compute";
    size_t n = 5000;
    std::vector<uint32_t> mask(n);
    uint32_t s = 77;
    for (auto& m : mask) m = (lcg(s) & 3) ? 1u : 0u;   // ~75% keep
    std::vector<float> c1 = randF32(n, 11), c2 = randF32(n, 12);
    std::vector<float> g1(n), g2(n), r1(n), r2(n);
    std::vector<std::span<const float>> inSpans{c1, c2};
    std::vector<std::span<float>> outGpu{g1, g2}, outRef{r1, r2};
    uint32_t keptGpu = 0, keptRef = 0;
    ASSERT_TRUE(compactF32(*ctx_, mask, inSpans, outGpu, keptGpu));
    // CPU path
    {
        std::vector<uint32_t> offs(n + 1);
        keptRef = cpu::compactOffsets(mask, offs);
        cpu::compactApply(c1, r1, mask, offs);
        cpu::compactApply(c2, r2, mask, offs);
    }
    EXPECT_EQ(keptGpu, keptRef);
    ASSERT_EQ(keptGpu, size_t(std::count(mask.begin(), mask.end(), 1u)));
    for (size_t i = 0; i < keptGpu; ++i) {
        EXPECT_TRUE(feq(g1[i], r1[i])) << "col1 i=" << i;
        EXPECT_TRUE(feq(g2[i], r2[i])) << "col2 i=" << i;
    }
}

TEST_F(ComputeTest, CompactF64Parity) {
    if (!ctx_ || !gpuOk_ || !fp64Ok_) GTEST_SKIP() << "no GPU compute";
    size_t n = 3000;
    std::vector<uint32_t> mask(n);
    uint32_t s = 55;
    for (auto& m : mask) m = (lcg(s) & 1) ? 7u : 0u;   // nonzero values!
    std::vector<double> c1 = randF64(n, 21);
    std::vector<double> g1(n), r1(n);
    std::vector<std::span<const double>> inSpans{c1};
    std::vector<std::span<double>> outGpu{g1}, outRef{r1};
    uint32_t keptGpu = 0, keptRef = 0;
    ASSERT_TRUE(compactF64(*ctx_, mask, inSpans, outGpu, keptGpu));
    {
        std::vector<uint32_t> offs(n + 1);
        keptRef = cpu::compactOffsets(mask, offs);
        cpu::compactApply(c1, r1, mask, offs);
    }
    EXPECT_EQ(keptGpu, keptRef);
    for (size_t i = 0; i < keptGpu; ++i)
        EXPECT_DOUBLE_EQ(g1[i], r1[i]) << "i=" << i;
}

TEST_F(ComputeTest, SearchSortedParity) {
    if (!ctx_ || !gpuOk_ || !fp64Ok_) GTEST_SKIP() << "no GPU compute";
    size_t n = 4000, m = 500;
    auto xs = randF64(n, 3, -1000.0, 1000.0);
    std::sort(xs.begin(), xs.end());
    auto qs = randF64(m, 4, -1200.0, 1200.0);
    for (uint32_t side : {0u, 1u}) {
        std::vector<int32_t> gpu(m), ref(m);
        ASSERT_TRUE(searchSorted(*ctx_, xs, qs, side, gpu));
        cpu::searchSorted(xs, qs, side, ref);
        EXPECT_EQ(gpu, ref) << "side=" << side;
    }
}

TEST_F(ComputeTest, NearestParity) {
    if (!ctx_ || !gpuOk_ || !fp64Ok_) GTEST_SKIP() << "no GPU compute";
    size_t n = 4000, m = 800;
    auto xs = randF64(n, 8, -500.0, 500.0);
    std::sort(xs.begin(), xs.end());
    auto qs = randF64(m, 9, -600.0, 600.0);
    // inject exact midpoints to exercise the even-tie rule
    for (size_t i = 0; i < m; i += 7)
        if (i + 1 < n) qs[i] = (xs[i] + xs[i + 1]) * 0.5;
    std::vector<int32_t> gpu(m), ref(m);
    ASSERT_TRUE(nearest(*ctx_, xs, qs, gpu));
    cpu::nearest(xs, qs, ref);
    EXPECT_EQ(gpu, ref);
}

TEST_F(ComputeTest, CpuBackendMatches) {
    // Policy Cpu must give identical results to cpu:: references.
    if (!ctx_) GTEST_SKIP() << "no compute context";
    auto saved = ctx_->backend();
    ctx_->setBackend(Backend::Cpu);
    auto in = randF32(2000, 17, -5.f, 5.f, 0.1f);
    std::vector<float> gpu(in.size()), ref(in.size());
    ASSERT_TRUE(median5(*ctx_, in, gpu));
    cpu::median5(in, ref);
    for (size_t i = 0; i < in.size(); ++i)
        EXPECT_TRUE(feq(gpu[i], ref[i])) << "i=" << i;
    ctx_->setBackend(saved);
}

TEST(Crc64, KnownVector) {
    // CRC-64/XZ of "123456789" = 0x995DC9BBDF1939FA
    const char* s = "123456789";
    uint64_t crc = crc64(
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(s), 9));
    EXPECT_EQ(crc, 0x995DC9BBDF1939FAull);
}

// ── radix sort + dedup (device-resident) ──────────────────────────

namespace {

/// Upload f64 keys + u32 payloads to device buffers; returns them.
struct SortBuffers {
    core::Buffer keys, pay;
};

SortBuffers uploadPairs(Context& ctx, std::span<const double> keys,
                        std::span<const uint32_t> pay) {
    SortBuffers b;
    b.keys = ctx.makeBuffer(vk::DeviceSize(keys.size()) * 8,
                            core::BufferUsage::Storage);
    b.pay = ctx.makeBuffer(vk::DeviceSize(pay.size()) * 4,
                           core::BufferUsage::Storage);
    upload(ctx, b.keys,
           std::span<const std::byte>(
               reinterpret_cast<const std::byte*>(keys.data()),
               keys.size_bytes()));
    upload(ctx, b.pay,
           std::span<const std::byte>(
               reinterpret_cast<const std::byte*>(pay.data()),
               pay.size_bytes()));
    return b;
}

void downloadPairs(Context& ctx, core::Buffer& keys, core::Buffer& pay,
                   std::vector<double>& k, std::vector<uint32_t>& p) {
    k.resize(keys.size() / 8);
    p.resize(pay.size() / 4);
    download(ctx, keys,
             std::span<std::byte>(
                 reinterpret_cast<std::byte*>(k.data()), k.size() * 8));
    download(ctx, pay,
             std::span<std::byte>(
                 reinterpret_cast<std::byte*>(p.data()), p.size() * 4));
}

} // namespace

TEST_F(ComputeTest, RadixSortF64Parity) {
    if (!ctx_ || !fp64Ok_) GTEST_SKIP() << "no GPU fp64 compute";
    for (uint32_t n : {uint32_t(1), uint32_t(100), uint32_t(5000),
                       uint32_t(300000)}) {
        // Duplicates + NaN + infinities + -0.0/+0.0 edge cases.
        auto keys = randF64(n, 1234 + n, -1e3, 1e3, 0.02);
        if (n > 20) {
            keys[5] = keys[6] = keys[7] = 42.5;      // equal-key run
            keys[9] = kNaNd;
            keys[11] = std::numeric_limits<double>::infinity();
            keys[13] = -std::numeric_limits<double>::infinity();
            keys[15] = 0.0;
            keys[17] = -0.0;
        }
        std::vector<uint32_t> pay(n);
        for (uint32_t i = 0; i < n; ++i) pay[i] = i;
        // CPU reference on copies.
        std::vector<double> refK = keys;
        std::vector<uint32_t> refP = pay;
        cpu::sortF64Pairs(refK, refP);

        auto buf = uploadPairs(*ctx_, keys, pay);
        ASSERT_TRUE(radixSortF64(*ctx_, buf.keys, buf.pay, n));
        std::vector<double> gpuK;
        std::vector<uint32_t> gpuP;
        downloadPairs(*ctx_, buf.keys, buf.pay, gpuK, gpuP);

        // Keys must be sorted identically (NaN last).
        for (uint32_t i = 0; i < n; ++i) {
            if (std::isnan(refK[i])) {
                EXPECT_TRUE(std::isnan(gpuK[i])) << "n=" << n << " i=" << i;
            } else {
                EXPECT_TRUE(deq(gpuK[i], refK[i]))
                    << "n=" << n << " i=" << i << " gpu=" << gpuK[i]
                    << " ref=" << refK[i];
            }
        }
        // Payload multiset preserved (sort is unstable within equal
        // keys, so compare sorted payload vectors).
        std::vector<uint32_t> a = gpuP, b = refP;
        std::sort(a.begin(), a.end());
        std::sort(b.begin(), b.end());
        EXPECT_EQ(a, b) << "n=" << n << " payload multiset mismatch";
        // For runs of equal keys the (key,payload) pairing may differ
        // from the stable CPU ref — verify pairing consistency:
        // payload gpuP[i] must have had key gpuK[i] originally.
        // (keys[gpuP[i]] in the ORIGINAL array == gpuK[i] or both NaN)
        for (uint32_t i = 0; i < n && n <= 5000; ++i) {
            double orig = keys[gpuP[i]];
            if (std::isnan(gpuK[i]))
                EXPECT_TRUE(std::isnan(orig)) << "n=" << n << " i=" << i;
            else
                EXPECT_TRUE(deq(orig, gpuK[i]))
                    << "n=" << n << " i=" << i;
        }
    }
}

TEST_F(ComputeTest, DedupKeepLastParity) {
    if (!ctx_ || !fp64Ok_) GTEST_SKIP() << "no GPU fp64 compute";
    // Sorted keys with equal runs of varying length.
    std::vector<double> keys;
    std::vector<uint32_t> pay;
    uint32_t idx = 0;
    uint32_t s = 99;
    for (int run = 0; run < 200; ++run) {
        uint32_t len = 1 + (lcg(s) % 4);   // runs of 1..4
        double k = double(int(lcg(s) % 50)) * 0.5;  // heavy duplication
        for (uint32_t j = 0; j < len; ++j) {
            keys.push_back(k);
            pay.push_back(idx++);
        }
    }
    // Inject NaN keys (each its own run) and a couple of infinities.
    keys.push_back(kNaNd); pay.push_back(idx++);
    keys.push_back(kNaNd); pay.push_back(idx++);
    keys.push_back(std::numeric_limits<double>::infinity());
    pay.push_back(idx++);
    const uint32_t n = uint32_t(keys.size());

    // CPU reference mask.
    std::vector<uint32_t> refMask(n);
    cpu::dedupKeepLast(keys, pay, refMask);

    auto buf = uploadPairs(*ctx_, keys, pay);
    core::Buffer keep;
    ASSERT_TRUE(dedupKeepLastF64(*ctx_, buf.keys, buf.pay, n, keep));
    std::vector<uint32_t> gpuMask(n);
    download(*ctx_, keep,
             std::span<std::byte>(
                 reinterpret_cast<std::byte*>(gpuMask.data()),
                 gpuMask.size() * 4));
    EXPECT_EQ(gpuMask, refMask);
    // Exactly one survivor per run: count kept == number of runs.
    uint32_t kept = 0;
    for (auto m : gpuMask) kept += m;
    uint32_t runs = 0;
    for (uint32_t i = 0; i < n; ++i)
        if (i == 0 || keys[i] != keys[i - 1]) ++runs;
    EXPECT_EQ(kept, runs);
}

} // namespace
} // namespace volcano::compute
