#include "meshopt.h"

namespace i2m {
namespace {
// 頂點：一塊最多 256 個、每個位元組各自一條（差值），16 個一組，每組用 0、2、4、8 個位元
bool attributes(const u8* d, size_t n, size_t count, size_t stride, u8* out) {
    if (stride == 0 || stride > 256 || stride % 4 || n < 1 + mmax<size_t>(stride, 32) || d[0] != 0xa0) return false; const u8 *p = d + 1, *end = d + n - mmax<size_t>(stride, 32), *base = d + n - stride; std::vector<u8> last(base, base + stride); const size_t most = mmin<size_t>((8192 / stride) & ~(size_t)15, 256); if (!most) return false;
    for (size_t at = 0; at < count; at += most) {
        const size_t m = mmin(most, count - at), groups = (m + 15) / 16;
        for (size_t k = 0; k < stride; k++) {
            const u8* head = p; p += (groups + 3) / 4; if (p > end) return false; u8 prev = last[k];
            for (size_t g = 0; g < groups; g++) {
                u8 v[16] = {}; const int bits = head[g / 4] >> (g % 4 * 2) & 3; if (bits == 3) { if (p + 16 > end) return false; memcpy(v, p, 16); p += 16; }
                else if (bits) { const int b = bits * 2, full = (1 << b) - 1; const u8* q = p; p += 2 * b; if (p > end) return false; for (int i = 0; i < 16; i++) { const int x = q[i * b / 8] >> (8 - b - i * b % 8) & full; if (x == full) { if (p >= end) return false; v[i] = *p++; } else v[i] = (u8)x; } }
                for (size_t i = 0; i < 16 && g * 16 + i < m; i++) { prev = (u8)(prev + (u8)((v[i] >> 1) ^ -(v[i] & 1))); out[(at + g * 16 + i) * stride + k] = prev; }
            }
            last[k] = prev;
        }
    }
    return true;
}
struct Bytes { const u8 *p, *end; bool ok = true; u8 one() { if (p >= end) { ok = false; return 0; } return *p++; } u32 var() { u32 r = 0; for (int s = 0; s < 35; s += 7) { const u8 b = one(); r |= (u32)(b & 127) << s; if (b < 128) break; } return r; } u32 step(u32 last) { const u32 v = var(); return last + ((v >> 1) ^ (0u - (v & 1))); } };
// 三角形：每個一個位元組，多半是「接在最近用過的某條邊後面」
bool triangles(const u8* d, size_t n, size_t count, std::vector<u32>& out) {
    const size_t T = count / 3; if (count % 3 || n < 1 + T + 16 || (d[0] & 0xf0) != 0xe0 || (d[0] & 15) > 1) return false; const u32 fecMax = (d[0] & 15) >= 1 ? 13 : 15; const u8 *code = d + 1, *aux = d + n - 16; Bytes b{code + T, aux}; u32 E[16][2], V[16], next = 0, last = 0; memset(E, 255, sizeof E); memset(V, 255, sizeof V); u32 eo = 0, vo = 0;
    auto edge = [&](u32 x, u32 y) { E[eo][0] = x; E[eo][1] = y; eo = (eo + 1) & 15; }; auto vert = [&](u32 x) { V[vo] = x; vo = (vo + 1) & 15; }; out.resize(count);
    for (size_t t = 0; t < T; t++) {
        const u8 c = code[t]; u32 x, y, z;
        if (c < 0xf0) { const u32 e = (eo - 1 - (c >> 4)) & 15, f = c & 15; x = E[e][0]; y = E[e][1]; if (f == 0) vert(z = next++); else if (f < fecMax) z = V[(vo - 1 - f) & 15]; else { last = z = f != 15 ? last + (f - (f ^ 3)) : b.step(last); vert(z); } edge(z, y); edge(x, z); }
        else {
            const u8 q = c < 0xfe ? aux[c & 15] : b.one(); const u32 f = q >> 4, g = q & 15; if (c >= 0xfe && q == 0) next = 0; const bool far_ = c == 0xff; x = far_ ? 0 : next++; y = f == 0 ? next++ : V[(vo - f) & 15]; z = g == 0 ? next++ : V[(vo - g) & 15]; const bool lit = c >= 0xfe; if (far_) last = x = b.step(last); if (lit && f == 15) last = y = b.step(last); if (lit && g == 15) last = z = b.step(last);
            vert(x); if (f == 0 || (lit && f == 15)) vert(y); if (g == 0 || (lit && g == 15)) vert(z); edge(y, x); edge(z, y); edge(x, z);
        }
        out[t * 3] = x; out[t * 3 + 1] = y; out[t * 3 + 2] = z;
    }
    return b.ok;
}
bool indices(const u8* d, size_t n, size_t count, std::vector<u32>& out) { if (n < 1 + count + 4 || (d[0] & 0xf0) != 0xd0) return false; Bytes b{d + 1, d + n - 4}; u32 last[2] = {}; out.resize(count); for (auto& x : out) { const u32 v = b.var(), k = v & 1, w = v >> 1; x = last[k] += (w >> 1) ^ (0u - (w & 1)); } return b.ok; }
template <class T> void octa(u8* p, size_t count, f32 top) { for (size_t i = 0; i < count; i++) { T v[4]; memcpy(v, p + i * sizeof v, sizeof v); f32 x = v[0], y = v[1], z = (f32)v[2] - fabsf(x) - fabsf(y); const f32 t = mmin(z, 0.0f); x += x >= 0 ? t : -t; y += y >= 0 ? t : -t; const f32 s = top / sqrtf(x * x + y * y + z * z); auto r = [](f32 a) { return (T)(int)(a + (a >= 0 ? 0.5f : -0.5f)); }; v[0] = r(x * s); v[1] = r(y * s); v[2] = r(z * s); memcpy(p + i * sizeof v, v, sizeof v); } }
}  // namespace

bool meshoptDecode(const u8* d, size_t n, size_t count, size_t stride, const std::string& mode, const std::string& filter, std::string& out) {
    if (n == 0 || stride == 0 || stride > 256 || count > ((size_t)1 << 31) / stride) return false; out.assign(count * stride, 0); u8* o = (u8*)out.data();
    if (mode == "ATTRIBUTES") { if (!attributes(d, n, count, stride, o)) return false; }
    else { std::vector<u32> i; if ((stride != 2 && stride != 4) || !(mode == "TRIANGLES" ? triangles(d, n, count, i) : mode == "INDICES" && indices(d, n, count, i))) return false; for (size_t k = 0; k < count; k++) memcpy(o + k * stride, &i[k], stride); return true; }
    if (filter.empty() || filter == "NONE") return true;
    if (filter == "OCTAHEDRAL") { if (stride == 4) octa<i8>(o, count, 127); else if (stride == 8) octa<i16>(o, count, 32767); else return false; return true; }
    if (filter == "EXPONENTIAL") { for (size_t k = 0; k + 4 <= out.size(); k += 4) { u32 v; memcpy(&v, o + k, 4); const f32 f = ldexpf((f32)((i32)(v << 8) >> 8), (i32)v >> 24); memcpy(o + k, &f, 4); } return true; }
    if (filter == "QUATERNION" && stride == 8) { for (size_t k = 0; k < count; k++) { i16 v[4], r[4]; memcpy(v, o + k * 8, 8); const f32 s = 0.70710678f / (f32)(v[3] | 3), x = v[0] * s, y = v[1] * s, z = v[2] * s, w = sqrtf(mmax(0.0f, 1 - x * x - y * y - z * z)); const int q = v[3] & 3; auto R = [](f32 a) { return (i16)(int)(a * 32767 + (a >= 0 ? 0.5f : -0.5f)); }; r[(q + 1) & 3] = R(x); r[(q + 2) & 3] = R(y); r[(q + 3) & 3] = R(z); r[q] = R(w); memcpy(o + k * 8, r, 8); } return true; }
    return false;
}
}  // namespace i2m
