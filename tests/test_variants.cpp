// tests/test_variants.cpp — multi-variant export (CPU + compute shaders)
#include <gtest/gtest.h>
#include "PlotTestHarness.hpp"

#include <volcano/encode/ImageEncoder.hpp>
#include <volcano/encode/VariantEncoder.hpp>
#include <volcano/plot/plots/ScatterPlot.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace volcano;
using namespace volcano::test;
using namespace volcano::plot;
using volcano::encode::ImageFormat;
using volcano::encode::ResizeFilter;
using volcano::encode::SaveOptions;
using volcano::encode::SaveVariant;
using volcano::encode::VariantBackend;

namespace {

std::vector<uint8_t> readFile(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f),
            std::istreambuf_iterator<char>()};
}

std::pair<uint32_t, uint32_t> dims(uint32_t w, uint32_t h) {
    return {w, h};
}

bool contains(const std::vector<uint8_t>& hay, std::string_view needle) {
    return std::search(hay.begin(), hay.end(), needle.begin(),
                       needle.end()) != hay.end();
}

std::pair<uint32_t, uint32_t> pngDims(const std::vector<uint8_t>& png) {
    if (png.size() < 24) return {0, 0};
    auto be32 = [&](size_t o) {
        return (uint32_t(png[o]) << 24) | (uint32_t(png[o + 1]) << 16) |
               (uint32_t(png[o + 2]) << 8) | uint32_t(png[o + 3]);
    };
    return {be32(16), be32(20)};
}

/// Parse SOF0/SOF2 dimensions from a baseline JPEG.
std::pair<uint32_t, uint32_t> jpegDims(const std::vector<uint8_t>& j) {
    if (j.size() < 4 || j[0] != 0xFF || j[1] != 0xD8) return {0, 0};
    size_t i = 2;
    while (i + 4 <= j.size()) {
        if (j[i] != 0xFF) { ++i; continue; }
        uint8_t m = j[i + 1];
        if (m == 0xD8 || (m >= 0xD0 && m <= 0xD9) || m == 0x01) {
            i += 2;
            continue;
        }
        if (i + 4 > j.size()) break;
        uint32_t len = (uint32_t(j[i + 2]) << 8) | j[i + 3];
        if (len < 2 || i + 2 + len > j.size()) break;
        if (m == 0xC0 || m == 0xC2) {
            if (i + 9 > j.size()) break;
            uint32_t h = (uint32_t(j[i + 5]) << 8) | j[i + 6];
            uint32_t w = (uint32_t(j[i + 7]) << 8) | j[i + 8];
            return {w, h};
        }
        i += 2 + len;
    }
    return {0, 0};
}

std::vector<uint8_t> testPixels(uint32_t w = 64, uint32_t h = 64) {
    std::vector<uint8_t> px(size_t(w) * h * 4, 255);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            size_t i = (size_t(y) * w + x) * 4;
            px[i] = uint8_t(x * 255 / w);
            px[i + 1] = uint8_t(y * 255 / h);
            px[i + 2] = uint8_t(((x / 8) ^ (y / 8)) & 1 ? 220 : 40);
            px[i + 3] = 255;
        }
    }
    // Transparent corner to exercise JPEG alpha compositing.
    for (uint32_t y = 0; y < h / 4; ++y)
        for (uint32_t x = 0; x < w / 4; ++x) {
            size_t i = (size_t(y) * w + x) * 4;
            px[i] = 0; px[i + 1] = 0; px[i + 2] = 0; px[i + 3] = 0;
        }
    return px;
}

struct TmpFile {
    std::filesystem::path path;
    explicit TmpFile(std::string name)
        : path(std::filesystem::temp_directory_path() / name) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    ~TmpFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
};

std::unique_ptr<Figure> makeFigure() {
    auto fig = std::make_unique<Figure>(1, 1);
    fig->style().dpi = 100.0f;
    auto* ax = fig->addAxes(0, 0);
    Series2D s;
    s.points = {{0, 0}, {1, 1}};
    s.color = Color::red();
    ax->addPlot(std::make_unique<ScatterPlot>(std::move(s)));
    return fig;
}

} // namespace

TEST(Variants, CpuFormatsSizesFiltersAndMetadata) {
    auto px = testPixels(64, 64);
    SaveOptions base;
    base.metadata = {{"Title", "VariantTest"}};
    TmpFile png("vp_var_full.png");
    TmpFile jpg("vp_var_half.jpg");
    TmpFile prev("vp_var_prev.jpg");
    TmpFile sized("vp_var_sized.png");
    TmpFile bmp("vp_var_override.dat");
    std::vector<SaveVariant> variants(5);
    variants[0].path = png.path;
    variants[1].path = jpg.path;
    variants[1].scale = 0.5f;
    variants[1].quality = 80;
    variants[2].path = prev.path;
    variants[2].scale = 0.25f;
    variants[2].quality = 75;
    variants[2].filter = ResizeFilter::Lanczos;
    variants[3].path = sized.path;
    variants[3].width = 16;
    variants[3].filter = ResizeFilter::Box;
    variants[4].path = bmp.path;
    variants[4].format = ImageFormat::Bmp;

    auto results = encode::saveImageVariants(px, 64, 64, variants, base);
    ASSERT_EQ(results.size(), variants.size());
    for (const auto& r : results) {
        ASSERT_TRUE(r.success) << r.path << ": " << r.error;
        EXPECT_FALSE(r.usedGpu);
    }
    EXPECT_EQ(pngDims(readFile(png.path)), dims(64, 64));
    EXPECT_EQ(jpegDims(readFile(jpg.path)), dims(32, 32));
    EXPECT_EQ(jpegDims(readFile(prev.path)), dims(16, 16));
    EXPECT_EQ(pngDims(readFile(sized.path)), dims(16, 16));
    auto bmpBytes = readFile(bmp.path);
    ASSERT_GE(bmpBytes.size(), 2u);
    EXPECT_EQ(bmpBytes[0], 'B');
    EXPECT_EQ(bmpBytes[1], 'M');
    // Metadata reaches the PNG tEXt and JPEG COM markers.
    EXPECT_TRUE(contains(readFile(png.path), "Title"));
    EXPECT_TRUE(contains(readFile(png.path), "VariantTest"));
    auto jpgBytes = readFile(jpg.path);
    EXPECT_TRUE(contains(jpgBytes, "Title=VariantTest"));
    EXPECT_EQ(jpgBytes[0], 0xFF);
    EXPECT_EQ(jpgBytes[1], 0xD8);
    EXPECT_EQ(jpgBytes[jpgBytes.size() - 2], 0xFF);
    EXPECT_EQ(jpgBytes[jpgBytes.size() - 1], 0xD9);
}

TEST(Variants, DpiScalesMasterBeforeVariantScale) {
    auto px = testPixels(64, 64);
    SaveOptions base;
    base.canvasDpi = 100.0f;
    base.dpi = 200.0f; // master becomes 128x128
    TmpFile half("vp_var_dpi_half.png");
    SaveVariant v;
    v.path = half.path;
    v.scale = 0.5f;
    auto res = encode::saveImageVariants(px, 64, 64,
                                         std::span<const SaveVariant>(&v, 1),
                                         base);
    ASSERT_EQ(res.size(), 1u);
    ASSERT_TRUE(res[0].success) << res[0].error;
    EXPECT_EQ(pngDims(readFile(half.path)),
              dims(64, 64));
}

TEST(Variants, EmptyPathFails) {
    auto px = testPixels(16, 16);
    SaveVariant v; // no path
    auto res = encode::saveImageVariants(px, 16, 16,
                                         std::span<const SaveVariant>(&v, 1),
                                         SaveOptions{});
    ASSERT_EQ(res.size(), 1u);
    EXPECT_FALSE(res[0].success);
    EXPECT_FALSE(res[0].error.empty());
}

TEST(Variants, RendererGpuAndCpuMatchForResize) {
    PlotTestHarness harness(64, 64, vk::SampleCountFlagBits::e1);
    auto fig = makeFigure();
    TmpFile cpuRaw("vp_var_resize_cpu.raw");
    TmpFile gpuRaw("vp_var_resize_gpu.raw");
    SaveVariant vc;
    vc.path = cpuRaw.path;
    vc.scale = 0.37f;
    vc.filter = ResizeFilter::Lanczos;
    vc.backend = VariantBackend::Cpu;
    SaveVariant vg = vc;
    vg.path = gpuRaw.path;
    vg.backend = VariantBackend::Gpu;
    std::vector<SaveVariant> variants{vc, vg};
    auto res = harness.renderer().savefigVariants(*fig, variants);
    ASSERT_EQ(res.size(), 2u);
    ASSERT_TRUE(res[0].success) << res[0].error;
    ASSERT_TRUE(res[1].success) << res[1].error;
    EXPECT_FALSE(res[0].usedGpu);
    EXPECT_TRUE(res[1].usedGpu);
    auto a = readFile(cpuRaw.path);
    auto b = readFile(gpuRaw.path);
    ASSERT_EQ(a.size(), b.size());
    // The CPU and compute-shader separable resamplers share the exact
    // same int32 coefficient tables -> bit-identical output.
    EXPECT_EQ(a, b);
}

TEST(Variants, RendererSingleRenderGpuPngJpegPreview) {
    PlotTestHarness harness(96, 72, vk::SampleCountFlagBits::e1);
    auto fig = makeFigure();
    TmpFile png("vp_var_gpu_full.png");
    TmpFile jpg("vp_var_gpu_full.jpg");
    TmpFile prev("vp_var_gpu_preview.jpg");
    SaveVariant vp;
    vp.path = png.path;
    vp.backend = VariantBackend::Gpu;
    SaveVariant vj;
    vj.path = jpg.path;
    vj.quality = 85;
    vj.backend = VariantBackend::Gpu;
    SaveVariant vpr;
    vpr.path = prev.path;
    vpr.scale = 0.125f;
    vpr.quality = 80;
    vpr.filter = ResizeFilter::Lanczos;
    vpr.backend = VariantBackend::Gpu;
    std::vector<SaveVariant> variants{vp, vj, vpr};
    SaveOptions base;
    base.metadata = {{"Title", "GpuVariants"}};
    auto res = harness.renderer().savefigVariants(*fig, variants, base);
    ASSERT_EQ(res.size(), 3u);
    for (const auto& r : res) {
        ASSERT_TRUE(r.success) << r.path << ": " << r.error;
        EXPECT_TRUE(r.usedGpu);
    }
    auto pngBytes = readFile(png.path);
    ASSERT_GE(pngBytes.size(), 8u);
    EXPECT_EQ(pngBytes[0], 0x89);
    EXPECT_EQ(pngBytes[1], 'P');
    EXPECT_EQ(pngDims(pngBytes), dims(96, 72));

    auto jpgBytes = readFile(jpg.path);
    ASSERT_GE(jpgBytes.size(), 4u);
    EXPECT_EQ(jpgBytes[0], 0xFF);
    EXPECT_EQ(jpgBytes[1], 0xD8);
    EXPECT_EQ(jpgBytes[jpgBytes.size() - 2], 0xFF);
    EXPECT_EQ(jpgBytes[jpgBytes.size() - 1], 0xD9);
    EXPECT_TRUE(contains(jpgBytes, "Title=GpuVariants"));
    EXPECT_EQ(jpegDims(jpgBytes), dims(96, 72));

    auto prevBytes = readFile(prev.path);
    ASSERT_GE(prevBytes.size(), 4u);
    EXPECT_EQ(prevBytes[0], 0xFF);
    EXPECT_EQ(prevBytes[1], 0xD8);
    // 96*0.125 = 12, 72*0.125 = 9
    EXPECT_EQ(jpegDims(prevBytes), dims(12, 9));
}

TEST(Variants, RendererCpuAndGpuJpegBothValid) {
    PlotTestHarness harness(80, 60, vk::SampleCountFlagBits::e1);
    auto fig = makeFigure();
    TmpFile cpuJ("vp_var_cpu.jpg");
    TmpFile gpuJ("vp_var_gpu.jpg");
    SaveVariant vc;
    vc.path = cpuJ.path;
    vc.quality = 85;
    vc.backend = VariantBackend::Cpu;
    SaveVariant vg = vc;
    vg.path = gpuJ.path;
    vg.backend = VariantBackend::Gpu;
    std::vector<SaveVariant> variants{vc, vg};
    auto res = harness.renderer().savefigVariants(*fig, variants);
    ASSERT_EQ(res.size(), 2u);
    ASSERT_TRUE(res[0].success) << res[0].error;
    ASSERT_TRUE(res[1].success) << res[1].error;
    EXPECT_FALSE(res[0].usedGpu);
    EXPECT_TRUE(res[1].usedGpu);
    auto c = readFile(cpuJ.path);
    auto g = readFile(gpuJ.path);
    EXPECT_GT(c.size(), 100u);
    EXPECT_GT(g.size(), 100u);
    EXPECT_EQ(jpegDims(c), dims(80, 60));
    EXPECT_EQ(jpegDims(g), dims(80, 60));
    // Both are baseline JPEGs with SOI/EOI.
    EXPECT_EQ(c[0], 0xFF); EXPECT_EQ(c[1], 0xD8);
    EXPECT_EQ(g[0], 0xFF); EXPECT_EQ(g[1], 0xD8);
    EXPECT_EQ(c[c.size() - 2], 0xFF); EXPECT_EQ(c[c.size() - 1], 0xD9);
    EXPECT_EQ(g[g.size() - 2], 0xFF); EXPECT_EQ(g[g.size() - 1], 0xD9);
}
