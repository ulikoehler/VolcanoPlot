// tests/test_compute.cpp — parity tests for the volcano::compute layer.
//
// Each test feeds deterministic data (with NaNs, boundaries, duplicates)
// through the GPU span op and the cpu:: reference, then compares. GPU
// tests skip cleanly when no Vulkan device is available (e.g. CI
// without a GPU — lavapipe usually works).
#include <volcano/compute/Ops.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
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
            atomics64Ok_ = ctx_->fp64Atomics();
        }
    }
    static std::shared_ptr<Context> ctx_;
    static bool gpuOk_;
    static bool fp64Ok_;
    static bool atomics64Ok_;
};
std::shared_ptr<Context> ComputeTest::ctx_;
bool ComputeTest::gpuOk_ = false;
bool ComputeTest::fp64Ok_ = false;
bool ComputeTest::atomics64Ok_ = false;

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

// ── batched LM fit ──────────────────────────────────────────

namespace {

double tShape(double t, double T, double tau, double beta) {
    tau = std::max(tau, 1e-9);
    beta = std::max(beta, 1e-9);
    double end = std::exp(-std::pow(T / tau, beta));
    return (std::exp(-std::pow(t / tau, beta)) - end) / (1.0 - end + 1e-12);
}
double tBiexp(double t, double T, double tf, double tg) {
    tf = std::max(tf, 1e-9);
    double ts = tf + std::max(tg, 1e-9);
    double tr = std::exp(-t / tf) - std::exp(-t / ts);
    double tre = std::exp(-T / tf) - std::exp(-T / ts);
    return tr - (t / std::max(T, 1e-9)) * tre;
}
double tRing(double t, double T, double tr) {
    tr = std::max(tr, 1e-9);
    return std::exp(-t / tr) *
           std::sin(6.283185307179586 * t / std::max(T, 1e-9));
}
double tPredict(uint32_t m, double t, double T, double y0, double yend,
                const double* p) {
    double base = yend + (y0 - yend) * tShape(t, T, p[0], p[1]);
    if (m == 1) return base + p[2] * tBiexp(t, T, p[3], p[4]);
    if (m == 2) return base + p[2] * tRing(t, T, p[3]);
    return base;
}
uint32_t tPcount(uint32_t m) { return m == 0 ? 2 : (m == 1 ? 5 : 4); }

} // namespace

TEST_F(ComputeTest, LmFitParity) {
    if (!ctx_ || !fp64Ok_) GTEST_SKIP() << "no GPU fp64 compute";
    // Build synthetic curves from each model with known params.
    struct Curve { uint32_t model; std::array<double,5> truth, p0;
                   std::vector<double> xs, ys, ws; };
    std::vector<Curve> curves;
    uint32_t s = 7;
    const uint32_t models[3] = {0, 1, 2};
    for (uint32_t rep = 0; rep < 4; ++rep)
        for (uint32_t mi = 0; mi < 3; ++mi) {
            Curve cv{};
            cv.model = models[mi];
            double T = 24.0 + double(lcg(s) % 200) / 10.0;  // 24..44 h
            uint32_t np = 40 + lcg(s) % 80;
            cv.xs.resize(np); cv.ys.resize(np); cv.ws.assign(np, 1.0);
            double y0 = 3.0 + double(lcg(s) % 100) / 50.0;
            double yend = y0 - 0.05 - double(lcg(s) % 30) / 100.0;
            // plausible truth params per model
            std::array<double,5> tr{};
            tr[0] = T / (2.0 + double(lcg(s) % 40) / 10.0);   // tau
            tr[1] = 0.4 + double(lcg(s) % 25) / 10.0;         // beta .4-2.9
            if (cv.model == 1) {
                tr[2] = 0.02 + double(lcg(s) % 10) / 100.0;  // amp
                tr[3] = 0.05 + double(lcg(s) % 50) / 100.0;  // tau_fast
                tr[4] = 0.5 + double(lcg(s) % 30) / 10.0;    // tau_gap
            } else if (cv.model == 2) {
                tr[2] = 0.02 + double(lcg(s) % 10) / 100.0;
                tr[3] = T / (4.0 + double(lcg(s) % 40) / 10.0);
            }
            cv.truth = tr;
            for (uint32_t i = 0; i < np; ++i) {
                cv.xs[i] = T * double(i) / double(np - 1);
                double f = tPredict(cv.model, cv.xs[i], T, y0, yend,
                                    tr.data());
                // endpoint-anchored: force exact endpoints like real data
                if (i == 0) f = y0;
                if (i == np - 1) f = yend;
                cv.ys[i] = f + (double(lcg(s) % 2000) - 1000.0) / 1000.0
                           * 0.002 * std::fabs(y0 - yend + 1.0);
                // trapezoid-ish weights
                cv.ws[i] = (i == 0 || i == np - 1) ? 0.5 : 1.0;
            }
            // p0: truth perturbed ~25%, clipped into sane bounds
            for (uint32_t j = 0; j < tPcount(cv.model); ++j) {
                double v = tr[j] * (1.0 + (double(lcg(s) % 50) - 25.0)
                                    / 100.0);
                cv.p0[j] = std::max(v, 1e-3);
            }
            curves.push_back(std::move(cv));
        }
    const uint32_t nc = uint32_t(curves.size());

    // Flatten + build LmFitInput.
    std::vector<double> xs, ys, ws, p0, lo, hi;
    std::vector<uint32_t> ptOff{0}, model;
    for (auto& cv : curves) {
        xs.insert(xs.end(), cv.xs.begin(), cv.xs.end());
        ys.insert(ys.end(), cv.ys.begin(), cv.ys.end());
        ws.insert(ws.end(), cv.ws.begin(), cv.ws.end());
        ptOff.push_back(uint32_t(xs.size()));
        model.push_back(cv.model);
        double T = cv.xs.back();
        for (uint32_t j = 0; j < 5; ++j) {
            p0.push_back(j < tPcount(cv.model) ? cv.p0[j] : 0.0);
            // generous bounds around truth
            double l = -1e9, h = 1e9;
            if (j == 0) { l = 1e-4; h = std::max(T * 100.0, 1.0); }
            else if (j == 1) { l = 0.1; h = 3.0; }
            else if (j == 2) { l = -2.0; h = 2.0; }
            else if (j == 3) { l = 1e-4; h = std::max(T, 1.0); }
            else { l = 1e-4; h = std::max(T * 20.0, 1.0); }
            lo.push_back(l); hi.push_back(h);
        }
    }
    LmFitInput in{xs, ys, ws, ptOff, model, p0, lo, hi, 60};

    std::vector<double> cpuP(nc * 5), cpuC(nc), gpuP(nc * 5), gpuC(nc);
    cpu::lmFit(in, cpuP, cpuC);
    ASSERT_TRUE(lmFit(*ctx_, in, gpuP, gpuC));

    for (uint32_t c = 0; c < nc; ++c) {
        uint32_t P = tPcount(model[c]);
        // Params: loose relative check — transient timescales (biexp
        // params 3/4) are weakly identifiable and may sit in different
        // but equivalent local minima. Predictions + cost are the
        // meaningful parity metrics.
        for (uint32_t j = 0; j < P; ++j) {
            // biexp transient timescales (j>=3) are weakly
            // identifiable — covered by the prediction check below.
            if (model[c] == 1 && j >= 3) continue;
            double a = cpuP[c * 5 + j], b = gpuP[c * 5 + j];
            double tol = 0.05 * std::max({1e-3, std::fabs(a),
                                          std::fabs(b)});
            EXPECT_NEAR(b, a, tol)
                << "curve=" << c << " model=" << model[c]
                << " param " << j << " cpu=" << a << " gpu=" << b;
        }
        double denom = std::max(1.0, std::fabs(cpuC[c]));
        EXPECT_NEAR(gpuC[c], cpuC[c], 1e-4 * denom)
            << "curve=" << c << " cost cpu=" << cpuC[c]
            << " gpu=" << gpuC[c];
        // Prediction parity: fitted curves must agree pointwise.
        const auto& cv = curves[c];
        double T = cv.xs.back(), y0 = cv.ys.front(),
               yend = cv.ys.back();
        double maxD = 0.0;
        for (size_t i = 0; i < cv.xs.size(); ++i) {
            double pc = tPredict(model[c], cv.xs[i], T, y0, yend,
                                 &cpuP[c * 5]);
            double pg = tPredict(model[c], cv.xs[i], T, y0, yend,
                                 &gpuP[c * 5]);
            maxD = std::max(maxD, std::fabs(pc - pg));
        }
        double scale = std::max(1e-6, std::fabs(y0 - yend));
        EXPECT_LT(maxD, 2e-3 * scale + 1e-6)
            << "curve=" << c << " max prediction diff=" << maxD;
    }
}

// ── generic (unanchored) LM models 3-7 ────────────────────────────

namespace {

double gPredict(uint32_t m, double t, const double* p) {
    switch (m) {
        case 3: return p[0] + p[1] * std::exp(-t / std::max(p[2], 1e-12));
        case 4: return p[0] + p[1] * std::exp(-t / std::max(p[2], 1e-12))
                      + p[3] * std::exp(-t / std::max(p[4], 1e-12));
        case 5: {
            double tau = std::max(p[2], 1e-12);
            double beta = std::max(p[3], 1e-12);
            return p[0] + p[1] * (1.0 - std::exp(
                -std::pow(std::max(t, 0.0) / tau, beta)));
        }
        case 6: {
            double s = (t - p[2]) / std::max(p[3], 1e-12);
            return p[0] + p[1] * std::exp(-0.5 * s * s);
        }
        case 7: return p[0] + p[1] * t;
    }
    return std::numeric_limits<double>::quiet_NaN();
}
uint32_t gPcount(uint32_t m) { return lmParamCount(m); }

} // namespace

TEST_F(ComputeTest, LmFitGenericModels) {
    if (!ctx_ || !fp64Ok_) GTEST_SKIP() << "no GPU fp64 compute";
    uint32_t s = 13;
    std::vector<uint32_t> models{3, 4, 5, 6, 7};
    struct Curve { uint32_t model; std::array<double,5> truth, p0;
                   std::vector<double> xs, ys, ws; };
    std::vector<Curve> curves;
    for (uint32_t rep = 0; rep < 3; ++rep)
        for (uint32_t m : models) {
            Curve cv{};
            cv.model = m;
            uint32_t np = 40 + lcg(s) % 60;
            cv.xs.resize(np); cv.ys.resize(np);
            cv.ws.assign(np, 1.0);
            double T = 10.0 + double(lcg(s) % 90) / 10.0;  // 10..19
            std::array<double,5> tr{};
            tr[0] = 1.0 + double(lcg(s) % 50) / 10.0;        // offset ~1-6
            if (m == 3) {
                tr[1] = 2.0 + double(lcg(s) % 30) / 10.0;   // amp
                tr[2] = T / (1.5 + double(lcg(s) % 30) / 10.0);
            } else if (m == 4) {
                tr[1] = 1.5 + double(lcg(s) % 20) / 10.0;
                tr[2] = T / (4.0 + double(lcg(s) % 40) / 10.0);
                tr[3] = 0.5 + double(lcg(s) % 20) / 10.0;
                tr[4] = T / (1.2 + double(lcg(s) % 20) / 10.0);
            } else if (m == 5) {
                tr[1] = 2.0 + double(lcg(s) % 30) / 10.0;
                tr[2] = T / (2.0 + double(lcg(s) % 40) / 10.0);
                tr[3] = 0.5 + double(lcg(s) % 30) / 10.0;
            } else if (m == 6) {
                tr[1] = 1.0 + double(lcg(s) % 30) / 10.0;
                tr[2] = T * (0.3 + double(lcg(s) % 40) / 100.0);
                tr[3] = T / (8.0 + double(lcg(s) % 80) / 10.0);
            } else {  // linear
                tr[1] = (double(lcg(s) % 40) - 20.0) / 10.0;
            }
            cv.truth = tr;
            for (uint32_t i = 0; i < np; ++i) {
                cv.xs[i] = T * double(i) / double(np - 1);
                cv.ys[i] = gPredict(m, cv.xs[i], tr.data())
                    + (double(lcg(s) % 2000) - 1000.0) / 1000.0 * 0.01;
                cv.ws[i] = (i == 0 || i == np - 1) ? 0.5 : 1.0;
            }
            for (uint32_t j = 0; j < gPcount(m); ++j) {
                double v = tr[j] * (1.0 + (double(lcg(s) % 50) - 25.0)
                                    / 100.0);
                cv.p0[j] = std::max(v, 1e-3);
            }
            curves.push_back(std::move(cv));
        }
    const uint32_t nc = uint32_t(curves.size());

    std::vector<double> xs, ys, ws, p0, lo, hi;
    std::vector<uint32_t> ptOff{0}, model;
    for (auto& cv : curves) {
        xs.insert(xs.end(), cv.xs.begin(), cv.xs.end());
        ys.insert(ys.end(), cv.ys.begin(), cv.ys.end());
        ws.insert(ws.end(), cv.ws.begin(), cv.ws.end());
        ptOff.push_back(uint32_t(xs.size()));
        model.push_back(cv.model);
        double T = cv.xs.back();
        for (uint32_t j = 0; j < 5; ++j) {
            p0.push_back(j < gPcount(cv.model) ? cv.p0[j] : 0.0);
            double l = -1e9, h = 1e9;
            if (j == 0) { l = -50.0; h = 50.0; }
            else if (j == 1) { l = -50.0; h = 50.0; }
            else if (j == 2) { l = 1e-4; h = std::max(T * 100.0, 1.0); }
            else if (j == 3) { l = 1e-4; h = std::max(T * 100.0, 1.0); }
            else { l = 1e-4; h = std::max(T * 100.0, 1.0); }
            lo.push_back(l); hi.push_back(h);
        }
    }
    LmFitInput in{xs, ys, ws, ptOff, model, p0, lo, hi, 60};

    std::vector<double> cpuP(nc * 5), cpuC(nc), gpuP(nc * 5), gpuC(nc);
    cpu::lmFit(in, cpuP, cpuC);
    ASSERT_TRUE(lmFit(*ctx_, in, gpuP, gpuC));

    for (uint32_t c = 0; c < nc; ++c) {
        // Prediction parity is the meaningful metric (local minima).
        const auto& cv = curves[c];
        double maxD = 0.0;
        for (size_t i = 0; i < cv.xs.size(); ++i) {
            double pc = gPredict(model[c], cv.xs[i], &cpuP[c * 5]);
            double pg = gPredict(model[c], cv.xs[i], &gpuP[c * 5]);
            maxD = std::max(maxD, std::fabs(pc - pg));
        }
        double scale = std::max(1e-6, std::fabs(cv.ys.front()) +
                                std::fabs(*std::max_element(
                                    cv.ys.begin(), cv.ys.end())));
        EXPECT_LT(maxD, 2e-2 * scale + 1e-6)
            << "curve=" << c << " model=" << model[c]
            << " max prediction diff=" << maxD;
        double denom = std::max(1.0, std::fabs(cpuC[c]));
        EXPECT_NEAR(gpuC[c], cpuC[c], 1e-4 * denom)
            << "curve=" << c << " cost cpu=" << cpuC[c]
            << " gpu=" << gpuC[c];
    }
}

TEST_F(ComputeTest, LmFitUnknownModel) {
    if (!ctx_ || !fp64Ok_) GTEST_SKIP() << "no GPU fp64 compute";
    // Unknown model id -> params stay p0, cost = 1e300 on both paths.
    std::vector<double> xs{0, 1, 2, 3, 4}, ys{1, 2, 1, 0, 1},
        ws{1, 1, 1, 1, 1}, p0{0.5, 0.25, 0, 0, 0},
        lo{-10, -10, -10, -10, -10}, hi{10, 10, 10, 10, 10};
    std::vector<uint32_t> ptOff{0, 5}, model{99};
    LmFitInput in{xs, ys, ws, ptOff, model, p0, lo, hi, 10};
    std::vector<double> cpuP(5), cpuC(1), gpuP(5), gpuC(1);
    cpu::lmFit(in, cpuP, cpuC);
    ASSERT_TRUE(lmFit(*ctx_, in, gpuP, gpuC));
    for (int j = 0; j < 5; ++j) EXPECT_DOUBLE_EQ(gpuP[j], cpuP[j]);
    EXPECT_DOUBLE_EQ(gpuC[0], cpuC[0]);
    EXPECT_DOUBLE_EQ(cpuC[0], 1e300);
}

// ── bucketStats ───────────────────────────────────────────────────

TEST_F(ComputeTest, BucketStatsCpuCorrectness) {
    // Naive reference vs cpu::bucketStats — exact semantics check that
    // runs regardless of GPU availability.
    uint32_t s = 99;
    const size_t n = 10000, m = 10;
    std::vector<double> xs(n), vals(n), edges(m + 1);
    for (size_t i = 0; i < n; ++i) {
        double r = double(lcg(s) & 0xFFFFFF) / double(0xFFFFFF);
        xs[i] = r < 0.05 ? kNaNd : r * 12.0 - 1.0;   // some out of range
        double r2 = double(lcg(s) & 0xFFFFFF) / double(0xFFFFFF);
        vals[i] = r2 < 0.05 ? kNaNd : r2 * 100.0 - 50.0;
    }
    for (size_t b = 0; b <= m; ++b) edges[b] = double(b);
    std::vector<BucketStats> got(m);
    cpu::bucketStats(xs, vals, edges, got);
    // Naive recompute.
    const double kInf = std::numeric_limits<double>::infinity();
    std::vector<double> cnt(m, 0), sum(m, 0), mn(m, kInf), mx(m, -kInf);
    for (size_t i = 0; i < n; ++i) {
        double x = xs[i], v = vals[i];
        if (std::isnan(x) || std::isnan(v) || x < 0 || x >= 10) continue;
        size_t b = std::min(size_t(x), m - 1);
        cnt[b] += 1; sum[b] += v;
        mn[b] = std::min(mn[b], v); mx[b] = std::max(mx[b], v);
    }
    for (size_t b = 0; b < m; ++b) {
        EXPECT_DOUBLE_EQ(got[b].count, cnt[b]);
        EXPECT_DOUBLE_EQ(got[b].sum, sum[b]);
        EXPECT_DOUBLE_EQ(got[b].min, mn[b]);
        EXPECT_DOUBLE_EQ(got[b].max, mx[b]);
    }
}

TEST_F(ComputeTest, BucketStatsGpuParity) {
    if (!ctx_ || !fp64Ok_ || !atomics64Ok_)
        GTEST_SKIP() << "no GPU fp64 atomics";
    uint32_t s = 7;
    const size_t n = 200000, m = 64;
    std::vector<double> xs(n), vals(n), edges(m + 1);
    for (size_t i = 0; i < n; ++i) {
        double r = double(lcg(s) & 0xFFFFFF) / double(0xFFFFFF);
        xs[i] = r < 0.03 ? kNaNd : r * 70.0 - 5.0;
        double r2 = double(lcg(s) & 0xFFFFFF) / double(0xFFFFFF);
        vals[i] = r2 < 0.03 ? kNaNd : r2 * 200.0 - 100.0;
    }
    for (size_t b = 0; b <= m; ++b) edges[b] = -5.0 + double(b);
    std::vector<BucketStats> cpu(m), gpu(m);
    cpu::bucketStats(xs, vals, edges, cpu);
    ASSERT_TRUE(bucketStats(*ctx_, xs, vals, edges,
                            std::span<BucketStats>(gpu.data(), m)));
    for (size_t b = 0; b < m; ++b) {
        EXPECT_DOUBLE_EQ(gpu[b].count, cpu[b].count);
        EXPECT_DOUBLE_EQ(gpu[b].min, cpu[b].min);
        EXPECT_DOUBLE_EQ(gpu[b].max, cpu[b].max);
        // fp64 atomic ordering -> allow tiny sum drift.
        EXPECT_NEAR(gpu[b].sum, cpu[b].sum,
                    1e-9 * std::max(1.0, std::fabs(cpu[b].sum)));
    }
}

} // namespace
} // namespace volcano::compute
