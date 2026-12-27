#include "image.h"

#include <stdlib.h>

namespace i2m {

// ───────────────────────────── PNG ─────────────────────────────
namespace {
struct BitW {                                               // deflate：低位先送
    std::vector<u8>& o; u32 acc = 0; int n = 0;
    void put(u32 v, int bits) { acc |= v << n; n += bits; while (n >= 8) { o.push_back((u8)acc); acc >>= 8; n -= 8; } }
    void huff(u32 code, int bits) { u32 r = 0; for (int i = 0; i < bits; i++) r |= ((code >> i) & 1) << (bits - 1 - i); put(r, bits); }
    void flush() { if (n) { o.push_back((u8)acc); acc = 0; n = 0; } }
};
const u16 LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const u8 LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const u16 DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const u8 DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
void lit(BitW& b, int v) {
    if (v < 144) b.huff(0x30 + v, 8); else if (v < 256) b.huff(0x190 + v - 144, 9); else if (v < 280) b.huff(v - 256, 7); else b.huff(0xC0 + v - 280, 8);
}
// 一段資料壓成一個（不是最後的）deflate 區塊，結尾對齊到位元組，所以可以分段平行壓再接起來
void deflateChunk(const u8* d, size_t n, std::vector<u8>& out, bool last) {
    BitW b{out};
    b.put(0, 1); b.put(1, 2);
    const int HB = 14, W = 32768;
    std::vector<i32> head(1 << HB, -1), prev(W, -1);
    auto h3 = [&](size_t i) { return ((u32)d[i] * 2654435761U ^ (u32)d[i + 1] * 40503U ^ (u32)d[i + 2] * 2246822519U) >> (32 - HB); };
    size_t i = 0;
    while (i < n) {
        int bl = 0, bd = 0;
        if (i + 2 < n) {
            u32 h = h3(i);
            i32 p = head[h];
            int chain = 12;
            while (p >= 0 && (i - (size_t)p) < (size_t)W && chain-- > 0) {
                int l = 0, mx = (int)mmin((size_t)258, n - i);
                while (l < mx && d[p + l] == d[i + l]) l++;
                if (l > bl) { bl = l; bd = (int)(i - p); if (l >= 128) break; }
                p = prev[p & (W - 1)];
            }
        }
        if (bl >= 4) {
            int lc = 28; while (LEN_BASE[lc] > bl) lc--;
            lit(b, 257 + lc); if (LEN_EXTRA[lc]) b.put((u32)(bl - LEN_BASE[lc]), LEN_EXTRA[lc]);
            int dc = 29; while (DIST_BASE[dc] > bd) dc--;
            b.huff((u32)dc, 5); if (DIST_EXTRA[dc]) b.put((u32)(bd - DIST_BASE[dc]), DIST_EXTRA[dc]);
            for (int k = 0; k < bl; k++, i++) if (i + 2 < n) { u32 h = h3(i); prev[i & (W - 1)] = head[h]; head[h] = (i32)i; }
        } else {
            lit(b, d[i]);
            if (i + 2 < n) { u32 h = h3(i); prev[i & (W - 1)] = head[h]; head[h] = (i32)i; }
            i++;
        }
    }
    lit(b, 256);
    // 空的「不壓縮」區塊：把位元補齊到位元組
    b.put(last ? 1 : 0, 1); b.put(0, 2); b.flush();
    out.push_back(0); out.push_back(0); out.push_back(255); out.push_back(255);
}
std::vector<u8> zlibCompress(const u8* d, size_t n) {
    const size_t CH = 1 << 18;
    size_t nc = mmax<size_t>(1, (n + CH - 1) / CH);
    std::vector<std::vector<u8>> part(nc);
    parallelFor(nc, [&](size_t i) { size_t a = i * CH, e = mmin(n, a + CH); deflateChunk(d + a, e - a, part[i], i + 1 == nc); });
    std::vector<u8> out{0x78, 0x01};
    for (auto& p : part) out.insert(out.end(), p.begin(), p.end());
    u32 s1 = 1, s2 = 0;
    for (size_t k = 0; k < n;) { size_t e = mmin(n, k + 5552); for (; k < e; k++) { s1 += d[k]; s2 += s1; } s1 %= 65521; s2 %= 65521; }
    u32 ad = (s2 << 16) | s1;
    for (int k = 3; k >= 0; k--) out.push_back((u8)(ad >> (k * 8)));
    return out;
}
}  // namespace

std::vector<u8> encodePng(const u8* px, int w, int h) {
    const int ch = 3;
    size_t stride = (size_t)w * ch;
    std::vector<u8> raw((stride + 1) * (size_t)h);
    parallelFor((size_t)h, [&](size_t y) {
        const u8* row = px + stride * y; const u8* up = y ? row - stride : nullptr;
        long best = -1; int bf = 0;
        auto pred = [&](int f, size_t x) {
            int a = x >= (size_t)ch ? row[x - ch] : 0, b = up ? up[x] : 0, c = (up && x >= (size_t)ch) ? up[x - ch] : 0;
            if (f == 1) return a;
            if (f == 2) return b;
            if (f == 4) { int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c); return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); }
            return 0;
        };
        for (int f : {1, 2, 4}) { long sum = 0; for (size_t x = 0; x < stride; x += 3) { u8 o = (u8)(row[x] - pred(f, x)); sum += o < 128 ? o : 256 - o; } if (best < 0 || sum < best) { best = sum; bf = f; } }
        u8* dst = raw.data() + (stride + 1) * y;
        dst[0] = (u8)bf;
        for (size_t x = 0; x < stride; x++) dst[1 + x] = (u8)(row[x] - pred(bf, x));
    }, 16);
    std::vector<u8> z = zlibCompress(raw.data(), raw.size()), out{137, 80, 78, 71, 13, 10, 26, 10};
    auto chunk = [&](const char* type, const u8* data, size_t n) {
        for (int k = 3; k >= 0; k--) out.push_back((u8)(n >> (k * 8)));
        size_t at = out.size();
        out.insert(out.end(), type, type + 4);
        if (n) out.insert(out.end(), data, data + n);
        u32 c = crc32(out.data() + at, n + 4);
        for (int k = 3; k >= 0; k--) out.push_back((u8)(c >> (k * 8)));
    };
    u8 hd[13] = {(u8)(w >> 24), (u8)(w >> 16), (u8)(w >> 8), (u8)w, (u8)(h >> 24), (u8)(h >> 16), (u8)(h >> 8), (u8)h, 8, 2, 0, 0, 0};
    chunk("IHDR", hd, 13); chunk("IDAT", z.data(), z.size()); chunk("IEND", nullptr, 0);
    return out;
}
bool writePng(const std::string& path, const Image& im) { auto d = encodePng(im.px.data(), im.w, im.h); return writeFile(path, d.data(), d.size()); }

// ───────────────────────────── JPEG ─────────────────────────────
namespace {
const u8 ZZ[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                   35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
const u8 QY[64] = {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
                   18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
const u8 QC[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
                   99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};
const u8 DCL_N[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, DCC_N[16] = {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0};
const u8 DC_V[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const u8 ACL_N[16] = {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d}, ACC_N[16] = {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77};
const u8 ACL_V[162] = {
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73,
    0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9,
    0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
const u8 ACC_V[162] = {
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1,
    0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a,
    0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7,
    0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
struct Huff { u16 code[256]; u8 len[256]; };
Huff mkHuff(const u8* n, const u8* v) {
    Huff h; memset(&h, 0, sizeof h);
    u32 c = 0; int k = 0;
    for (int l = 1; l <= 16; l++) { for (int i = 0; i < n[l - 1]; i++) { h.code[v[k]] = (u16)c++; h.len[v[k]] = (u8)l; k++; } c <<= 1; }
    return h;
}
struct JBits {                                              // JPEG：高位先送，0xFF 後面補 0
    std::vector<u8>& o; u64 acc = 0; int n = 0;
    inline void put(u32 v, int bits) { acc = (acc << bits) | (v & ((1u << bits) - 1)); n += bits; while (n >= 8) { u8 b = (u8)(acc >> (n - 8)); o.push_back(b); if (b == 0xFF) o.push_back(0); n -= 8; } }
    void flush() { if (n) put(0x7F, 8 - n); n = 0; acc = 0; }
};
inline void fdct(f32* d) {                                  // AAN 快速 DCT（輸出帶比例，由量化表吸收）
    auto pass = [](f32* p, int s) {
        f32 t0 = p[0] + p[7 * s], t7 = p[0] - p[7 * s], t1 = p[s] + p[6 * s], t6 = p[s] - p[6 * s], t2 = p[2 * s] + p[5 * s], t5 = p[2 * s] - p[5 * s], t3 = p[3 * s] + p[4 * s], t4 = p[3 * s] - p[4 * s];
        f32 a = t0 + t3, b = t0 - t3, c = t1 + t2, e = t1 - t2;
        p[0] = a + c; p[4 * s] = a - c;
        f32 z = (e + b) * 0.707106781f;
        p[2 * s] = b + z; p[6 * s] = b - z;
        a = t4 + t5; c = t5 + t6; e = t6 + t7;
        f32 z5 = (a - e) * 0.382683433f, z2 = 0.541196100f * a + z5, z4 = 1.306562965f * e + z5, z3 = c * 0.707106781f, z11 = t7 + z3, z13 = t7 - z3;
        p[5 * s] = z13 + z2; p[3 * s] = z13 - z2; p[s] = z11 + z4; p[7 * s] = z11 - z4;
    };
    for (int i = 0; i < 8; i++) pass(d + i * 8, 1);
    for (int i = 0; i < 8; i++) pass(d + i, 8);
}
void encBlock(JBits& b, f32* d, const f32* q, int& dc, const Huff& hd, const Huff& ha) {
    fdct(d);
    int v[64];
    for (int i = 0; i < 64; i++) { f32 x = d[ZZ[i]] * q[ZZ[i]]; v[i] = (int)(x < 0 ? x - 0.5f : x + 0.5f); }
    auto bits = [](int x) { return 32 - __builtin_clz((u32)(x < 0 ? -x : x)); };
    int diff = v[0] - dc; dc = v[0];
    if (!diff) b.put(hd.code[0], hd.len[0]);
    else { int s = bits(diff); b.put(hd.code[s], hd.len[s]); b.put((u32)(diff < 0 ? diff - 1 : diff), s); }
    int end = 63; while (end > 0 && !v[end]) end--;
    int run = 0;
    for (int i = 1; i <= end; i++) {
        if (!v[i]) { run++; continue; }
        while (run > 15) { b.put(ha.code[0xF0], ha.len[0xF0]); run -= 16; }
        int s = bits(v[i]), sym = run * 16 + s;
        b.put(ha.code[sym], ha.len[sym]); b.put((u32)(v[i] < 0 ? v[i] - 1 : v[i]), s);
        run = 0;
    }
    if (end < 63) b.put(ha.code[0], ha.len[0]);
}
}  // namespace

void encodeJpeg(const u8* rgb, int w, int h, int quality, std::vector<u8>& out, bool sub) {
    static const Huff HDL = mkHuff(DCL_N, DC_V), HDC = mkHuff(DCC_N, DC_V), HAL = mkHuff(ACL_N, ACL_V), HAC = mkHuff(ACC_N, ACC_V);
    quality = mclamp(quality, 1, 100);
    int sc = quality < 50 ? 5000 / quality : 200 - quality * 2;
    u8 ty[64], tc[64]; f32 qy_[64], qc_[64];
    static const f32 A[8] = {1.0f, 1.387039845f, 1.306562965f, 1.175875602f, 1.0f, 0.785694958f, 0.541196100f, 0.275899379f};
    for (int i = 0; i < 64; i++) {
        ty[i] = (u8)mclamp((QY[i] * sc + 50) / 100, 1, 255); tc[i] = (u8)mclamp((QC[i] * sc + 50) / 100, 1, 255);
        f32 k = 1.0f / (A[i >> 3] * A[i & 7] * 8);
        qy_[i] = k / ty[i]; qc_[i] = k / tc[i];
    }
    out.clear();
    auto w16 = [&](int v) { out.push_back((u8)(v >> 8)); out.push_back((u8)v); };
    auto mark = [&](int m) { out.push_back(0xFF); out.push_back((u8)m); };
    mark(0xD8);
    mark(0xE0); w16(16); for (u8 c : {0x4A, 0x46, 0x49, 0x46, 0, 1, 1, 0, 0, 1, 0, 1, 0, 0}) out.push_back(c);
    mark(0xDB); w16(132); out.push_back(0); for (int i = 0; i < 64; i++) out.push_back(ty[ZZ[i]]); out.push_back(1); for (int i = 0; i < 64; i++) out.push_back(tc[ZZ[i]]);
    mark(0xC0); w16(17); out.push_back(8); w16(h); w16(w); out.push_back(3);
    out.push_back(1); out.push_back(sub ? 0x22 : 0x11); out.push_back(0); out.push_back(2); out.push_back(0x11); out.push_back(1); out.push_back(3); out.push_back(0x11); out.push_back(1);
    auto dht = [&](int id, const u8* n, const u8* v, int cnt) { mark(0xC4); w16(19 + cnt); out.push_back((u8)id); out.insert(out.end(), n, n + 16); out.insert(out.end(), v, v + cnt); };
    dht(0x00, DCL_N, DC_V, 12); dht(0x10, ACL_N, ACL_V, 162); dht(0x01, DCC_N, DC_V, 12); dht(0x11, ACC_N, ACC_V, 162);
    int M = sub ? 16 : 8, mw = (w + M - 1) / M, mh = (h + M - 1) / M;
    mark(0xDD); w16(4); w16(mw);
    mark(0xDA); w16(12); for (u8 c : {3, 1, 0, 2, 0x11, 3, 0x11, 0, 63, 0}) out.push_back(c);
    std::vector<std::vector<u8>> rows((size_t)mh);
    parallelFor((size_t)mh, [&](size_t my) {
        std::vector<u8>& o = rows[my]; o.reserve((size_t)mw * M * 4);
        JBits b{o};
        int d0 = 0, d1 = 0, d2 = 0;
        f32 Y[256], U[256], V[256], blk[64];
        for (int mx = 0; mx < mw; mx++) {
            for (int y = 0; y < M; y++) {
                const u8* row = rgb + (size_t)mmin((int)my * M + y, h - 1) * w * 3;
                for (int x = 0; x < M; x++) {
                    const u8* p = row + mmin(mx * M + x, w - 1) * 3;
                    f32 r = p[0], g = p[1], bl = p[2]; int k = y * M + x;
                    Y[k] = 0.299f * r + 0.587f * g + 0.114f * bl - 128;
                    U[k] = -0.168736f * r - 0.331264f * g + 0.5f * bl;
                    V[k] = 0.5f * r - 0.418688f * g - 0.081312f * bl;
                }
            }
            if (sub) {
                for (int by = 0; by < 2; by++) for (int bx = 0; bx < 2; bx++) {
                    for (int y = 0; y < 8; y++) memcpy(blk + y * 8, Y + (by * 8 + y) * 16 + bx * 8, 32);
                    encBlock(b, blk, qy_, d0, HDL, HAL);
                }
                for (int c = 0; c < 2; c++) {
                    f32* S = c ? V : U;
                    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { f32* s = S + y * 32 + x * 2; blk[y * 8 + x] = (s[0] + s[1] + s[16] + s[17]) * 0.25f; }
                    encBlock(b, blk, qc_, c ? d2 : d1, HDC, HAC);
                }
            } else {
                encBlock(b, Y, qy_, d0, HDL, HAL); encBlock(b, U, qc_, d1, HDC, HAC); encBlock(b, V, qc_, d2, HDC, HAC);
            }
        }
        b.flush();
        if (my + 1 < (size_t)mh) { o.push_back(0xFF); o.push_back((u8)(0xD0 + (my & 7))); }
    }, 2);
    for (auto& r : rows) out.insert(out.end(), r.begin(), r.end());
    mark(0xD9);
}
bool writeImage(const std::string& path, const Image& im, int quality) {
    size_t d = path.rfind('.');
    std::string e = d == std::string::npos ? "" : path.substr(d);
    if (e == ".jpg" || e == ".jpeg") { std::vector<u8> o; encodeJpeg(im.px.data(), im.w, im.h, quality, o, quality < 90); return writeFile(path, o.data(), o.size()); }
    return writePng(path, im);
}

// ───────────────────────────── 讀檔與小工具 ─────────────────────────────
static std::string shq(const std::string& s) { std::string o = "'"; for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; } return o + "'"; }
// 用 ffmpeg 解成 P6（彩色）或 P5（一個頻道）
static bool pipeImage(const std::string& path, const char* how, int ch, int* w, int* h, std::vector<u8>& out) {
    FILE* f = popen(("ffmpeg -v error -nostdin -i " + shq(path) + " -frames:v 1 " + how + " -f image2pipe - 2>/dev/null").c_str(), "r"); if (!f) return false; std::string d; char buf[65536]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) d.append(buf, n); pclose(f);
    int mx = 0, at = 0; if (sscanf(d.c_str(), ch == 3 ? "P6 %d %d %d%n" : "P5 %d %d %d%n", w, h, &mx, &at) < 3 || *w < 1 || *h < 1 || d.size() < (size_t)at + 1 + (size_t)*w * (size_t)*h * (size_t)ch) return false;
    out.assign(d.begin() + at + 1, d.begin() + at + 1 + (std::ptrdiff_t)((size_t)*w * (size_t)*h * (size_t)ch)); return true;
}
// 有沒有透明（只看檔頭）：PNG 的顏色種類 4、6 或有 tRNS；WebP 的 VP8X 旗標、VP8L
static bool seeThrough(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false; u8 b[4096]; const size_t n = fread(b, 1, sizeof b, f); fclose(f); if (n < 32) return false;
    if (!memcmp(b, "\x89PNG", 4)) { if (b[25] & 4) return true; for (size_t i = 33; i + 4 < n; i++) if (!memcmp(b + i, "tRNS", 4)) return true; return false; }
    return !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4) && ((!memcmp(b + 12, "VP8X", 4) && (b[20] & 0x10)) || !memcmp(b + 12, "VP8L", 4));
}
bool loadImage(const std::string& path, Image& out, std::string* err) {
    if (!fileExists(path)) { if (err) *err = "找不到圖檔 " + path; return false; }
    int w = 0, h = 0; std::vector<u8> px; if (!pipeImage(path, "-c:v ppm", 3, &w, &h, px)) { if (err) *err = "解不開圖檔 " + path + "（要裝 ffmpeg）"; return false; } out = Image(w, h); out.px = std::move(px);
    if (seeThrough(path)) {                                                   // 去背的圖：墊上白底，記住哪裡是透明的
        int aw = 0, ah = 0; std::vector<u8> a; if (pipeImage(path, "-vf alphaextract -c:v pgm -pix_fmt gray", 1, &aw, &ah, a) && aw == w && ah == h && std::any_of(a.begin(), a.end(), [](u8 v) { return v < 255; })) { for (size_t i = 0; i < a.size(); i++) for (size_t c = 0; c < 3; c++) { u8& p = out.px[i * 3 + c]; p = (u8)((p * a[i] + 255 * (255 - a[i]) + 127) / 255); } out.a = std::move(a); }
    }
    return true;
}
Image resize(const Image& im, int w, int h) {
    Image o(w, h); if (!im.a.empty()) o.a.resize((size_t)w * (size_t)h);
    f32 sx = (f32)im.w / w, sy = (f32)im.h / h;
    parallelFor((size_t)h, [&](size_t y) {
        for (int x = 0; x < w; x++) {
            f32 x0 = x * sx, x1 = (x + 1) * sx, y0 = y * sy, y1 = (y + 1) * sy;
            if (sx < 1) { f32 c = (x0 + x1) / 2; x0 = c - 0.5f; x1 = c + 0.5f; }
            if (sy < 1) { f32 c = (y0 + y1) / 2; y0 = c - 0.5f; y1 = c + 0.5f; }
            f32 s[3] = {0, 0, 0}, wt = 0;
            for (int j = (int)floorf(y0); j < (int)ceilf(y1); j++) for (int i = (int)floorf(x0); i < (int)ceilf(x1); i++) {
                f32 k = (mmin(x1, i + 1.0f) - mmax(x0, (f32)i)) * (mmin(y1, j + 1.0f) - mmax(y0, (f32)j));
                if (k <= 0) continue;
                const u8* p = im.at(mclamp(i, 0, im.w - 1), mclamp(j, 0, im.h - 1));
                for (int c = 0; c < 3; c++) s[c] += p[c] * k;
                wt += k;
            }
            for (int c = 0; c < 3; c++) o.at(x, (int)y)[c] = (u8)mclamp(s[c] / wt + 0.5f, 0.0f, 255.0f);
            if (!im.a.empty()) o.a[y * (size_t)w + (size_t)x] = (u8)im.alpha((int)((x + 0.5f) * sx), (int)((y + 0.5f) * sy));
        }
    }, 8);
    return o;
}
void blit(Image& d, const Image& s, int X, int Y) {
    for (int y = 0; y < s.h; y++) { if (y + Y < 0 || y + Y >= d.h) continue; for (int x = 0; x < s.w; x++) if (x + X >= 0 && x + X < d.w) memcpy(d.at(x + X, y + Y), s.at(x, y), 3); }
}
void fillRect(Image& im, int x0, int y0, int x1, int y1, Vec3 c, f32 a) {
    for (int y = mmax(0, y0); y < mmin(im.h, y1); y++) for (int x = mmax(0, x0); x < mmin(im.w, x1); x++) { u8* p = im.at(x, y); for (int k = 0; k < 3; k++) p[k] = (u8)mlerp((f32)p[k], c[k] * 255, a); }
}
void drawLine(Image& im, f32 x0, f32 y0, f32 x1, f32 y1, Vec3 c, f32 a) {
    int n = (int)mmax(fabsf(x1 - x0), fabsf(y1 - y0)) + 1;
    if (n > 20000) return;
    for (int i = 0; i <= n; i++) { int x = (int)lroundf(mlerp(x0, x1, (f32)i / n)), y = (int)lroundf(mlerp(y0, y1, (f32)i / n)); if (x >= 0 && y >= 0 && x < im.w && y < im.h) { u8* p = im.at(x, y); for (int k = 0; k < 3; k++) p[k] = (u8)mlerp((f32)p[k], c[k] * 255, a); } }
}
namespace {
// 5×7 點陣：空白到 '~'。每個字 5 欄，每欄低位在上
const u8 FONT[95][5] = {
    {0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},{36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,5,3,0,0},{0,28,34,65,0},{0,65,34,28,0},{8,42,28,42,8},{8,8,62,8,8},{0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
    {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},{0,8,20,34,65},{20,20,20,20,20},{65,34,20,8,0},{2,1,81,9,6},
    {50,73,121,65,62},{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,1,1},{62,65,65,81,50},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,4,2,127},{127,4,8,16,127},{62,65,65,65,62},
    {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},{3,4,120,4,3},{97,81,73,69,67},{0,0,127,65,65},{2,4,8,16,32},{65,65,127,0,0},{4,2,1,2,4},{64,64,64,64,64},
    {0,1,2,4,0},{32,84,84,84,120},{127,72,68,68,56},{56,68,68,68,32},{56,68,68,72,127},{56,84,84,84,24},{8,126,9,1,2},{8,20,84,84,60},{127,8,4,4,120},{0,68,125,64,0},{32,64,68,61,0},{0,127,16,40,68},{0,65,127,64,0},{124,4,24,4,120},{124,8,4,4,120},{56,68,68,68,56},
    {124,20,20,20,8},{8,20,20,24,124},{124,8,4,4,8},{72,84,84,84,32},{4,63,68,64,32},{60,64,64,32,124},{28,32,64,32,28},{60,64,48,64,60},{68,40,16,40,68},{12,80,80,80,60},{68,100,84,76,68},{0,8,54,65,0},{0,0,127,0,0},{0,65,54,8,0},{8,8,42,28,8}};
}
void drawText(Image& im, int x, int y, const std::string& s, Vec3 c, int sc) {
    fillRect(im, x - sc, y - sc, x + (int)s.size() * 6 * sc, y + 8 * sc, Vec3(0), 0.55f);
    for (char ch : s) {
        int k = ch - 32;
        if (k >= 0 && k < 95) for (int cx = 0; cx < 5; cx++) for (int cy = 0; cy < 7; cy++) if (FONT[k][cx] >> cy & 1) fillRect(im, x + cx * sc, y + cy * sc, x + (cx + 1) * sc, y + (cy + 1) * sc, c);
        x += 6 * sc;
    }
}

}  // namespace i2m
