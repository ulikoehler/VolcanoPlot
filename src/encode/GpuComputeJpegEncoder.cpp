// volcano/encode/GpuComputeJpegEncoder.cpp
//
// Baseline JPEG in a Vulkan compute shader. One invocation per 16x16
// MCU: level-shift -> float DCT -> quantize -> zigzag -> Huffman with
// 0xFF stuffing into its own byte-aligned SSBO segment. DRI=1 restart
// markers make MCUs independent and parallel; the CPU only writes the
// JFIF container and concatenates segments.
#include "volcano/encode/GpuComputeJpegEncoder.hpp"

#include "volcano/core/Buffer.hpp"
#include "volcano/core/CommandBuffer.hpp"
#include "volcano/core/DescriptorPool.hpp"
#include "volcano/core/ShaderModule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace volcano::encode {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ---------------- Annex K tables ----------------
constexpr uint8_t kLumaQ[64] = {
    16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55,
    14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
    18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92,
    49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99};
constexpr uint8_t kChromaQ[64] = {
    17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99,
    24,26,56,99,99,99,99,99, 99,99,47,66,99,99,99,99,
    99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99,
    99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99};
constexpr uint8_t kZig[64] = {
    0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,
    27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,
    44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
constexpr uint8_t kDcLB[16]={0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0};
constexpr uint8_t kDcLV[12]={0,1,2,3,4,5,6,7,8,9,10,11};
constexpr uint8_t kDcCB[16]={0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0};
constexpr uint8_t kDcCV[12]={0,1,2,3,4,5,6,7,8,9,10,11};
constexpr uint8_t kAcLB[16]={0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d};
constexpr uint8_t kAcLV[162]={
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,
    0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,
    0xb1,0xc1,0x15,0x52,0xd1,0xf0,0x24,0x33,0x62,0x72,0x82,0x09,0x0a,
    0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,0x29,0x2a,0x34,0x35,
    0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,
    0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,
    0x68,0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,
    0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,
    0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,
    0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,
    0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,
    0xf5,0xf6,0xf7,0xf8,0xf9,0xfa};
constexpr uint8_t kAcCB[16]={0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77};
constexpr uint8_t kAcCV[162]={
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,
    0x07,0x61,0x71,0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,
    0xc1,0x09,0x23,0x33,0x52,0xf0,0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,
    0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,0x27,0x28,0x29,0x2a,
    0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,
    0x67,0x68,0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,
    0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,
    0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,
    0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,
    0xda,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,
    0xf5,0xf6,0xf7,0xf8,0xf9,0xfa};

void buildHuff(const uint8_t* bits, const uint8_t* vals, int n,
               uint32_t* out) {
    std::memset(out, 0, 256 * 4);
    uint32_t code = 0;
    int k = 0;
    for (int len = 1; len <= 16; ++len) {
        for (int j = 0; j < bits[len - 1] && k < n; ++j) {
            out[vals[k++]] = (uint32_t(len) << 16) | code;
            ++code;
        }
        code <<= 1;
    }
}

void scaleQ(const uint8_t* base, int q, uint32_t* out) {
    q = std::clamp(q, 1, 100);
    int s = q < 50 ? 5000 / q : 200 - q * 2;
    for (int i = 0; i < 64; ++i)
        out[i] = uint32_t(std::clamp((base[i] * s + 50) / 100, 1, 255));
}

std::string makeShader() {
    std::string cst;
    for (int u = 0; u < 8; ++u) {
        for (int x = 0; x < 8; ++x) {
            char b[32];
            std::snprintf(b, sizeof(b), "%.10e",
                          std::cos((2 * x + 1) * u * kPi / 16.0));
            cst += b;
            cst += (u * 8 + x == 63) ? "" : ",";
        }
    }
    static const char* kTemplate = R"GLSL(#version 460 core
layout(local_size_x = 64) in;
layout(push_constant, std430) uniform PC {
    uint width, height, mcusX, mcusY, segWords, total, mcuBase;
} pc;
layout(std430, set = 0, binding = 0) readonly buffer Src { uint px[]; };
layout(std430, set = 0, binding = 1) writeonly buffer Out { uint buf[]; };
layout(std430, set = 0, binding = 2) readonly buffer Tabs {
    uint qY[64]; uint qC[64];
    uint dcY[16]; uint acY[256]; uint dcC[16]; uint acC[256];
} tab;
const int ZZ[64] = int[](
    0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,
    27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,
    44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63);
const float CST[64] = float[](@CST@);

vec3 fetchRgb(int x, int y) {
    ivec2 p = ivec2(clamp(x, 0, int(pc.width) - 1),
                    clamp(y, 0, int(pc.height) - 1));
    uint v = px[p.y * int(pc.width) + p.x];
    vec3 c = vec3(float(v & 0xFFu), float((v >> 8) & 0xFFu),
                  float((v >> 16) & 0xFFu));
    float a = float((v >> 24) & 0xFFu) / 255.0;
    return c * a + vec3(255.0) * (1.0 - a);
}
float fetchY(int x, int y) {
    return dot(fetchRgb(x, y), vec3(0.299, 0.587, 0.114)) - 128.0;
}
float fetchC(int x, int y, bool cr) {
    vec3 acc = vec3(0.0);
    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
        acc += fetchRgb(x * 2 + dx, y * 2 + dy);
    }
    acc *= 0.25;
    return cr ? (0.5 * acc.r - 0.418688 * acc.g - 0.081312 * acc.b)
              : (-0.168736 * acc.r - 0.331264 * acc.g + 0.5 * acc.b);
}

uint bitBuf, wordAcc, segBase, byteCnt, outWord;
int bitLen, wordBytes;
void putb(uint b) {
    wordAcc |= b << uint(wordBytes * 8);
    ++wordBytes; ++byteCnt;
    if (wordBytes == 4) {
        if (outWord < pc.segWords) buf[segBase + outWord] = wordAcc;
        ++outWord; wordAcc = 0u; wordBytes = 0;
    }
}
void emitBits(uint code, int len) {
    bitBuf = (bitBuf << len) | code;
    bitLen += len;
    while (bitLen >= 8) {
        uint b = (bitBuf >> uint(bitLen - 8)) & 0xffu;
        bitLen -= 8;
        bitBuf &= (1u << uint(bitLen)) - 1u;
        putb(b);
        if (b == 0xffu) putb(0u);
    }
}
void emitH(uint h) { emitBits(h & 0xffffu, int(h >> 16)); }
int catOf(int v) {
    int a = abs(v), s = 0;
    while (a != 0) { ++s; a >>= 1; }
    return s;
}
uint lowBits(int v, int s) {
    if (s <= 0) return 0u;
    return uint(v < 0 ? v - 1 : v) & ((1u << uint(s)) - 1u);
}
void fdctq(in float f[64], out int q[64], bool chroma) {
    float tmp[64];
    for (int y = 0; y < 8; ++y) for (int u = 0; u < 8; ++u) {
        float s = 0.0;
        for (int x = 0; x < 8; ++x) s += f[y * 8 + x] * CST[u * 8 + x];
        tmp[y * 8 + u] = s;
    }
    for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) {
        float s = 0.0;
        for (int y = 0; y < 8; ++y) s += tmp[y * 8 + u] * CST[v * 8 + y];
        float c = (u == 0 ? 0.7071067811865476 : 1.0) *
                  (v == 0 ? 0.7071067811865476 : 1.0);
        float qt = chroma ? float(tab.qC[v * 8 + u])
                          : float(tab.qY[v * 8 + u]);
        q[v * 8 + u] = int(round(0.25 * c * s / qt));
    }
}
void encBlock(in int q[64], inout int pred, bool chroma) {
    int diff = q[0] - pred;
    pred = q[0];
    int s = catOf(diff);
    emitH(chroma ? tab.dcC[s] : tab.dcY[s]);
    emitBits(lowBits(diff, s), s);
    int run = 0;
    for (int k = 1; k < 64; ++k) {
        int v = q[ZZ[k]];
        if (v == 0) { ++run; continue; }
        while (run > 15) {
            emitH(chroma ? tab.acC[240] : tab.acY[240]);
            run -= 16;
        }
        int sz = catOf(v);
        emitH(chroma ? tab.acC[(run << 4) | sz]
                     : tab.acY[(run << 4) | sz]);
        emitBits(lowBits(v, sz), sz);
        run = 0;
    }
    if (run > 0) emitH(chroma ? tab.acC[0] : tab.acY[0]);
}
void main() {
    uint mcu = gl_GlobalInvocationID.x;
    if (mcu >= pc.total) return;
    uint gMcu = mcu + pc.mcuBase;
    segBase = pc.total + mcu * pc.segWords;
    bitBuf = 0u; bitLen = 0; wordAcc = 0u; wordBytes = 0;
    byteCnt = 0u; outWord = 0u;
    int mx = int(gMcu % pc.mcusX), my = int(gMcu / pc.mcusX);
    int predY = 0, predCb = 0, predCr = 0;
    for (int b = 0; b < 4; ++b) {
        int bx = mx * 16 + (b & 1) * 8, by = my * 16 + (b >> 1) * 8;
        float f[64];
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
            f[y * 8 + x] = fetchY(bx + x, by + y);
        int q[64];
        fdctq(f, q, false);
        encBlock(q, predY, false);
    }
    for (int c = 0; c < 2; ++c) {
        float f[64];
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
            f[y * 8 + x] = fetchC(mx * 8 + x, my * 8 + y, c == 1);
        int q[64];
        fdctq(f, q, true);
        if (c == 0) encBlock(q, predCb, true);
        else        encBlock(q, predCr, true);
    }
    if (bitLen > 0) emitBits((1u << uint(8 - bitLen)) - 1u, 8 - bitLen);
    if (wordBytes > 0) {
        if (outWord < pc.segWords) buf[segBase + outWord] = wordAcc;
        ++outWord;
    }
    buf[mcu] = byteCnt;
}
)GLSL";
    std::string out = kTemplate;
    auto pos = out.find("@CST@");
    if (pos != std::string::npos) out.replace(pos, 5, cst);
    return out;
}

// ---------------- JFIF container helpers ----------------
void u8(std::vector<uint8_t>& v, uint32_t b) {
    v.push_back(uint8_t(b));
}
void u16be(std::vector<uint8_t>& v, uint32_t w) {
    u8(v, w >> 8);
    u8(v, w & 0xff);
}
void marker(std::vector<uint8_t>& v, uint32_t m) {
    u8(v, 0xff);
    u8(v, m);
}
void dqt(std::vector<uint8_t>& v, uint32_t id, const uint32_t* q) {
    marker(v, 0xdb);
    u16be(v, 67);
    u8(v, id);
    for (int i = 0; i < 64; ++i) u8(v, q[kZig[i]]);
}
void dht(std::vector<uint8_t>& v, uint32_t tcth, const uint8_t* bits,
         const uint8_t* vals, int n) {
    marker(v, 0xc4);
    u16be(v, 19 + n);
    u8(v, tcth);
    for (int i = 0; i < 16; ++i) u8(v, bits[i]);
    for (int i = 0; i < n; ++i) u8(v, vals[i]);
}

void appendCom(std::vector<uint8_t>& out, const std::string& text) {
    size_t off = 0;
    while (off < text.size()) {
        size_t n = std::min<size_t>(65533, text.size() - off);
        marker(out, 0xfe);
        u16be(out, uint32_t(2 + n));
        out.insert(out.end(), text.begin() + off, text.begin() + off + n);
        off += n;
    }
}

bool writeBytes(const std::filesystem::path& path,
                const std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    std::fclose(f);
    return ok;
}

} // namespace

struct GpuComputeJpegEncoder::Impl {
    vk::UniqueDescriptorSetLayout descLayout;
    vk::UniquePipelineLayout pipelineLayout;
    vk::UniquePipeline pipeline;
    core::ShaderModule shader;
    bool ready = false;
};

GpuComputeJpegEncoder::GpuComputeJpegEncoder(vk::Device device, vk::Queue queue,
                                             vk::CommandPool pool,
                                             VmaAllocator allocator)
    : impl_(std::make_unique<Impl>()), device_(device), queue_(queue),
      pool_(pool), allocator_(allocator) {
    auto spv = core::ShaderModule::compileGlsl(makeShader(), "comp");
    impl_->shader = core::ShaderModule(device, spv);

    vk::DescriptorSetLayoutBinding bindings[3];
    for (int i = 0; i < 3; ++i)
        bindings[i].setBinding(i)
                   .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                   .setDescriptorCount(1)
                   .setStageFlags(vk::ShaderStageFlagBits::eCompute);
    vk::DescriptorSetLayoutCreateInfo dlci{};
    dlci.setBindings(bindings);
    impl_->descLayout = device.createDescriptorSetLayoutUnique(dlci);

    vk::PushConstantRange pc{};
    pc.setStageFlags(vk::ShaderStageFlagBits::eCompute).setOffset(0)
      .setSize(7 * sizeof(uint32_t));
    vk::PipelineLayoutCreateInfo plci{};
    plci.setSetLayouts(impl_->descLayout.get()).setPushConstantRanges(pc);
    impl_->pipelineLayout = device.createPipelineLayoutUnique(plci);

    vk::ComputePipelineCreateInfo ci{};
    ci.stage.setStage(vk::ShaderStageFlagBits::eCompute)
        .setModule(impl_->shader.handle()).setPName("main");
    ci.setLayout(impl_->pipelineLayout.get());
    auto res = device.createComputePipelineUnique(nullptr, ci);
    if (res.result != vk::Result::eSuccess)
        throw std::runtime_error("GpuComputeJpegEncoder pipeline failed");
    impl_->pipeline = std::move(res.value);
    impl_->ready = true;
}

GpuComputeJpegEncoder::~GpuComputeJpegEncoder() = default;

EncodeResult GpuComputeJpegEncoder::encodeBuffer(vk::Buffer rgbaBuffer,
                                                 uint32_t width,
                                                 uint32_t height) {
    EncodeResult res;
    if (!impl_ || !impl_->ready) {
        res.error = "GPU JPEG pipeline unavailable";
        return res;
    }
    if (width == 0 || height == 0) {
        res.error = "invalid image dimensions";
        return res;
    }
    if (width > 65535 || height > 65535) {
        res.error = "image too large for baseline JPEG";
        return res;
    }

    // Tables: qY[64] qC[64] dcY[16] acY[256] dcC[16] acC[256] = 672.
    // buildHuff zero-fills 256 words per table, so the order below is
    // intentional (later tables overwrite the unused tails, matching
    // p51_gpujpeg).
    std::vector<uint32_t> tables(672, 0);
    scaleQ(kLumaQ, quality_, tables.data());
    scaleQ(kChromaQ, quality_, tables.data() + 64);
    buildHuff(kDcLB, kDcLV, 12, tables.data() + 128);
    buildHuff(kAcLB, kAcLV, 162, tables.data() + 144);
    buildHuff(kDcCB, kDcCV, 12, tables.data() + 400);
    buildHuff(kAcCB, kAcCV, 162, tables.data() + 416);

    const size_t tableBytes = tables.size() * sizeof(uint32_t);
    core::BufferDesc tabDesc{};
    tabDesc.size = tableBytes;
    tabDesc.usage = core::BufferUsage::Storage;
    tabDesc.hostVisible = true;
    core::Buffer tabBuf(allocator_, tabDesc);
    std::memcpy(tabBuf.mappedData(), tables.data(), tableBytes);

    const uint32_t mcusX = (width + 15) / 16;
    const uint32_t mcusY = (height + 15) / 16;
    const uint64_t totalMcus64 = uint64_t(mcusX) * mcusY;
    if (totalMcus64 > 0x7fffffffULL) {
        res.error = "too many JPEG MCUs";
        return res;
    }
    const uint32_t totalMcus = uint32_t(totalMcus64);
    // 4 KiB per MCU is a safe worst-case Huffman segment (6 blocks x
    // ~420 bytes incl. 0xFF stuffing). Segments are chunked to bound VRAM.
    constexpr uint32_t kSegWords = 1024;
    constexpr uint32_t kSegBytes = kSegWords * 4;
    constexpr size_t kMaxChunkBytes = 64ull << 20;
    const size_t bytesPerMcu = size_t(kSegWords + 1) * 4;
    const uint32_t maxChunkMcus =
        uint32_t(std::max<size_t>(1, kMaxChunkBytes / bytesPerMcu));

    // Container header.
    std::vector<uint8_t> out;
    out.reserve(size_t(width) * height / 2 + 4096);
    marker(out, 0xd8); // SOI
    marker(out, 0xe0); // APP0 JFIF
    u16be(out, 16);
    for (char c : {'J', 'F', 'I', 'F', '\0'}) u8(out, uint8_t(c));
    u8(out, 1); u8(out, 1);
    const bool hasDpi = dpi_ > 0.0f;
    u8(out, hasDpi ? 1 : 0);
    const uint32_t dens = hasDpi
        ? uint32_t(std::clamp(std::lround(dpi_), 1l, 65535l)) : 1u;
    u16be(out, dens);
    u16be(out, dens);
    u8(out, 0); u8(out, 0);
    for (auto& [k, v] : metadata_)
        appendCom(out, k + "=" + v);
    dqt(out, 0, tables.data());
    dqt(out, 1, tables.data() + 64);
    marker(out, 0xc0); // SOF0
    u16be(out, 17);
    u8(out, 8);
    u16be(out, height);
    u16be(out, width);
    u8(out, 3);
    u8(out, 1); u8(out, 0x22); u8(out, 0);
    u8(out, 2); u8(out, 0x11); u8(out, 1);
    u8(out, 3); u8(out, 0x11); u8(out, 1);
    dht(out, 0x00, kDcLB, kDcLV, 12);
    dht(out, 0x10, kAcLB, kAcLV, 162);
    dht(out, 0x01, kDcCB, kDcCV, 12);
    dht(out, 0x11, kAcCB, kAcCV, 162);
    marker(out, 0xdd); // DRI: restart every MCU
    u16be(out, 4);
    u16be(out, 1);
    marker(out, 0xda); // SOS
    u16be(out, 12);
    u8(out, 3);
    u8(out, 1); u8(out, 0x00);
    u8(out, 2); u8(out, 0x11);
    u8(out, 3); u8(out, 0x11);
    u8(out, 0); u8(out, 63); u8(out, 0);

    const uint32_t srcBytes = width * height * 4;
    for (uint32_t base = 0; base < totalMcus; base += maxChunkMcus) {
        const uint32_t chunkTotal =
            std::min<uint32_t>(maxChunkMcus, totalMcus - base);
        const size_t outBytes = size_t(chunkTotal) * bytesPerMcu;

        core::BufferDesc outDesc{};
        outDesc.size = outBytes;
        outDesc.usage = core::BufferUsage::Storage;
        outDesc.hostVisible = true;
        outDesc.hostCached = true;
        core::Buffer outBuf(allocator_, outDesc);

        vk::DescriptorPoolSize ps{};
        ps.setType(vk::DescriptorType::eStorageBuffer).setDescriptorCount(3);
        core::DescriptorPool descPool(device_, {ps}, 1);
        vk::DescriptorSet set = descPool.allocate(impl_->descLayout.get());
        vk::DescriptorBufferInfo infos[3];
        infos[0].setBuffer(rgbaBuffer).setOffset(0).setRange(srcBytes);
        infos[1].setBuffer(outBuf.handle()).setOffset(0).setRange(outBytes);
        infos[2].setBuffer(tabBuf.handle()).setOffset(0).setRange(tableBytes);
        vk::WriteDescriptorSet writes[3];
        for (int i = 0; i < 3; ++i)
            writes[i].setDstSet(set).setDstBinding(i)
                     .setDescriptorType(vk::DescriptorType::eStorageBuffer)
                     .setBufferInfo(infos[i]);
        device_.updateDescriptorSets(writes, {});

        {
            core::OneTimeCommands cmd(device_, pool_, queue_);
            // Ensure a previous resize submit's shader writes are visible.
            vk::MemoryBarrier mb{
                vk::AccessFlagBits::eShaderWrite,
                vk::AccessFlagBits::eShaderRead};
            cmd.handle().pipelineBarrier(
                vk::PipelineStageFlagBits::eComputeShader,
                vk::PipelineStageFlagBits::eComputeShader,
                {}, mb, {}, {});
            cmd.handle().bindPipeline(vk::PipelineBindPoint::eCompute,
                                      impl_->pipeline.get());
            cmd.handle().bindDescriptorSets(
                vk::PipelineBindPoint::eCompute, impl_->pipelineLayout.get(),
                0, set, {});
            uint32_t pcv[7] = {width, height, mcusX, mcusY, kSegWords,
                               chunkTotal, base};
            cmd.handle().pushConstants(impl_->pipelineLayout.get(),
                                       vk::ShaderStageFlagBits::eCompute, 0,
                                       uint32_t(sizeof(pcv)), pcv);
            cmd.handle().dispatch((chunkTotal + 63) / 64, 1, 1);
        }

        outBuf.invalidate();
        const uint32_t* words =
            static_cast<const uint32_t*>(outBuf.mappedData());
        bool overflow = false;
        for (uint32_t i = 0; i < chunkTotal; ++i) {
            if (words[i] > kSegBytes) { overflow = true; break; }
        }
        if (overflow) {
            res.error = "JPEG compute segment overflow";
            return res;
        }
        for (uint32_t i = 0; i < chunkTotal; ++i) {
            const uint8_t* seg = reinterpret_cast<const uint8_t*>(
                words + chunkTotal + size_t(i) * kSegWords);
            out.insert(out.end(), seg, seg + words[i]);
            if (base + i + 1 < totalMcus) {
                marker(out, 0xd0 + ((base + i) % 8));
            }
        }
    }
    marker(out, 0xd9); // EOI
    res.success = true;
    res.bytes = std::move(out);
    return res;
}

EncodeResult GpuComputeJpegEncoder::encode(std::span<const uint8_t> rgba,
                                           uint32_t width, uint32_t height) {
    if (width == 0 || height == 0 || rgba.size() < size_t(width) * height * 4)
        return {false, {}, "invalid input buffer"};
    const size_t bytes = size_t(width) * height * 4;
    core::BufferDesc desc{};
    desc.size = bytes;
    desc.usage = core::BufferUsage::Storage;
    desc.hostVisible = true;
    core::Buffer inBuf(allocator_, desc);
    std::memcpy(inBuf.mappedData(), rgba.data(), bytes);
    return encodeBuffer(inBuf.handle(), width, height);
}

bool GpuComputeJpegEncoder::encodeToFile(std::span<const uint8_t> rgba,
                                         uint32_t width, uint32_t height,
                                         const std::filesystem::path& path) {
    auto res = encode(rgba, width, height);
    return res.success && writeBytes(path, res.bytes);
}

} // namespace volcano::encode
