// src/encode/GpuComputeJpegEncoderInternal.hpp — internals shared by the
// GpuComputeJpegEncoder*.cpp translation units (split from
// GpuComputeJpegEncoder.cpp): Annex K quantization/Huffman tables, table
// builders, the GLSL compute-shader source generator and the JFIF
// container byte helpers.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace volcano::encode::detail {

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

inline void buildHuff(const uint8_t* bits, const uint8_t* vals, int n,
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

inline void scaleQ(const uint8_t* base, int q, uint32_t* out) {
    q = std::clamp(q, 1, 100);
    int s = q < 50 ? 5000 / q : 200 - q * 2;
    for (int i = 0; i < 64; ++i)
        out[i] = uint32_t(std::clamp((base[i] * s + 50) / 100, 1, 255));
}

inline std::string makeShader() {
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
inline void u8(std::vector<uint8_t>& v, uint32_t b) {
    v.push_back(uint8_t(b));
}
inline void u16be(std::vector<uint8_t>& v, uint32_t w) {
    u8(v, w >> 8);
    u8(v, w & 0xff);
}
inline void marker(std::vector<uint8_t>& v, uint32_t m) {
    u8(v, 0xff);
    u8(v, m);
}
inline void dqt(std::vector<uint8_t>& v, uint32_t id, const uint32_t* q) {
    marker(v, 0xdb);
    u16be(v, 67);
    u8(v, id);
    for (int i = 0; i < 64; ++i) u8(v, q[kZig[i]]);
}
inline void dht(std::vector<uint8_t>& v, uint32_t tcth, const uint8_t* bits,
         const uint8_t* vals, int n) {
    marker(v, 0xc4);
    u16be(v, 19 + n);
    u8(v, tcth);
    for (int i = 0; i < 16; ++i) u8(v, bits[i]);
    for (int i = 0; i < n; ++i) u8(v, vals[i]);
}

inline void appendCom(std::vector<uint8_t>& out, const std::string& text) {
    size_t off = 0;
    while (off < text.size()) {
        size_t n = std::min<size_t>(65533, text.size() - off);
        marker(out, 0xfe);
        u16be(out, uint32_t(2 + n));
        out.insert(out.end(), text.begin() + off, text.begin() + off + n);
        off += n;
    }
}

inline bool writeBytes(const std::filesystem::path& path,
                const std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    std::fclose(f);
    return ok;
}

} // namespace volcano::encode::detail
