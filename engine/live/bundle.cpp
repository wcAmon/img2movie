#include "bundle.h"
#include "coder.h"
#include "pack.h"
#include "plantcodec.h"
#include <memory>

namespace i2m {
namespace {
// 一串位元組：每個數字的第幾個位元組、前一筆同一個位置是什麼，各自學
struct ByteModels { Sym<8> b[4][3]; };
struct Bytes {
    std::string s; size_t at = 0; bool ok = true; template <class T> void put(const T& v) { s.append((const char*)&v, sizeof(T)); }
    template <class T> void get(T& v) {                                       // 小數都要是像樣的數（燈亮到什麼時候沒有寫的，記的是十億）；是非題只有 0 和 1
        if (at + sizeof(T) > s.size()) { ok = false; return; } if constexpr (std::is_same_v<T, bool>) v = s[at] != 0; else memcpy(&v, &s[at], sizeof(T));
        if constexpr (std::is_same_v<T, f32> || std::is_same_v<T, Vec3> || std::is_same_v<T, Vec4> || std::is_same_v<T, Quat>) for (size_t k = 0; k < sizeof(T); k += 4) { f32 x; memcpy(&x, &s[at + k], 4); ok = ok && sane(x, 1e10f); } at += sizeof(T);
    }
    size_t left() const { return s.size() - at; }
};
template <class C> void bytesIO(C& c, std::string& s, u32 stride) { std::unique_ptr<ByteModels> M(new ByteModels); u32 n = raw32(c, (u32)s.size()); if (n > 1u << 22) n = 0; s.resize(n); for (size_t i = 0; i < n; i++) { if ((i & 4095) == 0 && c.dry()) { s.clear(); return; } const u8 p = i >= stride ? (u8)s[i - stride] : 0, q = i >= stride * 2 ? (u8)s[i - stride * 2] : 0; s[i] = (char)(u8)(M->b[i & 3][p == 0 ? 0 : p == q ? 1 : 2].io(c, (u8)((u8)s[i] - p)) + p); } }
template <class S, class F> void headIO(S& h, F io) {                         // 讀和寫走同一條路
    io(h.sky.azimuth); io(h.sky.elevation); io(h.sky.sunSize); io(h.sky.sunPower); io(h.sky.skyPower); io(h.sky.haze); io(h.sky.sunTint); io(h.sky.skyTint); io(h.sky.clouds); io(h.sky.cloudScale); io(h.sky.seed); io(h.sky.puffy); io(h.sky.paint); io(h.sky.zenith); io(h.sky.horizon); io(h.sky.ground); io(h.sky.glow); io(h.sky.glowSize); io(h.sky.stars); io(h.sky.disc);
    for (auto& x : h.fog) io(x); for (auto& x : h.grade) io(x); for (auto& x : h.wind) io(x); io(h.castMat); for (auto& x : h.sun) io(x); io(h.first.p); io(h.first.q); io(h.first.fov); io(h.first.lens); io(h.first.focus); io(h.first.exposure); io(h.start); io(h.yaw);
}
}  // namespace

std::string packHead(const LiveHead& H) {
    LiveHead h = H; Bytes a, m; headIO(h, [&](auto& x) { a.put(x); }); a.put((u32)h.models.size()); for (auto& q : h.models) { a.put((u8)q.kinds.size()); for (u8 k : q.kinds) a.put(k); a.put((u16)q.limbs.size()); for (auto& l : q.limbs) a.put(l); a.put(q.mat); a.put(q.back); a.put((u8)q.lit); }
    for (f32 x : h.mats) m.put(x); Enc c; bytesIO(c, a.s, 4); bytesIO(c, m.s, 96); return c.done();
}
bool unpackHead(const void* d, size_t n, LiveHead& h) {
    Dec c(d, n); Bytes a, m; bytesIO(c, a.s, 4); bytesIO(c, m.s, 96); h = LiveHead(); headIO(h, [&](auto& x) { a.get(x); }); u32 k = 0; a.get(k); const size_t N = m.s.size() / 96; if (!a.ok || k > 1 << 16 || N > MATS_MOST || h.castMat > N || !sane(h.sky.cloudScale, 1e3f)) return false; h.models.resize(k);
    for (auto& q : h.models) { u8 e = 0, lit = 0; u16 l = 0; a.get(e); q.kinds.resize(e); for (u8& x : q.kinds) { a.get(x); a.ok = a.ok && x < LIVE_KINDS; } a.get(l); if (!a.ok) return false; q.limbs.resize(l); for (auto& x : q.limbs) a.get(x); a.get(q.mat); a.get(q.back); a.get(lit); q.lit = lit; if (!a.ok || (u64)q.mat + q.kinds.size() > N) return false; }
    h.mats.resize(N * 24); for (f32& x : h.mats) m.get(x); for (size_t i = 0; i < N; i++) { const f32* x = &h.mats[i * 24]; if (!(x[20] >= 0 && x[20] < (f32)LIVE_KINDS) || !sane(x[21])) return false; } return a.ok && m.ok;      // 第 20、21 個數是種類和旗標，之後會當整數用。只有天空的場景，一種材質也沒有
}

std::string packExtra(const LiveExtra& e) {
    Bytes a; a.put((u8)e.env.size()); for (Vec3 p : e.env) a.put(p); a.put((u8)e.lamps.size()); auto s16 = [](f32 x) { return (i16)mclamp(floorf(x + 0.5f), -32767.0f, 32767.0f); };
    for (auto& l : e.lamps) { a.put(l.at); a.put(l.dir); a.put(l.power); for (f32 x : {l.radius, l.cosIn, l.cosOut, l.from, l.to, l.fps}) a.put(x); a.put((u32)l.k.size()); for (f32 x : l.k) a.put(s16(x * 1024)); a.put((u32)l.move.size() / 6); for (size_t i = 0; i < l.move.size(); i++) a.put(s16(i % 6 < 3 ? (l.move[i] - l.at[(int)(i % 6)]) * 500 : l.move[i] * 32767)); a.put((u8)(l.open.size() == 256)); if (l.open.size() == 256) for (u8 x : l.open) a.put(x); }
    Enc c; bytesIO(c, a.s, 2); return c.done();
}
bool unpackExtra(const void* d, size_t n, LiveExtra& e) {
    Dec c(d, n); Bytes a; bytesIO(c, a.s, 2); e = LiveExtra(); u8 k = 0; a.get(k); e.env.resize(k); for (Vec3& p : e.env) a.get(p); k = 0; a.get(k); if (!a.ok) return false; e.lamps.resize(k);
    for (auto& l : e.lamps) { a.get(l.at); a.get(l.dir); a.get(l.power); for (f32* x : {&l.radius, &l.cosIn, &l.cosOut, &l.from, &l.to, &l.fps}) a.get(*x); u32 m = 0; i16 v = 0; a.get(m); if (!a.ok || m > a.left() / 2) return false; for (u32 i = 0; i < m; i++) { a.get(v); l.k.push_back((f32)v / 1024); } m = 0; a.get(m); if (!a.ok || m > a.left() / 12) return false; for (u32 i = 0; i < m * 6; i++) { a.get(v); l.move.push_back(i % 6 < 3 ? l.at[(int)(i % 6)] + (f32)v / 500 : (f32)v / 32767); } u8 has = 0, o = 0; a.get(has); if (has) for (int i = 0; i < 256; i++) { a.get(o); l.open.push_back(o); } }
    return a.ok;
}

bool LiveLoad::take(u32 kind, u32 i, const void* d, size_t n) {
    switch (kind) {
        case PK_HEAD: { if (!unpackHead(d, n, head)) return false; src = LiveSrc(); src.mats = head.mats; src.models.resize(head.models.size()); lit.assign(head.models.size(), {}); for (size_t k = 0; k < head.models.size(); k++) { auto& a = head.models[k]; auto& m = src.models[k]; m.kinds.assign(a.kinds.begin(), a.kinds.end()); m.limbs = a.limbs; m.mat = a.mat; m.back = a.back; m.lit = a.lit; } return true; }
        case PK_GRID: return i < 2 && unpackGrid(d, n, src.grid[i]);
        case PK_ITEMS: return unpackItems(d, n, src);
        case PK_PLANT: { if (i >= src.models.size()) return false; Foliage f; if (!decodePlant(d, n, src.models[i].limbs, f)) return false; const size_t K = src.models[i].kinds.size(); bool ok = true; for (auto& l : f.leaf) ok &= l.mat < K; for (auto& b : f.blade) ok &= b.mat < K; for (auto& z : f.fuzz) ok &= z.mat < K; for (auto& s : f.stem) ok &= (s.aux & 255) < K; if (!ok) return false; f.rest = std::move(src.models[i].f.rest); src.models[i].f = std::move(f); return true; }
        case PK_LEAFLIGHT: return i < src.models.size() && unpackLit(d, n, src.models[i].f, src.models[i].back);
        case PK_SOLID: { if (i >= src.models.size()) return false; Mesh m; std::vector<std::vector<Vec3>> l; if (!unpackSolid(d, n, src.models[i].kinds, m, src.models[i].limb, src.models[i].flat, l)) return false; src.models[i].solid = std::move(m); lit[i] = std::move(l); return true; }
        case PK_TIME: return cast.takeTime(d, n);
        case PK_PART: { CastPart p; if (!unpackCastPart(d, n, p)) return false; cast.parts.push_back(std::move(p)); return true; }
        case PK_HAIR: { CastHair h; if (!unpackCastHair(d, n, h)) return false; cast.hairs.push_back(std::move(h)); return true; }
        case PK_WALK: return unpackWalk(d, n, walk);
        case PK_EXTRA: return unpackExtra(d, n, src.more);
    }
    return false;
}
void LiveLoad::build(LiveScene& out, bool all) {
    std::vector<u32> nth(src.models.size(), 0); src.vert.clear(); for (auto& t : src.items) { t.light = LIVE_DARK; auto& l = lit[t.model]; const u32 k = nth[t.model]++; if (k < l.size() && l[k].size() == src.models[t.model].solid.verts()) { t.light = (u32)src.vert.size(); src.vert.insert(src.vert.end(), l[k].begin(), l[k].end()); } } out = LiveScene(); liveBuild(src, out, all);
}
u32 rgb9e5(Vec3 c) {
    const f32 m = mmin(65408.0f, mmax(mmax(c.x, c.y), mmax(c.z, 0.0f))); if (!(m >= 1e-7f)) return 0; u32 w; memcpy(&w, &m, 4); int e = mmax(0, (int)(w >> 23) - 111); w = (u32)(151 - e) << 23; f32 k; memcpy(&k, &w, 4); if (m * k + 0.5f >= 512) { k *= 0.5f; e++; }      // 二的幾次方直接從浮點數的位元拿：天空一張圖有兩百萬點
    auto q = [&](f32 x) { return mmin(511u, (u32)(mmax(0.0f, mmin(x, 65408.0f)) * k + 0.5f)); }; return q(c.x) | q(c.y) << 9 | q(c.z) << 18 | (u32)e << 27;
}
std::string LiveLoad::json(const SkyMap& M) const {
    auto v3 = [](Vec3 v) { return strf("[%g,%g,%g]", v.x, v.y, v.z); }; auto arr = [](const f32* v, int n) { std::string s = "["; for (int i = 0; i < n; i++) s += strf("%s%g", i ? "," : "", v[i]); return s + "]"; };
    std::string s = strf("{\"nMat\":%zu,\"castMat\":%u,\"sky\":{\"w\":%d,\"h\":%d,\"sunDir\":%s,\"sunE\":%s,\"avg\":%s,\"sunSize\":%g}", head.mats.size() / 24, head.castMat, M.w, M.h, v3(M.sunDir).c_str(), v3(M.sunE).c_str(), v3(M.avg).c_str(), head.sky.sunSize); const f32* g = head.grade;
    s += ",\"fog\":" + arr(head.fog, 11) + strf(",\"grade\":{\"exposure\":%g,\"bloom\":%g,\"vignette\":%g,\"grain\":%g,\"contrast\":%g,\"saturation\":%g,\"warmth\":%g,\"tint\":%g}", g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7]) + ",\"wind\":" + arr(head.wind, 6) + ",\"vol\":[";
    for (int k = 0; k < 2; k++) { const LiveGrid& G = src.grid[k]; s += strf("%s{\"lo\":[%g,%g],\"step\":%g,\"n\":[%d,%d,%d],\"up\":[%g,%g,%g]}", k ? "," : "", G.x, G.z, G.step, G.nx, G.ny, G.nz, G.a, G.b, G.c); }
    const CastCam& c = head.first; const f32 q[12] = {c.p.x, c.p.y, c.p.z, c.q.x, c.q.y, c.q.z, c.q.w, c.fov, c.lens, c.focus, c.exposure, 0}; s += strf("],\"stars\":%g,\"disc\":%d", M.stars, M.disc ? 1 : 0);
    if (head.sun[2] > 0) s += ",\"sunBox\":" + arr(head.sun, 3);
    if (!src.more.env.empty()) { s += ",\"env\":["; for (size_t i = 0; i < src.more.env.size(); i++) s += (i ? "," : "") + v3(src.more.env[i]); s += "]"; }
    if (!src.more.lamps.empty()) { s += ",\"lamps\":["; for (size_t i = 0; i < src.more.lamps.size(); i++) { const LiveLamp& l = src.more.lamps[i]; s += strf("%s{\"at\":%s,\"dir\":%s,\"p\":%s,\"r\":%g,\"ci\":%g,\"co\":%g,\"from\":%g,\"to\":%g,\"fps\":%g", i ? "," : "", v3(l.at).c_str(), v3(l.dir).c_str(), v3(l.power).c_str(), l.radius, l.cosIn, l.cosOut, l.from, l.to, l.fps); if (!l.k.empty()) s += ",\"k\":" + arr(l.k.data(), (int)l.k.size()); if (!l.move.empty()) s += ",\"m\":" + arr(l.move.data(), (int)l.move.size()); if (!l.open.empty()) { s += ",\"o\":\""; for (u8 x : l.open) s += strf("%02x", x); s += "\""; } s += "}"; } s += "]"; }
    return s + ",\"first\":" + arr(q, 11) + ",\"start\":" + v3(head.start) + strf(",\"yaw\":%g}", head.yaw);
}

}  // namespace i2m
