// 一般的衣著：上衣、外套、長褲、裙、鞋、帽。每一件都是「離身體多遠」的殼，依序一層一層穿，外面的自動加上裡面的厚度。
// 蓋住的皮膚不做（免得從衣服裡冒出來）；沒寫 wear 也沒寫 dress 的人會自動穿上素色衣褲。
// 這裡的長度、位置都是標準身體（T 字）的公尺數；裁好以後由 HumanShape::wear 搬到這個人身上，離皮膚多遠會維持住。帽子例外：直接照這個人的頭做。
#include "human.h"

#include <array>
#include <atomic>
#include <memory>

namespace i2m {
namespace {
std::string outside(f32 v, f32 lo, f32 hi, const char* unit) { return strf("%g 超出範圍；%s，%g–%g 之間", v, unit, lo, hi); }
f32 pick(const Json& j, const char* key, const std::map<std::string, f32>& names, f32 d, f32 lo, f32 hi, const char* unit, GenCtx& c, const std::string& where) {
    const Json& v = j[key]; if (v.isNum()) { if (v.f() >= lo && v.f() <= hi) return v.f(); c.error(where + "." + key, outside(v.f(), lo, hi, unit)); return d; } if (!v.isStr()) return d; auto it = names.find(v.str()); if (it != names.end()) return it->second;
    std::string all; for (auto& n : names) all += (all.empty() ? "" : "、") + n.first; c.error(where + "." + key, "不認得「" + v.str() + "」；可以用數字或：" + all); return d;
}
// 條紋、格子多寬（公尺）：stripe 是條紋；check 寫寬度就是格子，寫 true 是把條紋變成格子（沒寫寬度就 5 公分）
f32 stripeOf(const Json& g) { const f32 s = g.f("stripe", 0); if (s > 0) return s; const Json& k = g["check"]; return k.isNum() ? k.f() : k.boolean(false) ? 0.05f : 0; }
// 顏色由 color 決定的材質：把底色換成白的，只留下深淺變化（皮革本來是深咖啡，不換的話什麼顏色乘上去都是黑的）；條紋、格紋也畫在這裡
u32 tinted(GenCtx& c, Model& M, const Json& g, const char* key, const char* def, const std::string& at) {
    std::string n = g.str(key, def); auto it = c.materials.find(n); if (it == c.materials.end()) return c.slot(M, n, at); const bool main = !strcmp(key, "material"); if (!g.has("color") && main && stripeOf(g) <= 0) return c.slot(M, n, at);
    Material m = it->second; auto lum = [](Vec3 v) { return mmax(1e-3f, dot(v, Vec3(0.3f, 0.59f, 0.11f))); }; f32 k = mclamp(lum(m.base2) / lum(m.base), 0.45f, 1.5f); m.base = Vec3(1); m.base2 = Vec3(k);
    if (main && stripeOf(g) > 0) { Vec3 a = g.color("color", Vec3(0.5f)), b = g.color("color2", a * 0.5f); m.x2 = stripeOf(g) * 2; m.x1 = g.boolean("check", false) ? 1.0f : 0.0f; m.c3 = Vec3(b.x / mmax(0.01f, a.x), b.y / mmax(0.01f, a.y), b.z / mmax(0.01f, a.z)); }
    std::string q = n + "~" + strf("%08x", hashStr(at + key)); c.materials[q] = m; return c.slot(M, q, at);
}
// 常見衣物的簡寫 → 基本款＋預設值（自己寫的欄位優先）
Json expand(const Json& g) {
    static const std::map<std::string, const char*> K = {
        {"tshirt", R"({"kind":"top","sleeve":"short","neck":"crew","material":"cotton"})"}, {"shirt", R"({"kind":"top","neck":"collar","buttons":7,"material":"cotton"})"}, {"sweater", R"({"kind":"top","material":"knit","fit":"loose","neck":"crew","thick":0.007})"}, {"vest", R"({"kind":"top","sleeve":"none","neck":"v","open":true,"thick":0.007})"},
        {"jacket", R"({"kind":"top","open":true,"collar":true,"thick":0.008,"fit":0.011,"neck":"v","length":0.84})"}, {"coat", R"({"kind":"robe","open":true,"collar":true,"thick":0.009,"fit":0.014,"length":"knee","neck":"v","flare":0.12,"material":"knit"})"}, {"dress", R"({"kind":"robe","sleeve":"short","fit":"slim","length":"knee","flare":0.24,"neck":"round"})"}, {"shorts", R"({"kind":"pants","length":0.56,"leg":"wide"})"}, {"trousers", R"({"kind":"pants","material":"cotton"})"}, {"jeans", R"({"kind":"pants","material":"denim","color":"#2f4468"})"}, {"sneakers", R"({"kind":"shoes","material":"cotton","color":"#e8e6e0","sole":"#f4f4f0"})"}, {"cap", R"({"kind":"hat","brim":0.075,"frontOnly":1,"crown":0.092,"dome":2.8,"curl":0,"y":0.040,"material":"cotton"})"}, {"beanie", R"({"kind":"hat","brim":0,"crown":0.108,"dome":2.4,"roll":0.034,"y":0.030,"lift":0.012,"material":"knit"})"}};
    auto it = K.find(g.str("kind", "")); if (it == K.end()) return g; std::string err; Json o = Json::parse(it->second, &err); for (size_t i = 0; i < g.k.size(); i++) if (g.k[i] != "kind") o.set(g.k[i], g.a[i]); return o;
}
// 領口長什麼樣：線的高度只看左右位置 x：前中 yF、脖子側邊 yS（這裡離中線 a）、後中 yB。前面的形狀由它決定；真正剪在哪裡，沒有領子的衣服用下面的 Seam
struct Neckline {
    f32 yF = 1.45f, yS = 1.52f, yB = 1.52f, a = 0.08f, z0 = 0.005f, w0 = 0; bool vee = false, high = false, round = false;                // round：圓領，前面是半個橢圓（底平、兩側直）。high：高領，前低後高的一個斜面。w0：敞開的外套，V 字最下面已經有這麼寬（接著前襟，不會有台階）
    f32 cut(f32 x, bool front, f32* slope = nullptr) const {
        const f32 b = front ? w0 : 0; x = mmax(0.0f, fabsf(x) - b) / (a - b); const f32 H = yS - (front ? yF : yB);
        if (round && front && x < 0.995f) { const f32 q = sqrtf(1 - x * x); if (slope) *slope = H * x / (q * a); return yF + H * (1 - q); }
        const f32 k = front ? (vee ? 1.08f : 2.3f) : 2.0f, f = x < 1 ? powf(mmax(x, 1e-4f), k) : 1 + (x - 1) * k; if (slope) *slope = k * powf(mclamp(x, 1e-4f, 1.0f), k - 1) * H / (a - b); return (front ? yF : yB) + H * f + mmax(0.0f, x - 1) * 0.04f; }
    f32 hole(Vec3 p) const { if (high) { const f32 k = (yB - yF) / 0.11f; return (p.y - yF - k * mclamp(p.z + 0.055f, -0.02f, 0.13f)) / sqrtf(1 + k * k); } f32 s, y = cut(p.x, p.z < z0, &s); return (p.y - y) / sqrtf(1 + s * s); }                // 正的＝在洞裡
};
f32 march(const SdfFn& f, Vec3 a, Vec3 b) { f32 lo = 0, hi = 1; for (int i = 0; i < 40; i++) { f32 t = i / 39.0f; if (f(lerp(a, b, t)) < 0) { hi = t; break; } lo = t; } for (int i = 0; i < 16; i++) { f32 m = (lo + hi) * 0.5f; (f(lerp(a, b, m)) < 0 ? hi : lo) = m; } return lo; }      // 從 a 往 b 走，碰到表面的比例
// 領口在布面上真正的位置：從左前中繞過後面到右前中，n 個點，間距相等
std::vector<Vec3> neckCurve(const Neckline& nl, const SdfFn& cloth, int n, f32 skip) {
    std::vector<Vec3> r(241); parallelFor(r.size(), [&](size_t i) { f32 ph = (f32)i / 240 * TAU; Vec3 d(-sinf(ph), 0, -cosf(ph)); f32 lo = nl.yF - 0.004f, hi = 1.62f; Vec3 q; for (int k = 0; k < 22; k++) { f32 y = (lo + hi) * 0.5f; Vec3 o(0, y, nl.z0); f32 t = 0.17f * (1 - march(cloth, o + d * 0.17f, o)); q = o + d * t; (y < nl.cut(q.x, q.z < nl.z0) ? lo : hi) = y; } r[i] = q; }, 4);
    std::vector<f32> L(r.size(), 0); for (size_t i = 1; i < r.size(); i++) L[i] = L[i - 1] + dist(r[i], r[i - 1]); std::vector<Vec3> o; f32 T = L.back(); size_t k = 1; for (int i = 0; i < n; i++) { f32 w = skip + (T - 2 * skip) * i / (n - 1); while (k + 1 < r.size() && L[k] < w) k++; o.push_back(lerp(r[k - 1], r[k], msat((w - L[k - 1]) / mmax(1e-6f, L[k] - L[k - 1])))); } return o;
}
// 布面上一條封閉的剪裁線。剪口垂直於布面，量的是「沿著布面離這條線多遠」，所以在哪裡都切得乾淨。
// 照高度切的話，肩膀上的布幾乎是平的，和切面差不多平行：前後兩段的高度差四公釐，剪口就跳出去一公分多，變成一個鋸齒狀的缺口
struct Seam {
    std::vector<Vec3> p, out, up; std::vector<f32> wide; Box3 box;            // 線上的點；在布面裡離開洞的方向；布面朝外的方向。wide：尖角上放寬幾倍，兩邊包的邊才一樣寬
    bool near(Vec3 q) const { return q.x > box.lo.x && q.y > box.lo.y && q.z > box.lo.z && q.x < box.hi.x && q.y < box.hi.y && q.z < box.hi.z; }
    f32 hole(Vec3 q) const {                                                  // 正的＝在洞裡
        f32 best = 1e9f, bt = 0; size_t bi = 0; const size_t n = p.size(); for (size_t i = 0; i < n; i++) { const Vec3 e = p[i + 1 < n ? i + 1 : 0] - p[i], o = q - p[i]; const f32 t = msat(dot(o, e) / len2(e)), d = len2(o - e * t); if (d < best) { best = d; bt = t; bi = i; } }
        const size_t k = bi + 1 < n ? bi + 1 : 0; return -dot(q - lerp(p[bi], p[k], bt), norm(lerp(out[bi], out[k], bt)));
    }
};
// 封閉的一圈點，從第 0 點開始照等距重新取 n 點
std::vector<Vec3> evenly(const std::vector<Vec3>& r, size_t n) {
    const size_t m = r.size(); std::vector<f32> L(m + 1, 0); for (size_t i = 0; i < m; i++) L[i + 1] = L[i] + dist(r[i], r[(i + 1) % m]); std::vector<Vec3> o(n); size_t k = 0; for (size_t i = 0; i < n; i++) { const f32 w = L[m] * (f32)i / (f32)n; while (k + 1 < m && L[k + 1] < w) k++; o[i] = lerp(r[k], r[(k + 1) % m], msat((w - L[k]) / mmax(1e-6f, L[k + 1] - L[k]))); } return o;
}
std::shared_ptr<const Seam> neckSeam(const Neckline& nl, const SdfFn& cloth) {
    // 前半圈照領口的形狀；後半圈從兩邊肩膀繞過後頸，先放在橢圓上再貼到布面。接起來以後沿著布面抹平，V 領的尖端不動
    const f32 zb = 0.30f * (1 - march(cloth, Vec3(0, nl.yB, 0.30f), Vec3(0, nl.yB, 0))); std::vector<Vec3> r(240);
    parallelFor(r.size(), [&](size_t i) {
        const f32 ph = (f32)i / 240 * TAU, c = cosf(ph), s = sinf(ph); if (c < 0) { r[i] = toSurface(cloth, Vec3(-nl.a * s, mlerp(nl.yS, nl.yB, -c), nl.z0 - (zb - nl.z0) * c), 0, 12); return; }
        const Vec3 d(-s, 0, -c); f32 lo = nl.yF - 0.004f, hi = 1.62f; Vec3 q; for (int k = 0; k < 22; k++) { const f32 y = (lo + hi) * 0.5f; const Vec3 o(0, y, nl.z0); q = o + d * (0.17f * (1 - march(cloth, o + d * 0.17f, o))); (y < nl.cut(q.x, true) ? lo : hi) = y; } r[i] = q; }, 4);
    r = evenly(r, 240); const size_t n = 192; std::vector<Vec3> q; for (int it = 0; it < 90; it++) { q = r; for (size_t i = nl.vee ? 1 : 0; i < r.size(); i++) r[i] = q[i] * 0.5f + (q[i ? i - 1 : r.size() - 1] + q[i + 1 < r.size() ? i + 1 : 0]) * 0.25f; if (it % 15 == 14) parallelFor(r.size(), [&](size_t i) { r[i] = toSurface(cloth, r[i]); }, 8); }
    auto sm = std::make_shared<Seam>(); Seam& S = *sm; S.p = evenly(r, n); parallelFor(n, [&](size_t i) { S.p[i] = toSurface(cloth, S.p[i]); }, 8); S.out.resize(n); S.up.resize(n); S.wide.resize(n);
    std::vector<Vec3> g(n); parallelFor(n, [&](size_t i) { g[i] = norm(sdfGrad(cloth, S.p[i], 0.008f)); }, 8); f32 turn = 0;
    for (size_t i = 0; i < n; i++) { Vec3 u; for (size_t e = 0; e < 7; e++) u += g[(i + n + e - 3) % n]; S.up[i] = u = norm(u); auto dir = [&](size_t a) { return norm(cross(u, S.p[(a + 1) % n] - S.p[a])); }; const Vec3 a = dir((i + n - 1) % n), b = dir(i); S.out[i] = norm(a + b); S.wide[i] = mmin(2.2f, 1 / sqrtf(mmax(0.05f, (1 + dot(a, b)) * 0.5f))); turn += dot(S.out[i], Vec3(S.p[i].x, 0, S.p[i].z - nl.z0)); }
    if (turn < 0) for (auto& v : S.out) v = -v;
    for (auto& v : S.p) S.box.add(v); S.box.lo -= Vec3(0.03f); S.box.hi += Vec3(0.03f); return sm;
}
// 沿著剪裁線包一圈邊：截面是圓角的扁條（w 寬、h 厚），壓在布邊上，比布面高一公釐
Mesh binding(const Seam& S, f32 w, f32 h) {
    Mesh m; const u32 n = (u32)S.p.size(), K = 10; f32 L = 0; for (u32 i = 0; i < n; i++) { if (i) L += dist(S.p[i], S.p[i - 1]); for (u32 k = 0; k < K; k++) { const f32 t = TAU * (f32)k / K, c = cosf(t), s = sinf(t), x = msign(c) * powf(fabsf(c), 0.75f), y = msign(s) * powf(fabsf(s), 0.75f); m.vert(S.p[i] + S.out[i] * ((0.21f * w + x * w * 0.5f) * S.wide[i]) + S.up[i] * (y * h * 0.5f - 0.13f * h), norm(S.out[i] * (c / w) + S.up[i] * (s / h)), Vec2(L, 0)); } }
    const bool flip = dot(cross(S.p[1] - S.p[0], S.out[0]), S.up[0]) < 0; for (u32 i = 0; i < n; i++) for (u32 k = 0; k < K; k++) { const u32 a = i * K + k, b = i * K + (k + 1) % K, c = ((i + 1) % n) * K + k, d = ((i + 1) % n) * K + (k + 1) % K; if (flip) { m.tri(a, c, b); m.tri(b, c, d); } else { m.tri(a, b, c); m.tri(b, d, c); } } return m;
}
// 一條有厚度的布帶：nu×nv 個點（u 方向的兩端也封起來）
Mesh ribbon(const std::vector<Vec3>& P, int nu, int nv, f32 th) {
    Mesh m; int W = nu + 1, H = nv + 1; std::vector<Vec3> N((size_t)(W * H)); auto at = [&](int i, int j) { return P[(size_t)(mclamp(j, 0, nv) * W + mclamp(i, 0, nu))]; };
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) N[(size_t)(j * W + i)] = norm(cross(at(i + 1, j) - at(i - 1, j), at(i, j + 1) - at(i, j - 1)));
    for (int s = 0; s < 2; s++) { u32 b = (u32)m.p.size(); for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { Vec3 n = N[(size_t)(j * W + i)] * (s ? -1.0f : 1.0f); m.vert(P[(size_t)(j * W + i)] + n * (th * 0.5f), n, Vec2((f32)i / nu * 0.4f, (f32)j / nv * 0.09f)); } for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { u32 a = b + (u32)(j * W + i), c = a + 1, d = a + (u32)W, e = d + 1; if (s) { m.tri(a, d, c); m.tri(c, d, e); } else { m.tri(a, c, d); m.tri(c, e, d); } } }
    auto rim = [&](int i0, int j0, int di, int dj, int n) { for (int k = 0; k < n; k++) { size_t p = (size_t)((j0 + dj * k) * W + i0 + di * k), q = (size_t)((j0 + dj * (k + 1)) * W + i0 + di * (k + 1)); Vec3 a = P[p] + N[p] * (th * 0.5f), b = P[q] + N[q] * (th * 0.5f), c = P[p] - N[p] * (th * 0.5f), d = P[q] - N[q] * (th * 0.5f), n = norm(cross(b - a, c - a)); u32 v = m.vert(a, n, Vec2(0, 0)); m.vert(b, n, Vec2(0.01f, 0)); m.vert(c, n, Vec2(0, 0.002f)); m.vert(d, n, Vec2(0.01f, 0.002f)); m.tri(v, v + 1, v + 2); m.tri(v + 1, v + 3, v + 2); } };
    rim(0, 0, 1, 0, nu); rim(0, nv, 1, 0, nu); rim(0, 0, 0, 1, nv); rim(nu, 0, 0, 1, nv); return m;
}
// 每一層布都要問裡面每一層離身體多遠，裡面那層又去問更裡面的。同一點問過就記著，不然每多一件就慢一倍
SdfFn once(SdfFn f) {
    static std::atomic<u32> made{0}; const u32 id = ++made;
    return [f = std::move(f), id](Vec3 p) { struct Known { u32 id = 0; Vec3 p; f32 v = 0; }; thread_local std::array<Known, 256> T; u32 b[3]; memcpy(b, &p, 12); Known& k = T[hash32(b[0] * 31u + b[1] * 17u + b[2] + id * 0x9E3779B9u) & 255]; if (k.id != id || memcmp(&k.p, &p, 12)) { const f32 v = f(p); k.id = id; k.p = p; k.v = v; } return k.v; };
}
f32 fold(Vec3 p, u32 s) { f32 a = gnoise(p, s), b = gnoise(p * 2.13f + Vec3(7.7f), s + 1); a = 1 - fabsf(a) * 2; return 0.72f * (a * fabsf(a)) + 0.35f * b; }                     // 有尖有圓的皺褶，大約 -0.4–1
// 一群一群的皺褶：across 每加 1 是一條、along 順著褶子慢慢變；有的地方平、有的地方皺，不會整件都是一樣的波浪
f32 folds(f32 across, f32 along, f32 z, Vec3 p, u32 s) { return fold(Vec3(across, along, z), s) * msmooth(-0.38f, 0.16f, gnoise(p * 5.0f, s + 7)); }
// 從一點往外放射的皺褶（腋下、褲襠）：那裡被扯住，褶子就朝那裡去。u、v 是離那一點多遠
f32 rays(f32 u, f32 v, f32 n, f32 z, Vec3 p, u32 s) { const f32 r = sqrtf(u * u + v * v); return folds(atan2f(v, u) * n + 0.6f * gnoise(p * 7.0f, s + 3), r * 5, z, p, s) * gaussf(r - 0.095f, 0.055f) * msmooth(0.020f, 0.075f, r); }      // 正中心不要：不然會收成一顆星星
}  // namespace

void planWear(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    const HumanShape* S = &B.shape; const f32 G = HUMAN_SOLE; Model& M = B.m; const Vec3* Dj = Dummy::get().b.jt; Json list = Json::arr(); const Json& own = j["wear"]; if (own.isArr()) { list = own; own.markAll(); } for (size_t i = 0; i < list.size(); i++) { Json& g = list.a[i]; if (g.type == Json::Str) { Json o = Json::obj(); o.set("kind", g); g = o; } g = expand(g); g.set("//i", Json((int)i)); }      // 只寫名字（"jeans"）也可以；//i：原本是第幾件，報錯用
    if (list.size() > 12) { c.error(where + ".wear", strf("%zu 件太多了；最多 12 件", list.size())); return; }
    auto has = [&](std::initializer_list<const char*> ks) { for (auto& g : list.a) for (auto k : ks) if (g.str("kind", "") == k) return true; return false; };
    auto closed = [&](std::initializer_list<const char*> ks) { for (auto& g : list.a) for (auto k : ks) if (g.str("kind", "") == k && !g.boolean("open", false)) return true; return false; };      // 敞開的外套不算
    if (!closed({"top", "robe"})) { Json g = Json::obj(); g.set("kind", "top"); g.set("color", "#d8d2c4"); list.a.insert(list.a.begin(), g); }                          // 至少有上衣和褲子
    if (!closed({"pants", "skirt", "robe"})) { Json g = Json::obj(); g.set("kind", "pants"); g.set("color", "#3c4350"); list.a.insert(list.a.begin(), g); }
    // 穿的順序：褲子先，上衣後（蓋在外面）；上衣寫 "tuck": true 就紮進去。配裙子的上衣預設紮進去
    if (has({"skirt"})) { bool first = true; for (auto& g : list.a) if (g.str("kind", "") == "top" && !g.has("tuck") && !g.boolean("open", false) && first) { g.set("tuck", Json(true)); first = false; } }
    std::stable_sort(list.a.begin(), list.a.end(), [](const Json& a, const Json& b) { auto o = [](const Json& g) { std::string k = g.str("kind", ""); return k == "pants" || k == "skirt" ? 1 : (k == "top" || k == "robe") && g.boolean("tuck", false) ? 0 : 2; }; return o(a) < o(b); });
    f32 band = 0; for (auto& g : list.a) { const std::string k = g.str("kind", ""); if (k == "pants" || k == "skirt") band = mmax(band, mclamp(g.f("rise", k == "pants" ? 1.055f : 1.07f), 0.85f, 1.30f) + G); }      // 褲腰、裙腰多高
    for (size_t i = 0; i < list.size(); i++) {
        const Json& g = list[i]; const int from = g.i("//i", -1); std::string at = where + (from < 0 ? ".wear（自動加的）" : strf(".wear[%d]", from)), kind = g.str("kind", ""); Garment w; auto num = [&](const char* key, f32 d, f32 lo, f32 hi) { const f32 v = g.f(key, d); if (v >= lo && v <= hi) return v; c.error(at + "." + key, outside(v, lo, hi, "單位是公尺")); return d; }; w.kind = kind; w.col = g.color("color", Vec3(0.5f)); w.col2 = g.color("color2", w.col * 0.55f); w.stripe = mmax(num("stripe", 0, 0, 0.5f), g["check"].isNum() ? num("check", 0, 0, 0.5f) : 0.0f); const u32 sd = (u32)g.i("seed", (int)i * 17 + 5); g.str("note", "");
        const std::map<std::string, f32> HEM = {{"waist", 1.06f}, {"hip", 0.90f}, {"thigh", 0.72f}, {"knee", 0.50f}, {"calf", 0.30f}, {"ankle", 0.085f}, {"floor", 0.02f}}, FIT = {{"tight", 0.004f}, {"slim", 0.007f}, {"regular", 0.012f}, {"loose", 0.022f}, {"baggy", 0.034f}};
        const auto worn = std::make_shared<const std::vector<Garment>>(B.wear); const std::vector<Garment>& under = *worn;      // 裡面已經穿了什麼（共用同一份；每一層各抄一份的話，件數一多記憶體就爆了）
        auto below = [worn](Vec3 p) { f32 o = 0; for (auto& u : *worn) { f32 r = u.region(p); if (r < 0.055f) o = mmax(o, (u.off(p) + u.th * 0.5f) * msmooth(0.055f, 0.0f, r)); } return o; };
        if (kind == "top" || kind == "robe") {
            const bool robe = kind == "robe"; w.mat = tinted(c, M, g, "material", "cotton", at); w.tuck = g.boolean("tuck", false); const f32 hem = pick(g, "length", HEM, robe ? 0.12f : 0.90f, 0, 1.6f, "單位是公尺：下襬離地多高", c, at) + G, fit = pick(g, "fit", FIT, robe ? 0.022f : 0.012f, 0, 0.08f, "單位是公尺：離身體多遠", c, at), sl = pick(g, "sleeve", {{"none", 0.0f}, {"short", 0.32f}, {"elbow", 0.52f}, {"long", 1.0f}}, 1.0f, 0, 1, "0 是沒有袖子、1 到手腕", c, at), sx = mlerp(0.186f, 0.712f, msat(sl)), th = mmax(0.0055f, num("thick", 0.0055f, 0, 0.03f)), flare0 = num("flare", robe ? 0.16f : 0.06f, 0, 1.2f), cuff = num("cuff", 0, 0, 0.10f);
            const std::string nk = g.str("neck", "crew"); const bool col = nk == "collar" || g.boolean("collar", false), open = g.boolean("open", false), vee = nk == "v" || nk == "deep" || open; w.th = th; w.hem = hem; const f32 wr = num("wrinkle", 1, 0, 4), gap = num("gap", 0.045f, 0, 0.20f); f32 hung = 0; for (auto& u : under) if (!u.tuck) hung = mmax(hung, u.hang); const f32 hang = (w.tuck ? 0.3f : 1.0f) * mmin(0.028f, 3.4f * mmax(0.0f, fit - 0.007f)), more = mmax(0.0f, hang - hung); w.hang = mmax(hang, hung);      // 從胸口直直垂下來的衣服，腰那裡離身體多遠。裡面那件已經撐開的不再加一次
            const f32 yF = pick(g, "neck", {{"crew", 1.448f}, {"round", 1.425f}, {"v", 1.350f}, {"deep", 1.30f}, {"boat", 1.462f}, {"high", 1.532f}, {"collar", 1.452f}}, 1.448f, 1.15f, 1.60f, "單位是公尺：領口前面離地多高", c, at) + G - (open && nk != "high" ? (nk == "v" || nk == "deep" ? 0.10f : 0.0f) : 0.0f);
            Neckline tn; tn.high = true; tn.yF = yF; tn.yB = yF + 0.045f; const f32 roll = nk == "high" ? 0.0035f : 0, in = w.tuck ? band : 0;      // 高領：最上面三公分半是反摺的，厚一層
            w.off = [=](Vec3 p) {
                f32 a = fabsf(p.x), y = p.y - G, arm = msmooth(0.165f, 0.250f, a), A = wr * mclamp(fit * 0.36f, 0.0012f, 0.0070f), rest = msmooth(1.415f, 1.475f, y) * msmooth(0.34f, 0.20f, a), inner = in > 0 || arm > 0.5f || y > 1.20f ? below(p) : mmax(below(p), mmax(below(p + Vec3(0, 0.05f, 0)) - 0.002f, below(p + Vec3(0, 0.10f, 0)) - 0.005f)), base = inner + fit * mlerp(mlerp(mlerp(0.55f, 1.0f, msmooth(1.46f, 1.28f, y)), 0.85f, arm), 0.22f, rest) + 0.0025f, r = (1 - arm) * more * gaussf(y - 1.105f, 0.085f);      // rest：衣服掛在肩膀上，那裡是貼著的。不貼身的衣服從胸口直直垂下來，不會縮進腰裡；slim 和 tight 才收腰
               
                // 皺褶跟著衣服怎麼被扯：腋下往胸口和肩膀放射；胸口和背大致是平的；下面直直垂著；腰側擠出幾道橫的。袖子在手肘內側和袖口才擠在一起
                const f32 pit = rays(0.170f - a, 1.375f - y, 2.6f, p.z * 4, p, sd);
                if (arm > 0) { const f32 el = gaussf(a - 0.445f, 0.050f) * mlerp(0.45f, 1.0f, msmooth(0.03f, -0.04f, p.z)), en = gaussf(a - sx + 0.03f, 0.04f) * msmooth(0.45f, 0.62f, sx), sh = gaussf(a - 0.255f, 0.060f); r += arm * (cuff * msmooth(sx - 0.05f, sx, a) + A * (0.10f * fold(Vec3(a * 5, y * 16, p.z * 16), sd + 1) + (2.0f * el + 1.7f * en) * folds(a * 31 + y * 9, y * 7, p.z * 7, p, sd) + 1.5f * sh * folds((a * 0.80f - y * 0.60f) * 25, (a * 0.60f + y * 0.80f) * 5, p.z * 5, p, sd + 2))); }
                if (arm < 1) { const f32 an = atan2f(p.x, -p.z), lo = msmooth(1.24f, 1.00f, y), wa = gaussf(y - 1.10f, 0.060f) * msmooth(0.05f, 0.14f, a); r += (1 - arm) * A * (0.10f * fold(Vec3(p.x * 9, y * 7, p.z * 9), sd + 1) + 2.1f * pit + 1.25f * lo * folds(sinf(an) * 2.3f, y * 2.6f, cosf(an) * 2.3f, p, sd + 2) + 1.1f * wa * folds((y + a * 0.45f) * 27, an * 2, p.z * 4, p, sd + 4)); }
                if (roll > 0 && a < 0.12f) r += roll * msmooth(-0.038f, -0.033f, tn.hole(p));
                return in > 0 ? mlerp(mmin(base + r, 0.004f), base + r, msmooth(in - 0.005f, in + 0.055f, p.y)) : base + r;      // 紮進去的：到腰帶那裡收緊，上面自然鼓起來
            };
            Neckline nl; { SdfFn sf = [&](Vec3 p) { return S->trunk(p) - w.off(p); }; nl.vee = vee; nl.yF = yF; nl.w0 = open ? mmin(gap, 0.06f) : 0; nl.a = g.f("neckWidth", nk == "boat" ? 0.116f : nk == "high" ? 0.066f : nk == "round" ? 0.096f : col ? (open ? 0.080f : 0.067f) : vee ? 0.086f : 0.081f) * (1 + 0.10f * S->male); if (nk != "high") nl.a = mmax(nl.a, 0.2f * (1 - march(sf, Vec3(0.2f, 1.566f, -0.018f), Vec3(0, 1.566f, -0.018f))) + 0.004f); nl.yS = 1.64f - 0.24f * march(sf, Vec3(nl.a, 1.64f, nl.z0), Vec3(nl.a, 1.40f, nl.z0)); nl.yB = nl.yS + 0.004f; nl.round = !vee && !col; if (nk == "high") { nl.high = true; nl.yS = nl.yB = tn.yB; } }
            std::shared_ptr<const Seam> neck; if (nk != "high" && !col) neck = neckSeam(nl, [&](Vec3 p) { return S->trunk(p) - w.off(p); });
            w.region = [=](Vec3 p) {
                const f32 a = fabsf(p.x), y = p.y, side = (sl <= 0.01f ? 0.12f * msmooth(1.33f + G, 1.25f + G, y) : 0) + 2 * msmooth(1.20f + G, 1.08f + G, y); f32 r = mmax(a - sx - side, hem - y); if (y > 1.05f + G && a < 0.14f) r = mmax(r, neck && neck->near(p) ? neck->hole(p) : nl.hole(p));
                if (sl <= 0.01f) r = mmax(r, a - mlerp(0.150f, 0.186f, msmooth(1.47f + G, 1.36f + G, y)) - side);      /* 無袖：只剪袖襱。腋下以下兩邊都不剪（side），裙襬多寬都行 */ if (open && p.z < 0.02f && y < nl.yF + 0.06f) r = mmax(r, (gap + 0.035f * msmooth(1.20f + G, 0.85f, y) - a) * 0.9f); return r;
            };
            // 臀部以下是一個往下張開的筒子。寬度照這件自己在臀部的外表面；裡面的裙子、褲子比較寬的時候，讓下襬多張開一點，臀部不加寬（不然會鼓出一圈）
            const f32 yb = 0.93f + G, zc = -0.010f; f32 WX = 0.176f + 0.012f + fit, WZ = 0.112f + 0.012f + fit, fl0 = flare0; if (hem < yb - 0.05f) {
                const SdfFn mine = [=, off = w.off](Vec3 p) { const f32 d = S->trunk(p); return d > 0.12f ? d - 0.05f : d - off(p); }; auto side = [&](const SdfFn& f, f32 y) { return 0.40f * (1 - march(f, Vec3(0.40f, y, zc), Vec3(0, y, zc))); }; auto deep = [&](const SdfFn& f, f32 x, f32 y) { f32 z = 0; for (f32 s : {-0.35f, 0.35f}) z = mmax(z, 0.35f * (1 - march(f, Vec3(x, y, zc + s), Vec3(x, y, zc)))); return z; };
                for (f32 y : {yb, yb + 0.03f, yb + 0.06f}) { WX = mmax(WX, side(mine, y)); WZ = mmax(WZ, deep(mine, 0, y)); }
                for (auto& u : under) if (!u.head && !u.foot && u.made.idx.empty()) for (f32 y = 0.90f; y > mmax(hem, 0.56f); y -= 0.04f) {
                    const f32 dy = yb - y, x = side(u.dist, y) + 0.010f + th, lx = 0.092f; if (dy < 0.10f) WX = mmax(WX, x - fl0 * dy); else fl0 = mmax(fl0, (x - WX) / dy);
                    const f32 z = (deep(u.dist, lx, y) + 0.010f + th) / powf(1 - powf(mmin(0.95f, lx / (WX + fl0 * dy)), 2.5f), 0.4f); if (dy < 0.10f) WZ = mmax(WZ, z - fl0 * dy * 0.9f); else fl0 = mmax(fl0, (z - WZ) / (dy * 0.9f)); } }
            const f32 flare = mmin(fl0, 1.2f);
            const bool tube = hem < yb - 0.03f; w.dist = [=, off = w.off](Vec3 p) {      // 臀部以下：身體再加上一個往外張的橢圓筒，兩者取聯集（不會貼著兩條腿）。筒子往上慢慢縮進身體裡（up），接的地方才沒有折線
                f32 d = S->trunk(p), o = d < 0.12f ? off(p) : fit + 0.004f, b = d > 0.12f ? d - 0.05f : d - o; if (!tube || p.y > yb + 0.17f) return b; f32 dy = yb - p.y, dn = mmax(0.0f, dy), up = dn - dy, fl = flare * dy - (1.3f - flare) * up * up / (up + 0.05f), wx = mmax(0.02f, WX + fl), wz = mmax(0.02f, WZ + fl * 0.9f), z = p.z - zc, rr = powf(powf(fabsf(p.x) / wx, 2.5f) + powf(fabsf(z) / wz, 2.5f), 0.4f), an = atan2f(p.x, -z), e = (rr - 1) * mmin(wx, wz);
                if (dn > 0) e -= (0.004f * mmin(1.0f, dn * 12) + 0.030f * mmin(1.0f, dn * 1.6f) * mmin(1.0f, flare * 5)) * 0.5f * (sinf(an * 7 + 2 * gnoise(Vec3(sinf(an) * 3, p.y * 2, cosf(an) * 3), sd)) + 0.6f * gnoise(Vec3(sinf(an) * 6, p.y * 3, cosf(an) * 6), sd + 2)); return sd::smin(b, e, 0.035f); };
            w.box.add(Vec3(-sx - 0.02f, hem - 0.01f, -0.24f - flare * mmax(0.0f, yb - hem))); const f32 yT = mmax(1.545f, nl.yB + 0.02f); w.box.add(Vec3(sx + 0.02f, yT, 0.24f + flare * mmax(0.0f, yb - hem))); { f32 e = 0.26f + flare * mmax(0.0f, yb - hem); w.box.add(Vec3(-e, hem - 0.01f, -e)); w.box.add(Vec3(e, yT, e)); } w.skirt = hem < yb - 0.05f; w.h = 0.0040f; w.off = once(w.off); B.wear.push_back(w);
            if (neck && !open) { Garment k; k.kind = "trim"; k.mat = w.mat; k.col = w.col; k.hem = 9; const f32 e = mclamp(th / 0.0055f, 1.0f, 1.35f); k.made = binding(*neck, 0.0042f * e, 0.0030f * e); k.off = [](Vec3) { return 0.0f; }; k.region = k.dist = [](Vec3) { return 1.0f; }; B.wear.push_back(k); }
            if (col) {                                                        // 翻領：沿著領口先立起來，再往外翻下來貼在衣服上；開襟的外套，前面那段就是大翻領
                SdfFn cloth = w.dist; const f32 hs = g.f("stand", open ? 0.026f : 0.030f), lp = g.f("lapel", 0.072f), sk = open ? gap + 0.002f : 0.008f; const int nu = 160, ns = 5, nf = 5, no = 10, nv = ns + nf + no; std::vector<Vec3> P((size_t)((nu + 1) * (nv + 1))); SdfFn skin = [&](Vec3 p) { return S->trunk(p); }; const f32 o0 = th * 0.35f + 0.0016f;
                std::vector<Vec3> N = neckCurve(nl, cloth, nu + 1, sk); f32 Lc = 0; for (int i = 1; i <= nu; i++) Lc += dist(N[(size_t)i], N[(size_t)i - 1]);
                parallelFor((size_t)(nu + 1), [&](size_t i) {
                    Vec3 x = N[i], T = norm(N[mmin((size_t)nu, i + 2)] - N[i < 2 ? 0 : i - 2]), nn = norm(sdfGrad(cloth, x, 0.008f)), O = norm(cross(nn, T)); if (dot(O, Vec3(x.x, 0, x.z - nl.z0)) + 0.02f * -O.y < 0) O = -O;
                    f32 s = Lc * mmin((f32)i / nu, 1 - (f32)i / nu), fr = msat((x.y - nl.yF) / mmax(0.01f, nl.yS - nl.yF)), side = msmooth(0.80f, 1.0f, fr);                  // s：離前緣多遠（公尺）；side：已經繞到脖子旁邊
                    f32 h = hs * (open ? side : mlerp(0.70f, 1.0f, msmooth(0.0f, 0.10f, s))) + 0.0015f, Lf = open ? mlerp(lp * msmooth(0.0f, 0.62f, fr) * mlerp(1.0f, 0.72f, msmooth(0.74f, 0.80f, fr)), 0.044f, side) : s < 0.036f ? mlerp(0.010f, 0.054f, s / 0.036f) : mlerp(0.054f, 0.036f, msmooth(0.036f, 0.11f, s));      // 襯衫：前緣斜出去成一個尖角；外套：大翻領，下窄上寬
                    const f32 tip = open ? msmooth(0.0f, 0.035f, s) : 1.0f;      /* 大翻領從前襟的布邊上開始，最下面收成一點 */ std::vector<Vec3> q; Vec3 rad = norm(Vec3(x.x, 0, x.z - nl.z0)); for (int k = 0; k <= ns; k++) { f32 v = (f32)k / ns; Vec3 p = x + Vec3(0, h * v - 0.004f * (1 - v), 0) * tip - O * (open ? 0.0040f * tip : 0.0014f); f32 d = skin(p); if (d < 0.0050f) p += rad * (0.0050f - d) * 1.05f; q.push_back(p); }
                    Vec3 base = x + nn * o0 - O * (open ? 0.0030f * tip : 0.0f); for (int k = 1; k <= nf; k++) { f32 v = (f32)k / nf; q.push_back(lerp(q[(size_t)ns], base, v) + rad * (0.0042f * tip * sinf(v * PI))); }
                    Vec3 p = base, dir = O; for (int k = 1; k <= no; k++) { Vec3 g2 = norm(sdfGrad(skin, p, 0.012f)); /* 方向照身體的弧度走，不要被布的皺褶帶偏 */ dir = norm(dir - g2 * dot(dir, g2)); p = toSurface(cloth, p + dir * (Lf / no), o0 + 0.0018f * sinf((f32)k / no * PI), 5); q.push_back(p); } for (int k = 0; k <= nv; k++) P[(size_t)k * (size_t)(nu + 1) + i] = q[(size_t)k];
                }, 8);
                for (int it = 0; it < 6; it++) { const auto Q = P; for (int k = ns + nf + 1; k <= nv; k++) for (int i = 1; i < nu; i++) { const size_t a = (size_t)(k * (nu + 1) + i); P[a] = Q[a] * 0.5f + (Q[a - 1] + Q[a + 1]) * 0.25f; } }      // 外緣順過去，再貼回布面
                parallelFor((size_t)(nu + 1), [&](size_t i) { for (int k = 1; k <= no; k++) { Vec3& p = P[(size_t)(ns + nf + k) * (size_t)(nu + 1) + i]; p = toSurface(cloth, p, o0 + 0.0018f * sinf((f32)k / no * PI), 5); } }, 8);
                for (int it = 0; it < 2; it++) { auto Q = P; for (int k = 1; k < nv; k++) for (int i = 1; i < nu; i++) { size_t a = (size_t)(k * (nu + 1) + i); P[a] = Q[a] * 0.5f + (Q[a - 1] + Q[a + 1] + Q[a - (size_t)(nu + 1)] + Q[a + (size_t)(nu + 1)]) * 0.125f; } }
                Garment k; k.kind = "collar"; k.mat = w.mat; k.col = g.color("collarColor", w.col); k.hem = 9; k.made = ribbon(P, nu, nv, 0.0022f); k.off = [](Vec3) { return 0.0f; }; k.region = k.dist = [](Vec3) { return 1.0f; }; B.wear.push_back(k);
            }
            if (int n = (int)c.num(g, "buttons", 0, 0, 40, at)) { B.buttons.push_back({n, w.dist, mmin(yF, 1.43f + G) - 0.02f, mmax(hem, 0.95f) + 0.05f, c.slot(M, g.str("buttonMat", "plastic"), at), g.color("buttonColor", Vec3(0.75f, 0.72f, 0.66f))}); }
        } else if (kind == "pants") {
            w.mat = tinted(c, M, g, "material", "cotton", at); const f32 hem = pick(g, "length", HEM, 0.075f, 0, 1.6f, "單位是公尺：下襬離地多高", c, at) + G, top = num("rise", 1.055f, 0.85f, 1.30f) + G, fit = pick(g, "fit", FIT, 0.009f, 0, 0.08f, "單位是公尺：離身體多遠", c, at), th = 0.0055f, wide = pick(g, "leg", {{"slim", 0.050f}, {"straight", 0.080f}, {"wide", 0.120f}, {"bell", 0.135f}}, 0.072f, 0.035f, 0.25f, "單位是公尺：褲腳的半徑", c, at), wr = num("wrinkle", 1, 0, 4); w.th = th; w.hem = hem; w.top = top; const bool bell = g.str("leg", "") == "bell";
            const Vec3 K = Dj[HB_SHINR], F(0.1000f, Dj[HB_FOOTR].y, 0.0180f), Lg(0.0950f, Dj[HB_LEGR].y, -0.0250f);
            // 皺褶：褲襠往大腿外側放射、膝蓋後面擠成橫的、褲腳堆幾層；大腿和小腿只有幾條長的
            w.off = [=](Vec3 p) {
                const f32 y = p.y, A = wr * mclamp(fit * 0.36f, 0.0014f, 0.006f), a = fabsf(p.x), front = msmooth(0.03f, -0.03f, p.z), kn = gaussf(y - K.y, 0.055f), an = gaussf(y - hem - 0.045f, 0.055f), lg = atan2f(p.x - copysignf(0.096f, p.x), -p.z);
                const f32 v = 0.10f * fold(Vec3(p.x * 9, y * 6, p.z * 9), sd + 1) + 0.55f * msmooth(0.86f, 0.74f, y) * folds(sinf(lg) * 1.2f + (p.x > 0 ? 9 : 0), y * 2.4f, cosf(lg) * 1.2f, p, sd + 2) + mlerp(1.2f, 2.0f, front) * rays(a + 0.010f, y - 0.815f, 2.7f, p.z * 4, p, sd) + kn * mlerp(1.7f, 0.8f, front) * folds(y * 31 + a * 6, p.x * 7, p.z * 5, p, sd + 3) + 1.7f * an * folds(y * 34 + p.x * 9 + p.z * 5, p.x * 6, p.z * 6, p, sd + 4);
                return below(p) + 0.0025f + fit * mlerp(0.12f, 1.0f, msmooth(top - 0.01f, 0.90f, y)) + A * v; };
            w.region = [=](Vec3 p) { return mmax(mmax(hem - p.y, p.y - (top + 0.006f * p.z / 0.1f)), fabsf(p.x) - 0.40f); };
            w.dist = [=, off = w.off](Vec3 p) {
                f32 d = S->trunk(p); if (d > 0.20f) return d - 0.13f; f32 o = off(p); Vec3 q(fabsf(p.x), p.y, p.z); f32 e = d - o; if (p.y < 0.98f) { f32 kr = 0.090f * (1 + 0.5f * (S->male * 0.05f)) + fit * 0.6f; Vec3 a(Lg.x + 0.002f, 0.870f + G, Lg.z), b(F.x, hem - 0.02f, F.z - 0.012f); f32 t = msat((a.y - p.y) / (a.y - b.y)), r = mlerp(kr, wide, bell ? powf(t, 2.6f) : wide < 0.06f ? powf(t, 0.65f) : t); if (bell) r = mmax(r - 0.030f * gaussf(p.y - K.y - 0.04f, 0.14f), 0.066f); Vec3 cc = lerp(a, b, t); f32 leg = len(Vec2(q.x - cc.x, (q.z - cc.z) * 0.94f)) - r - (o - fit) * 0.8f; e = sd::smin(e, sd::smax(leg, (p.y - a.y) * 0.45f, 0.05f), 0.035f); }
                return p.y < 0.86f ? sd::smax(e, mmin(0.0025f - fabsf(p.x), 0.795f + G - p.y), 0.010f) : e; };
            f32 e = 0.24f + wide * 0.5f; w.box.add(Vec3(-e, hem - 0.01f, -e)); w.box.add(Vec3(e, top + 0.02f, e)); w.h = 0.0042f; w.off = once(w.off); B.wear.push_back(w);
            if (g.boolean("belt", false) || g.has("beltColor")) { Garment k = w; k.kind = "belt"; k.mat = c.slot(M, g.str("beltMat", "leather"), at); k.col = g.color("beltColor", Vec3(1)); k.stripe = 0; k.th = 0.0050f; auto o2 = w.off; const f32 y0 = top - 0.052f; k.hem = 9; k.off = [=](Vec3 p) { return o2(p) + 0.0055f; }; k.region = [=](Vec3 p) { return mmax(y0 - p.y, p.y - y0 - 0.034f); }; k.dist = [=, off = k.off](Vec3 p) { f32 d = S->trunk(p); return d > 0.10f ? d - 0.05f : d - off(p); }; k.box = Box3(); k.box.add(Vec3(-0.21f, y0 - 0.01f, -0.18f)); k.box.add(Vec3(0.21f, y0 + 0.045f, 0.17f)); k.h = 0.0034f; B.wear.push_back(k); }
        } else if (kind == "skirt") {
            w.mat = tinted(c, M, g, "material", "cotton", at); const f32 hem = pick(g, "length", HEM, 0.50f, 0, 1.6f, "單位是公尺：下襬離地多高", c, at) + G, top = num("rise", 1.07f, 0.85f, 1.30f) + G, flare = num("flare", 0.22f, 0, 1.2f), th = 0.0055f; const int pl = mclamp(g.i("pleats", 14), 0, 80); w.th = th; w.hem = hem; w.top = top; w.skirt = true;
            w.off = [=](Vec3 p) { return below(p) + 0.007f; }; w.region = [=](Vec3 p) { return mmax(hem - p.y, p.y - top); };
            w.dist = [=, off = w.off](Vec3 p) { f32 y0 = 0.95f + G, k = msmooth(top - 0.02f, y0 - 0.02f, p.y), dy = mmax(0.0f, top - p.y), d = p.y > 0.80f ? S->trunk(p) : 1e9f, o = d < 0.1f ? off(p) : 0.008f, z = p.z + 0.012f + 0.022f * msmooth(0.95f, 1.07f, p.y), wx = 0.150f + 0.030f * msmooth(0, 0.12f, dy) + 0.012f + flare * dy, wz = 0.098f + 0.024f * msmooth(0, 0.12f, dy) + 0.012f + flare * dy, rr = sqrtf(sq(p.x / wx) + sq(z / wz)), an = atan2f(p.x, -z), e = (rr - 1) * mmin(wx, wz); f32 am = mmin(0.030f, 0.10f * dy * (0.3f + flare)); if (pl) am = mmin(am, 2.6f * len(Vec2(p.x, z)) / pl);      /* 褶子越多越淺，不然會變成一片片刀片 */ if (pl) e -= am * (0.5f * sinf(an * pl + 1.2f * gnoise(Vec3(an * 2, p.y * 1.5f, 1), sd)) + 0.35f * gnoise(Vec3(sinf(an) * 4, p.y * 2.5f, cosf(an) * 4), sd + 3)); if (d > 1e8f) return e; f32 b = d > 0.12f ? d - 0.05f : d - o; return sd::smin(mlerp(b, e, k), mmax(b, y0 - 0.06f - p.y), 0.02f); };
            f32 e = 0.24f + flare * (top - hem) + 0.04f; w.box.add(Vec3(-e, hem - 0.01f, -e)); w.box.add(Vec3(e, top + 0.02f, e)); w.h = 0.0050f; w.off = once(w.off); B.wear.push_back(w);
        } else if (kind == "shoes" || kind == "boots") { B.shod = true;
            const bool boot = kind == "boots"; w.mat = tinted(c, M, g, "material", "leather", at); w.mat2 = c.slot(M, g.str("soleMat", "plastic"), at); w.col = g.color("color", Vec3(1)); w.col2 = g.color("sole", Vec3(0.055f, 0.046f, 0.040f)); const f32 top = (boot ? num("height", 0.26f, 0.08f, 0.60f) : num("height", 0.082f, 0.04f, 0.20f)) + G; w.th = 0.005f; w.hem = 0; const f32 X = 0.1015f;
            auto foot = [=](Vec3 p) { Vec3 q(fabsf(p.x) - X, p.y, -p.z); f32 d = sd::cone(q, Vec3(0.000f, 0.046f + G, -0.038f), Vec3(0.004f, 0.036f + G, 0.090f), 0.0385f, 0.0370f); d = sd::smin(d, sd::ell(q - Vec3(-0.001f, 0.026f + G, 0.122f), Vec3(0.0465f, 0.0290f, 0.0600f)), 0.020f); d = sd::smin(d, sd::cone(q, Vec3(0.0f, 0.055f + G, -0.022f), Vec3(0.001f, 0.078f + G, 0.035f), 0.036f, 0.030f), 0.025f); f32 leg = S->trunk(p) - (boot ? 0.011f : 0.0055f); return sd::smin(d, leg, 0.018f); };
            w.off = [](Vec3) { return 0.006f; }; w.region = [=](Vec3 p) { f32 z = -p.z; return p.y - top - (boot ? 0.012f * sinf(z * 20) : z > 0.015f ? 0.55f * (z - 0.015f) : 0.10f * (0.015f - z)); };
            w.dist = [=](Vec3 p) { f32 b = foot(p); return sd::smax(b, 0.0105f - p.y, 0.004f) - (boot ? 0.0016f * fold(Vec3(p.x * 10, p.y * 26, p.z * 10), sd) * msmooth(0.10f, 0.14f, p.y) : 0.0f); };
            w.sole = [=](Vec3 p) { Vec2 q(fabsf(p.x) - X, -p.z); auto cap = [&](Vec2 a, Vec2 b, f32 ra, f32 rb) { Vec2 d = b - a; f32 t = msat(dot(q - a, d) / dot(d, d)); return len(q - a - d * t) - mlerp(ra, rb, t); }; f32 d = sd::smin(cap({0.000f, -0.038f}, {0.004f, 0.050f}, 0.0400f, 0.0385f), cap({0.003f, 0.080f}, {-0.002f, 0.138f}, 0.0490f, 0.0445f), 0.05f); return sd::smax(d, mmax(p.y - 0.0135f, -p.y), 0.003f); };
            w.box.add(Vec3(X - 0.10f, -0.002f, -0.24f)); w.box.add(Vec3(X + 0.10f, top + 0.05f, 0.13f)); w.foot = true; w.h = 0.0036f; B.wear.push_back(w);
        } else if (kind == "hat") {
            const FaceShape* F = &S->face; w.mat = tinted(c, M, g, "material", "felt", at); w.head = true; const f32 cr = num("crown", 0.115f, 0.02f, 0.50f), br = num("brim", 0.075f, 0, 0.40f), curl = num("curl", 0.10f, -1, 2), up = num("lift", 0.020f, 0, 0.10f), y0 = num("y", 0.048f, -0.02f, 0.10f), dent = num("dent", 0, 0, 0.10f), front = g.f("frontOnly", 0), dome = g.f("dome", 0), roll = g.f("roll", 0), th = 0.0062f; if (br <= 0 || front > 0) w.col2 = g.color("color2", w.col);      /* 便帽、毛帽沒有帽帶 */ w.th = th; w.hem = 9; w.bandY = y0;
            f32 hx = 0, zf = 0, zb = 0; for (int i = 0; i < 96; i++) { f32 az = TAU * i / 96, r = 0.09f; for (int k = 0; k < 12; k++) { f32 n = F->skull(Vec3(sinf(az) * r, y0, cosf(az) * r)); r = sqrtf(mmax(1e-4f, n * n - y0 * y0)); } hx = mmax(hx, fabsf(sinf(az)) * r); zf = mmax(zf, cosf(az) * r); zb = mmin(zb, cosf(az) * r); }      // 這顆頭在帽圈的高度多寬、多深
            const f32 ha = hx + 0.008f, hb = (zf - zb) * 0.5f + 0.006f, hz = (zf + zb) * 0.5f;
            w.off = [](Vec3) { return 0.0f; }; w.region = [](Vec3) { return 1.0f; };
            w.dist = [=](Vec3 p) { Vec3 q = F->toQ(p); q = rot(qx(-0.10f), q - Vec3(0, y0, hz)); f32 az = atan2f(q.x, q.z), r = len(Vec2(q.x, q.z)), a = ha + up, b = hb + up, e = a * b / sqrtf(sq(b * sinf(az)) + sq(a * cosf(az))), yy = q.y, taper = 1 - 0.16f * msat(yy / cr); if (roll > 0) e += 0.0045f * msmooth(roll + 0.003f, roll - 0.003f, yy); f32 side = r - e * taper, tp = yy - cr + dent * expf(-sq(q.x / 0.022f)) * (0.5f + 0.5f * msat((q.z + 0.05f) / 0.12f)); f32 out = dome > 0 ? (powf(powf(r / e, dome) + powf(mmax(0.0f, yy) / cr, dome), 1 / dome) - 1) * mmin(e, cr) : sd::smax(side, tp, 0.035f), shell = sd::smax(mmax(out, -out - th), -yy - 0.002f, 0.003f);
                f32 rim = 1e9f; if (br > 0) { f32 w2 = br * (front > 0 ? msmooth(1.25f, 0.55f, fabsf(az)) : 1.0f), t = msat((r - e) / mmax(0.01f, br)), h = curl * br * t * t * (0.35f + 0.65f * sq(sinf(az))) - (front > 0 ? 0.20f * br * t : 0); rim = sd::smax(fabsf(yy - h) / sqrtf(1 + sq(2 * curl * t)) - th * 0.6f, mmax(r - e - w2, e - 0.012f - r), 0.004f); } return mmin(shell, rim) * F->hs; };
            w.box.add(F->toP(Vec3(-0.12f - up - br, -0.03f, -0.13f - up - br))); w.box.add(F->toP(Vec3(0.12f + up + br, y0 + mmax(cr, curl * br) + 0.05f, 0.13f + up + br))); if (curl < 0) w.box.add(F->toP(Vec3(0, y0 + curl * br - 0.05f, 0))); w.h = 0.0030f; B.wear.push_back(w);
        } else c.error(at + ".kind", "不認得「" + kind + "」；可以用 top、robe、pants、skirt、shoes、boots、hat，或簡寫 tshirt、shirt、sweater、vest、jacket、coat、dress、shorts、trousers、jeans、sneakers、cap、beanie");
    }
    // 自己寫的欄位裡，沒有用到的、型別不對的：上面讀的是展開後的副本，在這裡對回原本的位置
    for (auto& g : list.a) { const int from = g.i("//i", -1); if (from < 0 || !c.errors.empty()) continue; const std::string at = where + strf(".wear[%d]", from); const Json& o = own[from]; std::vector<std::string> un, bad; g.unused("", un); for (auto& u : un) if (o.isObj() && o.has(u.c_str())) c.note(at + "." + u, "沒有用到的欄位"); g.wrong(at, bad); for (auto& b : bad) c.notes.push_back(b); }
    f32 waist = 0; for (auto& w : B.wear) if (w.top < 9) waist = mmax(waist, w.top - 0.045f);
    if (waist > 0) for (auto& w : B.wear) if (w.tuck && w.made.idx.empty()) { w.region = [r = w.region, waist](Vec3 p) { return mmax(r(p), waist - p.y); }; w.box.lo.y = mmax(w.box.lo.y, waist - 0.01f); w.hem = mmax(w.hem, waist); }      // 紮進去的上衣：腰線以下看不見，不做，才不會從裙子冒出來
}
bool wearCovers(const HumanBuild& B, Vec3 p) {                                 // 這一塊皮膚有沒有被衣服蓋住
    for (auto& g : B.wear) { if (g.head) continue; if (g.foot) { if (g.region(p) < -0.012f) return true; continue; } f32 r = g.region(p); if (r > -0.010f) continue; if (g.skirt && p.y < 0.90f && p.y < g.hem + 0.13f) continue; if (g.dist(p) < -0.002f) return true; } return false;
}
void buildWear(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    Model& M = B.m; const HumanShape& S = B.shape; const int nb = HB_COUNT; const f32 dt = c.num(j, "detail", 1, 0.4f, 6, where);
    for (f32 y = 0.26f; y < 1.0f; y += 0.02f) { f32 z = 0; for (f32 x : {0.075f, 0.10f, 0.125f}) z = mmin(z, -0.30f * (1 - march([&](Vec3 p) { return S.trunk(p); }, Vec3(x, y, -0.30f), Vec3(x, y, 0)))); B.lapTop.push_back({y, z - 0.014f}); }      // 大腿、小腿最前面在哪裡
    for (auto& g : B.wear) {
        if (!g.made.idx.empty()) { Mesh m = g.made; m.setMat(g.mat); m.setColor(g.col); setWeights(m, nb, [&](Vec3 p, f32* w) { S.weights(p, w); }); smoothWeights(m, 4); S.wear(m); M.mesh.append(m); continue; }
        for (int side = 0; side < (g.foot ? 2 : 1); side++) for (int part = 0; part < (g.foot ? 2 : 1); part++) {
            SdfOpt o; o.h = g.h * dt; o.lip = 1.9f; const f32 th = g.th; Box3 bx = g.box; if (side) { f32 a = bx.lo.x; bx.lo.x = -bx.hi.x; bx.hi.x = -a; } if (part) { bx.hi.y = 0.018f; o.h = 0.003f; }
            // 內外兩面至少隔兩格，不然做網格的時候會黏在一起、破洞。場的斜率大於 1 的地方（寬裙襬、百褶）同樣的數值代表比較短的距離，內面要多退一點
            const f32 T = mmax(mmax(th, 0.010f), 2 * o.h); f32 steep = 1; if (!g.head && !part) { Rng q(7); std::vector<f32> s; for (int i = 0; i < 400; i++) { Vec3 p(q.range(bx.lo.x, bx.hi.x), q.range(bx.lo.y, bx.hi.y), q.range(bx.lo.z, bx.hi.z)), a; for (int k = 0; k < 4; k++) { a = sdfGrad(g.dist, p, 0.002f); p -= a * (g.dist(p) / mmax(0.2f, dot(a, a))); } if (fabsf(g.dist(p)) < 0.002f && g.region(p) < 0) s.push_back(len(a)); } if (s.size() > 20) { std::sort(s.begin(), s.end()); steep = s[s.size() * 19 / 20]; } o.lip = mmax(o.lip, steep * 1.3f); }
            Mesh m = meshSdf([&](Vec3 p) { if (part) return g.sole(p); f32 d = g.dist(p); if (g.head) return d; f32 r = g.region(p); return sd::smax(mmax(d, -d - (steep < 1.12f || d > -0.006f || d < -0.05f ? T : T * mclamp(len(sdfGrad(g.dist, p, 0.002f)), 1.0f, 2.6f))), r, 0.002f); }, bx, o); if (m.idx.empty()) { c.error(where + ".wear", "「" + g.kind + "」這一件做不出來：長度、領口、腰的高度互相矛盾"); continue; }
            if (!part && !g.head) parallelFor(m.p.size(), [&](size_t i) {         // 邊緣的頂點移到「布面」和「剪裁線」真正的交線上，邊才會整齊
                Vec3 p = m.p[i]; f32 d = g.dist(p), r = g.region(p); if (fabsf(d) > o.h * 0.75f || fabsf(r) > o.h * 0.75f) return; Vec3 q = p; for (int k = 0; k < 5; k++) { d = g.dist(q); Vec3 a = sdfGrad(g.dist, q, 0.002f); q -= a * (d / mmax(0.2f, dot(a, a))); r = g.region(q); a = sdfGrad(g.region, q, 0.002f); q -= a * (r / mmax(0.2f, dot(a, a))); } if (dist(p, q) < o.h * 1.3f) { m.p[i] = q; m.n[i] = norm(sdfGrad(g.dist, q, 0.004f)); }
            }, 128);
            const u32 mat = part ? g.mat2 : g.mat; auto outer = [&](Vec3 p) { if (g.head || g.foot) return p; const f32 d = g.dist(p); if (d > -0.002f) return p; const Vec3 a = sdfGrad(g.dist, p, 0.002f); return p - a * (d / mmax(0.3f, dot(a, a))); };      // 裡層的點 → 正對面的外層：兩層用同一組骨頭權重、塌一樣多，彎腰、坐下才不會互相穿過去
            parallelFor(m.p.size(), [&](size_t i) { Vec3 p = m.p[i]; f32 a = atan2f(p.x, -p.z), ax = fabsf(p.x); m.uv[i] = g.head ? Vec2(a * 0.1f, p.y) : ax > 0.205f && p.y > 1.30f ? Vec2(atan2f(p.y - 1.45f, p.z) * 0.05f, ax) : Vec2(a * 0.15f, p.y); Vec3 col = part ? g.col2 : g.col; if (g.head && fabsf(S.face.toQ(p).y - g.bandY - 0.012f) < 0.012f) col = g.col2; m.c[i] = packRgba(col); m.aux[i] = packAux(mat); }, 512);
            if (g.head) { Skin4 k; k.j[0] = k.j[1] = k.j[2] = k.j[3] = HB_HEAD; m.skin.assign(m.p.size(), k); }
            else setWeights(m, nb, [&](Vec3 p0, f32* w) {
                const Vec3 p = outer(p0); if (g.foot) { bool L = p.x < 0; if (p.y > 0.095f) { S.weights(p, w); return; } f32 k = msmooth(0.085f, 0.125f, -p.z); w[L ? HB_FOOTL : HB_FOOTR] = 1 - k; w[L ? HB_TOEL : HB_TOER] = k; return; }
                if (g.skirt && p.y < 0.96f) { Vec3 q(mmax(0.075f, fabsf(p.x) * 0.8f), mmax(p.y, 0.32f), p.z * 0.8f); f32 v[HB_COUNT] = {0}; S.weights(q, v); for (int i = HB_TWIST; i < HB_COUNT; i++) { v[M.skel.b[(size_t)i].parent] += v[i]; v[i] = 0; } f32 th = v[HB_LEGR] + v[HB_LEGL], sh = v[HB_SHINR] + v[HB_SHINL] + v[HB_FOOTR] + v[HB_FOOTL] + v[HB_TOER] + v[HB_TOEL], t = 0; for (int i = 0; i < HB_COUNT; i++) t += v[i]; th /= t; sh /= t; f32 r = msmooth(-0.13f, 0.13f, p.x); w[HB_HIPS] = mmax(0.0f, 1 - th - sh); w[HB_LEGR] = th * r; w[HB_LEGL] = th * (1 - r); w[HB_SHINR] = sh * r; w[HB_SHINL] = sh * (1 - r); return; }      // 大腿、小腿的比例照身體，左右之間抹開
                S.weights(p, w); });
            const size_t lap0 = B.lap.size(); if (g.skirt) for (size_t i = 0; i < m.p.size(); i++) {      // 坐下來：前片塌到大腿上，兩側順著大腿外緣垂下去
                const Vec3 p0 = m.p[i]; if (p0.y > 0.97f || p0.z > 0.01f) continue; const Vec3 p = outer(p0); const f32 dz = (mmin(-0.035f, lut(B.lapTop, p.y) + 0.55f * mmax(0.0f, fabsf(p.x) - mlerp(0.125f, 0.150f, msmooth(0.45f, 0.80f, p.y)))) + mmin(mmax(0.0f, -g.dist(p0)), 0.007f) - p0.z) * msmooth(0.97f, 0.84f, p.y) * msmooth(0.0f, -0.05f, p.z) * mlerp(0.30f, 1.0f, msmooth(0.34f, 0.50f, p.y)); if (dz > 0.001f) B.lap.push_back({(u32)i, p.x, dz, Vec3()}); }
            if (!g.head) { smoothWeights(m, g.foot ? 2 : g.skirt ? 14 : 6); S.wear(m, g.kind == "pants" || g.foot, g.skirt ? 0.36f : 0); }
            if (B.lap.size() > lap0) { std::vector<Vec3> q = m.p, nn(m.p.size()); for (size_t i = lap0; i < B.lap.size(); i++) q[B.lap[i].v].z += B.lap[i].dz; for (size_t t = 0; t < m.idx.size(); t += 3) { const u32 *v = &m.idx[t]; const Vec3 c = cross(q[v[1]] - q[v[0]], q[v[2]] - q[v[0]]); for (int e = 0; e < 3; e++) nn[v[e]] += c; } for (size_t i = lap0; i < B.lap.size(); i++) { Lap& l = B.lap[i]; l.n = norm(nn[l.v]) - m.n[l.v]; l.v += (u32)M.mesh.p.size(); } }
            M.mesh.append(m);
        }
    }
    for (auto& b : B.buttons) for (int i = 0; i < b.n; i++) {                  // 鈕扣：沿著前襟一排
        f32 y = mlerp(b.y0, b.y1, b.n > 1 ? (f32)i / (b.n - 1) : 0.5f), lo = -0.30f, hi = 0; for (int k = 0; k < 24; k++) { f32 m = (lo + hi) * 0.5f; (b.dist(Vec3(0, y, m)) < 0 ? hi : lo) = m; } Mesh m = mkLathe({{0, 0}, {0.0058f, 0}, {0.0062f, 0.0012f}, {0.0052f, 0.0024f}, {0, 0.0020f}}, 20); m.transform(mtrs(Vec3(0, y, lo - 0.0002f), qx(-PI * 0.5f))); m.setMat(b.mat); m.setColor(b.col); setWeights(m, nb, [&](Vec3 p, f32* w) { S.weights(p, w); }); S.wear(m); M.mesh.append(m);
    }
}
}  // namespace i2m
