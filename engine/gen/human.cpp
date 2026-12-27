#include "face.h"
#include "facelib.h"
#include <set>

#include "../anim/rig.h"

namespace i2m {

// ── 頭 ──
void FaceShape::build(const BodyShape& s, const FaceShape* sf, Vec3 stdHead) {
    const BodyBase& B = *s.b; male = s.male; const Vec3 H = s.jb[HB_HEAD], e = s.jb[HB_EYER]; hs = s.hs; k = (s.point("crown").y - s.point("chin").y) / 0.2086f / hs; O = sf ? H + (sf->O - stdHead) * (k * hs) : Vec3(0, e.y, e.z + 0.0728f); O.x = 0;
    // 從外面往原點打射線，記下頭皮、臉在每個方向的距離；打不到的（耳朵挖掉的洞、脖子）從旁邊補平
    const std::vector<f32>& ear = B.maskOf("ears"); std::vector<u32> tri; auto ok = [&](u32 v) { int h = B.headOf[v]; if (h < 0 || ear[(size_t)h] > 0.5f || B.mat[v] != BodyBase::SKIN) return false; f32 w = 0; for (int n = 0; n < 4; n++) if (B.skin[v].j[n] >= HB_HEAD && B.skin[v].j[n] <= HB_EYER) w += B.skin[v].w[n]; return w > 0.5f; };
    for (size_t f = 0; f + 3 < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; if (ok(q[0]) && ok(q[1]) && ok(q[2]) && ok(q[3])) for (u32 v : {q[0], q[1], q[2], q[0], q[2], q[3]}) tri.push_back(v); }
    Bvh bv; bv.build(s.p, tri); const f32 R = 0.24f * k * hs; tab.assign((size_t)(NA * (NE + 1)), 0); std::vector<u8> has(tab.size(), 0);
    parallelFor(tab.size(), [&](size_t i) { f32 a = ((f32)(i % NA) / NA - 0.5f) * TAU, el = ((f32)(i / NA) / NE - 0.5f) * PI; Vec3 q(cosf(el) * sinf(a), sinf(el), cosf(el) * cosf(a)), u(q.x, q.y, -q.z); Hit h = bv.ray(O + u * R, -u, R); if (h.ok() && R - h.t > 0.03f * hs && dot(bv.triN(h.tri), u) > 0) { tab[i] = (R - h.t) / hs; has[i] = 1; } }, 64);
    f32 m = 0; int n = 0; for (size_t i = 0; i < tab.size(); i++) if (has[i]) { m += tab[i]; n++; } m = n ? m / n : 0.1f; for (size_t i = 0; i < tab.size(); i++) if (!has[i]) tab[i] = m;
    for (int it = 0; it < 600; it++) for (int y = 0; y <= NE; y++) for (int x = 0; x < NA; x++) { size_t i = (size_t)(y * NA + x); if (has[i]) continue; if (y == 0 || y == NE) { f32 t = 0; for (int z = 0; z < NA; z++) t += tab[(size_t)((y ? NE - 1 : 1) * NA + z)]; for (int z = 0; z < NA; z++) if (!has[(size_t)(y * NA + z)]) tab[(size_t)(y * NA + z)] = t / NA; break; } tab[i] = 0.25f * (tab[(size_t)(y * NA + (x + 1) % NA)] + tab[(size_t)(y * NA + (x + NA - 1) % NA)] + tab[i - NA] + tab[i + NA]); }
    // 耳朵另外記一張細的：兩側各 EN × EN 格
    tri.clear(); for (size_t f = 0; f + 3 < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; bool e = false; for (int i = 0; i < 4; i++) e |= B.headOf[q[i]] >= 0 && ear[(size_t)B.headOf[q[i]]] > 0.5f; if (e) for (u32 v : {q[0], q[1], q[2], q[0], q[2], q[3]}) tri.push_back(v); }
    Bvh be; be.build(s.p, tri); ears.assign(2 * EN * EN, 0); over = ears; parallelFor(ears.size(), [&](size_t i) { const f32 a = 0.95f + 1.35f * (f32)(i % EN) / (EN - 1), el = -0.75f + 1.2f * (f32)(i / EN % EN) / (EN - 1); const Vec3 q((i < EN * EN ? 1 : -1) * cosf(el) * sinf(a), sinf(el), cosf(el) * cosf(a)), u(q.x, q.y, -q.z); const Hit h = be.ray(O + u * R, -u, R); if (h.ok()) ears[i] = mmax(0.0012f, (R - h.t) / hs - skull(q)); }, 64);      // 耳窩比補平的頭皮還深：也算耳朵
    parallelFor(ears.size(), [&](size_t i) { const int x = (int)(i % EN), y = (int)(i / EN % EN); const size_t b = i / (EN * EN) * (EN * EN); f32 m = 0; for (int dy = -12; dy <= 12; dy++) for (int dx = -12; dx <= 12; dx++) if (x + dx >= 0 && x + dx < EN && y + dy >= 0 && y + dy < EN) m = mmax(m, ears[b + (size_t)((y + dy) * EN + x + dx)] - 0.0014f * sqrtf((f32)(dx * dx + dy * dy))); over[i] = m; }, 64);
}
f32 FaceShape::earOut(Vec3 u, bool wide) const {
    const f32 x = (atan2f(fabsf(u.x), u.z) - 0.95f) / 1.35f * (EN - 1), y = (asinf(mclamp(u.y / mmax(1e-9f, len(u)), -1.0f, 1.0f)) + 0.75f) / 1.2f * (EN - 1); if (!(x >= 0 && y >= 0 && x < EN - 1 && y < EN - 1)) return 0; const int i = (int)x, j = (int)y; const f32 a = x - i, b = y - j; const std::vector<f32>& t = wide ? over : ears; const size_t o = (u.x > 0 ? 0 : EN * EN) + (size_t)(j * EN + i); return mlerp(mlerp(t[o], t[o + 1], a), mlerp(t[o + EN], t[o + EN + 1], a), b);
}
f32 FaceShape::skull(Vec3 u) const {
    f32 x = (atan2f(u.x, u.z) / TAU + 0.5f) * NA, y = (asinf(mclamp(u.y / mmax(1e-9f, len(u)), -1.0f, 1.0f)) / PI + 0.5f) * NE; int i = (int)x, j = mmin((int)y, NE - 1); f32 a = x - i, b = y - j; auto g = [&](int p, int q) { return tab[(size_t)(q * NA + p % NA)]; }; return mlerp(mlerp(g(i, j), g(i + 1, j), a), mlerp(g(i, j + 1), g(i + 1, j + 1), a), b);
}
f32 FaceShape::hairline(f32 az) const {
    static const std::vector<Vec2> T = {{0, 0.0690f}, {0.436f, 0.0680f}, {0.785f, 0.0570f}, {1.012f, 0.036f}, {1.152f, 0.019f}, {1.290f, -0.005f}, {1.400f, -0.019f}, {1.470f, -0.017f}, {1.540f, 0.006f}, {1.640f, 0.010f}, {1.790f, 0.004f}, {1.900f, -0.018f}, {2.040f, -0.042f}, {2.300f, -0.057f}, {2.618f, -0.064f}, {PI, -0.067f}};      // 額頭 → 鬢角 → 繞過耳朵 → 後頸
    return (swept ? mmax(lut(T, az), 0.006f * msmooth(1.16f, 1.24f, az) * msmooth(1.90f, 1.80f, az) - 9 * (az < 1.16f || az > 1.90f)) : lut(T, az)) * k + line * msmooth(1.15f, 0.80f, az);      // swept：往後梳，不留鬢角
}
f32 FaceShape::inHair(Vec3 q) const {
    const f32 az = atan2f(fabsf(q.x), q.z), e = 0.05f, R = mmax(0.03f, sqrtf(q.x * q.x + q.z * q.z)), sl = (hairline(az + e) - hairline(az - e)) / (2 * e * R);      // 鬢角的邊幾乎是直的：高度差要換成真正的距離
    return (q.y - hairline(az)) / sqrtf(1 + sl * sl) + (swept ? 0 : 0.0055f * gaussf(az - 1.06f, 0.15f)) + 0.0026f * gnoise(q * 85.0f, 21) + 0.0016f * gnoise(q * 240.0f, 22);
}

// ── 假人 ──
static u8 partOf(int b) {
    static const u8 L[8] = {BP_ARML, BP_ARML, BP_ARMR, BP_ARMR, BP_LEGL, BP_LEGL, BP_LEGR, BP_LEGR}; if (b >= HB_TWIST) return L[(b - HB_TWIST) / 3]; if (b >= HB_FINGERR) return BP_ARMR; if (b >= HB_FINGERL) return BP_ARML;
    return b >= HB_LEGR ? BP_LEGR : b >= HB_LEGL ? BP_LEGL : b > HB_SHOULDERR ? BP_ARMR : b == HB_SHOULDERR || b == HB_SHOULDERL ? BP_TRUNK : b > HB_SHOULDERL ? BP_ARML : b >= HB_HEAD ? BP_HEAD : BP_TRUNK;
}
const Dummy& Dummy::get() {
    static const Dummy D = [] {
        Dummy d; d.b.standard(); const BodyBase& B = *d.b.b; d.t = d.b.tpose(); d.part.resize(d.t.size()); for (size_t i = 0; i < d.t.size(); i++) { int j = 0; for (int n = 1; n < 4; n++) if (B.skin[i].w[n] > B.skin[i].w[j]) j = n; d.part[i] = partOf(B.skin[i].j[j]); }
        const Vec3 cn(0, 1, -0.45f), c0(0, 1.5525f, -0.020f); std::set<std::pair<u32, u32>> edge; auto face = [](std::vector<u32>& o, const u32* q) { for (u32 v : {q[0], q[1], q[2], q[0], q[2], q[3]}) o.push_back(v); };
        for (size_t f = 0; f + 3 < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; if (B.mat[q[0]] > BodyBase::SOCK) continue; face(d.tri, q); bool low = true; for (int i = 0; i < 4; i++) low &= dot(d.t[q[i]] - c0, cn) < 0; if (!low) continue; face(d.cut, q); for (int i = 0; i < 4; i++) { u32 a = q[i], b = q[(i + 1) & 3]; if (a != b && !edge.erase({b, a})) edge.insert({a, b}); } }
        // 沿著脖子最細的地方斜斜切開（前低後高，避開下巴），剩下的有向邊就是切口；往上接一圈
        std::map<u32, u32> next; for (auto& e : edge) next[e.first] = e.second; u32 s = next.empty() ? 0 : next.begin()->first, v = s; do { d.ring.push_back(v); auto r = next.find(v); if (r == next.end()) break; v = r->second; } while (v != s && d.ring.size() < next.size() + 1);
        const u32 nv = (u32)d.t.size(), n = (u32)d.ring.size(); for (u32 i = 0; i < n; i++) { u32 a = d.ring[i], b = d.ring[(i + 1) % n], c = nv + i, e = nv + (i + 1) % n; for (u32 x : {b, a, c, b, c, e, e, c, nv + n}) d.cut.push_back(x); }
        d.trunk.build(d.neckless(d.b, d.t), d.cut); d.trunk.bake(); d.skin.build(d.t, d.tri); d.face.build(d.b); d.soften(); return d; }();
    return D;
}
std::vector<Vec3> Dummy::neckless(const BodyShape& s, const std::vector<Vec3>& T) const {
    // 切口沿著網格走，是鋸齒狀的；往上接的那一圈先磨圓，牆面才不會自己摺到自己
    std::vector<Vec3> r = T, o; const Vec3 ax = norm(s.jt[HB_HEAD] - s.jt[HB_NECK1]); const f32 top = s.jt[HB_HEAD].y + 0.10f; const size_t n = ring.size(); Vec3 c; for (u32 v : ring) o.push_back(T[v] + ax * ((top - T[v].y) / ax.y));
    for (int it = 0; it < 24; it++) { auto q = o; for (size_t i = 0; i < n; i++) o[i] = q[i] * 0.5f + (q[(i + 1) % n] + q[(i + n - 1) % n]) * 0.25f; } for (auto& p : o) { r.push_back(p); c += p / (f32)n; } r.push_back(c); return r;
}
// 皮膚在胸口下面那一節，跟著哪根骨頭變得很急；布照著跟，彎腰駝背的時候會折成一階。所以布在軀幹上的權重沿著身體磨寬（大約 5 公分），腋下、領口、腰帶以下維持原樣
void Dummy::soften() {
    const BodyBase& B = *b.b; std::vector<u32> list; std::vector<f32> m; softAt.assign(t.size(), ~0u);
    for (size_t i = 0; i < t.size(); i++) { const f32 y = t[i].y - HUMAN_SOLE, k = part[i] == BP_TRUNK ? msmooth(0.96f, 1.06f, y) * msmooth(1.37f, 1.29f, y) * msmooth(0.19f, 0.14f, fabsf(t[i].x)) : 0; if (k > 0) { softAt[i] = (u32)list.size(); list.push_back((u32)i); m.push_back(k); } }
    std::vector<std::vector<u32>> near(list.size()); for (size_t f = 0; f + 3 < B.quads.size(); f += 4) for (int i = 0; i < 4; i++) { const u32 a = B.quads[f + (size_t)i]; if (softAt[a] != ~0u) near[softAt[a]].push_back(B.quads[f + (size_t)((i + 1) & 3)]); }
    auto of = [&](u32 v, const std::vector<std::array<f32, HB_COUNT>>& S) { if (softAt[v] != ~0u) return S[softAt[v]]; std::array<f32, HB_COUNT> o{}; for (int n = 0; n < 4; n++) o[B.skin[v].j[n]] += B.skin[v].w[n]; return o; };
    const auto keep = softAt; softAt.assign(t.size(), ~0u); soft.resize(list.size()); for (size_t i = 0; i < list.size(); i++) soft[i] = of(list[i], soft); softAt = keep;
    for (int it = 0; it < 40; it++) { const auto S = soft; parallelFor(list.size(), [&](size_t i) { std::array<f32, HB_COUNT> a = S[i]; for (u32 v : near[i]) { const auto o = of(v, S); for (int z = 0; z < HB_COUNT; z++) a[(size_t)z] += o[(size_t)z]; } const f32 k = 1.0f / (near[i].size() + 1); for (int z = 0; z < HB_COUNT; z++) soft[i][(size_t)z] = mlerp(S[i][(size_t)z], a[(size_t)z] * k, m[i]); }, 64); }
}
void Dummy::weights(Vec3 p, f32* w) const {
    u32 t; Vec3 b; trunk.exact(p, 1e9f, &t, &b); for (int k = 0; k < 3; k++) { u32 v = cut[t * 3 + (size_t)k]; if (v >= part.size()) v = ring[mmin((size_t)(v - part.size()), ring.size() - 1)]; if (softAt[v] != ~0u) { for (int z = 0; z < HB_COUNT; z++) w[z] += soft[softAt[v]][(size_t)z] * b[k]; continue; } const Skin4& s = this->b.b->skin[v]; for (int n = 0; n < 4; n++) w[s.j[n]] += s.w[n] * b[k]; }
}
Pin Dummy::pin(Vec3 p) const { u32 t; Vec3 b; skin.exact(p, 1e9f, &t, &b); return {{tri[t * 3], tri[t * 3 + 1], tri[t * 3 + 2]}, {b.x, b.y, b.z}}; }

// ── 一個人 ──
static Grip gripOf(const std::string& n) {                                    // 手指彎幾度（從底模的手勢再彎多少）
    Grip g{}; f32 cu[5]; for (f32& x : cu) x = n == "open" ? 0.0f : n == "relaxed" ? 0.27f : 1.0f; if (n == "point") cu[0] = 0.8f, cu[1] = 0.02f;
    for (int f = 0; f < 5; f++) { f32 c = n == "relaxed" ? cu[f] * (1 + 0.18f * (f - 1)) : cu[f]; if (f) { g.a[f][0] = 58 * c; g.a[f][1] = 88 * c; g.a[f][2] = 48 * c; } }
    // 大拇指。握拳：指腹剛好壓在食指和中指的中間那節外面（在標準的手上解出來的，不會穿過手指）
    struct T { f32 op, tuck, a[3]; }; const T t = n == "open" ? T{0, 4, {0, 0, 0}} : n == "relaxed" ? T{12, 16, {4, 8, 12}} : n == "point" ? T{53, 13, {-19, 5, 80}} : T{68, -1, {-19, 0, 80}}; g.oppose = t.op; g.tuck = t.tuck; for (int i = 0; i < 3; i++) g.a[0][i] = t.a[i]; return g;
}
bool HumanShape::build(GenCtx& c, const Json& j, const std::string& where) {
    bool ok = me.build(c, j, where); if (me.p.empty()) return false; const Dummy& D = Dummy::get(); male = me.male; face.build(me, &D.face, D.b.jb[HB_HEAD]); { Rng q(me.seed * 977ull + 3); face.line = j.f("hairline", 0.35f * me.vary * mclamp(q.gauss(), -1.6f, 1.6f)) * 0.01f * me.k / me.hs; } { const std::string h = j.str("hairStyle", ""); face.swept = h == "ponytail" || h == "bun"; } toBind.build(D.t, me.p, D.tri, D.part);      // 沒寫髮際線：每個人高低差幾公釐
    for (int i = 0; i < 2; i++) { const Json& h = j["hands"][i ? "left" : "right"]; std::string g = h.str("grip", h.has("at") || h.has("near") ? "fist" : "relaxed"); if (g != "fist" && g != "open" && g != "relaxed" && g != "point") { c.error(where + (i ? ".hands.left.grip" : ".hands.right.grip"), "不認得「" + g + "」；可以用 fist、open、relaxed、point"); g = "relaxed"; ok = false; } hold[i] = g; grip[i] = gripOf(g); }
    return ok;
}
void HumanShape::wear(Mesh& m, bool pants, f32 hang) const {
    std::vector<f32> dy; if (hang > 0) { dy.resize(m.p.size()); for (size_t i = 0; i < dy.size(); i++) { dy[i] = mmin(0.0f, m.p[i].y - hang); m.p[i].y -= dy[i]; } }
    toBind.apply(m, [pants](Vec3 p) -> u32 { return !pants ? 255u & ~(u32)BP_HEAD : (u32)BP_TRUNK | (p.x > 0 ? BP_LEGR : BP_LEGL); });      // 褲子：兩條褲管各跟各的腿
    for (size_t i = 0; i < dy.size(); i++) if (dy[i] < 0) m.p[i].y += dy[i] * (m.p[i].y - HUMAN_SOLE) / (hang - HUMAN_SOLE);
}
const MeshField& HumanShape::own() const { std::call_once(own_->once, [this] { const Dummy& D = Dummy::get(); own_->f.build(D.neckless(me, me.tpose()), D.cut); own_->f.bake(); }); return own_->f; }

void Brow::build(const BodyShape& me) {
    Rng id(me.seed * 977ull + 5); auto own = [&](f32 a) { return a * me.vary * mclamp(id.gauss(), -1.8f, 1.8f); }; const f32 bi = own(0.0010f), ba = own(0.0012f), bo = own(0.0014f), bm = (bi + ba + bo) / 3, bt = expf(own(0.17f)), k = 1 + 0.45f * me.manly, dn = 0.0014f * me.manly;      // 每個人的眉形：眉頭、眉峰、眉尾的高低，和粗細；平均高度不變，才符合寫的 brow
    mid = {{0.0095f, 0.0135f + bi - bm - dn}, {0.0190f, 0.0168f + mlerp(bi, ba, 0.6f) - bm - dn}, {0.0300f, 0.0192f + ba - bm - dn}, {0.0390f, 0.0192f + ba - bm - dn}, {0.0465f, 0.0164f + mlerp(ba, bo, 0.6f) - bm - dn}, {0.0535f, 0.0110f + bo - bm - dn}}; th = {{0, 0.0052f * bt * k}, {0.3f, 0.0062f * bt * k}, {0.6f, 0.0050f * bt * k}, {0.85f, 0.0030f * bt * k}, {1, 0.0010f * k}}; hairs = 520 * bt; dense = 0.55f;
    const std::vector<f32> a = me.mix ? me.mix->arch() : std::vector<f32>(); if (a.size() < 17) return;                                           // 預設臉帶著自己的眉形和濃淡
    f32 area = 0; for (size_t i = 0; i < 6; i++) mid[i] = {a[i * 2], a[i * 2 + 1]}; for (size_t i = 0; i < 5; i++) { area += a[12 + i] * (i % 4 ? 0.25f : 0.125f); th[i].y = a[12 + i] * 1.15f; } dense = a.size() > 17 ? a[17] : 0.6f; hairs = area * (mid[5].x - mid[0].x) * 2.7e6f * (0.35f + 0.65f * dense);
}
f32 Brow::at(f32 x, f32 y) const {
    const f32 t = msat((x - mid.front().x) / mmax(1e-4f, mid.back().x - mid.front().x)); std::vector<Vec2> c = mid; for (auto& p : c) p.x = (p.x - mid.front().x) / mmax(1e-4f, mid.back().x - mid.front().x); const f32 h = mmax(0.0008f, lut(th, t) * 0.62f);
    return expf(-sq((y - lut(c, t)) / h)) * msmooth(mid.front().x - 0.004f, mid.front().x + 0.006f, x) * msmooth(mid.back().x + 0.004f, mid.back().x - 0.006f, x);
}

// 皮膚的顏色：在標準頭上決定，再照頂點搬到每個人臉上。底色之外都是「血色」和陰影，跟著膚色走
struct Tones { Vec3 skin, red, lips, blush, scalp, brow; f32 stubble, lid, rootIn = 0.015f; std::vector<Vec3> rim[2], low[2], wet[2], mouth; Brow arch; bool ownLips = false, ownBlush = false; };      // lid：上眼皮邊緣（睫毛根部）多深；rootIn：從髮際線往裡走多遠，頭皮才是頭髮的顏色；rim、low：上下睫毛長在哪一條線（標準臉上）；wet：下眼皮貼著眼球的那一條；mouth：兩片嘴唇合起來的線；brow、arch：眉毛的顏色和樣子
struct Glaze { f32 oil = 0.2f, lip = 0, wet = 0; };                             // 皮膚的光澤（見 material.glsl 的 mSkin）：油光、嘴唇、濕的
static f32 toLine(const std::vector<Vec3>& L, Vec3 p) { f32 e = 1e9f; for (const Vec3& r : L) e = mmin(e, len2(r - p)); return sqrtf(e); }
static Vec3 paintSkin(const Tones& T, const FaceShape& F, u8 mat, Vec3 p, bool head, f32 lip, f32 ear, Glaze* G, const Vec3* tint = nullptr) {      // tint：這張臉在這一點是膚色的幾倍（預設臉帶來的）；有的話血色、唇色都在裡面了
    if (mat == BodyBase::SOCK) { G->oil = 0.9f; G->wet = 0.9f; return Vec3(0.150f, 0.032f, 0.028f); } if (mat == BodyBase::GUMS) { G->oil = G->wet = 1; return Vec3(0.40f, 0.125f, 0.115f); } if (mat == BodyBase::TONGUE) { G->oil = 0.8f; G->wet = 0.6f; return Vec3(0.42f, 0.135f, 0.125f); }
    Vec3 col = T.skin * (1 + 0.05f * fbm(p * 22, 3, 3)); { f32 n = 0.35f * gnoise(p * 70, 5) + 0.25f * gnoise(p * 160, 6); col = col * (Vec3(1) + Vec3(0.07f, 0.10f, 0.10f) * n); } auto mix = [&](Vec3 to, f32 k) { col = lerp(col, to, msat(k)); };
    if (!head) { f32 a = fabsf(p.x); mix(T.blush, 0.20f * msmooth(0.790f, 0.815f, a) + 0.10f * gaussf(a - 0.4466f, 0.03f) * msmooth(0.02f, 0.04f, p.z)); G->oil = 0.12f; return col; }
    const Vec3 q = F.toQ(p); const f32 a = fabsf(q.x); auto ball = [&](Vec3 c, f32 r) { return expf(-len2(Vec3(a, q.y, q.z) - c) / (r * r)); }; auto blob = [&](Vec3 c, f32 r, f32 k, Vec3 to) { mix(to, k * ball(c, r)); };
    if (mat == BodyBase::SOCKET) { G->oil = 0.9f; G->wet = 1; return lerp(T.red * 0.35f, lerp(T.red * 0.90f, Vec3(0.52f, 0.20f, 0.18f), 0.55f), mmax(msmooth(0.0030f, -0.0030f, q.y), msmooth(0.0210f, 0.0180f, a) * 0.8f)); }      // 眼頭的粉紅肉球、下眼皮裡面：濕的；上眼皮裡面在陰影裡
    if (tint) { col = col * *tint; if (T.ownBlush) blob({0.0374f, -0.0469f, 0.0663f}, 0.020f, 0.34f, T.blush); }
    else {
        blob({0.0374f, -0.0469f, 0.0663f}, 0.020f, 0.34f, T.blush); blob({0, -0.0340f, 0.1160f}, 0.012f, 0.40f, T.blush); blob({0.0185f, -0.0022f, 0.0812f}, 0.007f, 0.25f, T.skin * Vec3(0.70f, 0.52f, 0.50f)); blob({0.0421f, -0.0035f, 0.0778f}, 0.007f, 0.25f, T.skin * Vec3(0.70f, 0.52f, 0.50f)); blob({0.0305f, -0.0125f, 0.0800f}, 0.011f, 0.20f, T.skin * Vec3(0.72f, 0.60f, 0.66f)); blob({0, -0.108f, 0.088f}, 0.016f, 0.16f, T.blush);      // 臉頰、鼻頭、眼角、眼下、下巴
        blob({0, 0.040f, 0.094f}, 0.034f, 0.20f, T.skin * Vec3(1.03f, 0.98f, 0.88f)); mix(T.red, 0.35f * ear);      // 額頭偏黃、耳朵偏紅
    }
    // 油光：額頭中間、鼻樑和鼻頭最亮，顴骨、下巴、人中其次，眼皮和臉頰下半邊最少
    const f32 fr = msmooth(0.03f, 0.06f, q.z); G->oil = 0.16f + fr * (0.42f * gaussf(a, 0.024f) * msmooth(0.004f, 0.026f, q.y) * msmooth(0.070f, 0.045f, q.y) + 0.36f * gaussf(a, 0.0065f) * msmooth(-0.040f, -0.020f, q.y) * msmooth(0.020f, 0.0f, q.y)) + 0.62f * ball({0, -0.0350f, 0.1160f}, 0.012f) + 0.26f * ball({0.013f, -0.0390f, 0.0980f}, 0.007f) + 0.30f * ball({0.0400f, -0.0230f, 0.0760f}, 0.015f) + 0.22f * ball({0, -0.1060f, 0.0900f}, 0.013f) + 0.16f * ball({0, -0.0560f, 0.1020f}, 0.008f);
    if (T.stubble > 0) { f32 d = msat((-0.0485f - q.y) / 0.010f) * msat((q.y + 0.142f) / 0.02f) * msat((q.z - 0.012f) / 0.03f) * (1 - lip); mix(T.skin * Vec3(0.42f, 0.44f, 0.50f), T.stubble * d); }
    if (q.z > 0.04f && a < 0.060f && fabsf(q.y - 0.016f) < 0.022f) mix(lerp(col, T.brow, 0.75f), 0.62f * T.arch.dense * T.arch.at(a, q.y));      // 眉毛底下有更細的毛，遠看是一片淡淡的底色：眉毛的邊才會慢慢淡掉
    if (q.z > 0.05f && a > 0.010f && a < 0.056f && fabsf(q.y) < 0.022f) {
        const int s = q.x > 0; const f32 up = toLine(T.rim[s], p), lo = toLine(T.low[s], p), in = toLine(T.wet[s], p), edge = msat(1 - in / mmax(1e-5f, lo)) * msmooth(0.0030f, 0.0016f, in);      // edge：下眼皮貼著眼球、有一點厚度的那一條，粉紅、濕的
        mix(T.skin * Vec3(0.92f, 0.62f, 0.60f), 0.55f * edge); G->wet = mmax(G->wet, 0.75f * edge); G->oil *= 1 - 0.5f * msmooth(0.006f, 0.002f, mmin(up, lo));
        mix(T.skin * Vec3(0.55f, 0.38f, 0.36f), 0.30f * expf(-sq(lo / 0.0010f))); mix(T.skin * Vec3(0.13f, 0.08f, 0.075f), T.lid * expf(-sq(up / 0.0014f)));      // 睫毛的根：下面淡、上面是一條深線
    }
    mix(T.lips * (1 + 0.10f * gnoise(Vec3(q.x * 900, q.y * 160, 0), 4)), (!tint || T.ownLips ? 0.85f : 0.45f) * msmooth(0.05f, 0.75f, lip));
    G->lip = msmooth(0.15f, 0.8f, lip); if (lip > 0) { const f32 e = toLine(T.mouth, p); mix(col * Vec3(0.50f, 0.38f, 0.38f), lip * (0.65f * msmooth(0.0024f, 0.0f, e) + 0.18f * msmooth(0.0060f, 0.0010f, e))); G->wet = mmax(G->wet, 0.35f * lip * msmooth(0.0040f, 0.0005f, e) * msmooth(0.022f, 0.012f, a)); }      // 兩片嘴唇合起來的地方深一點、濕一點
    mix(T.scalp, 0.985f * msmooth(T.rootIn * 0.2f - 0.004f, T.rootIn, F.inHair(q)) * msat(1 - 4 * ear)); return col;
}

// "hide": "head" 或 ["hand.R", "leg.L"]：那一塊不做（換成 parts 裡的零件）。寫到哪一節，哪一節以下都拿掉（neck 連頭一起，動物的頭用這個，領口裡才不會露出人的脖子）
static std::vector<u8> hidden(GenCtx& c, const Json& j, const Skeleton& sk, const std::string& where) {
    static const std::pair<const char*, int> K[] = {{"head", HB_HEAD}, {"neck", HB_NECK1}, {"arm.R", HB_ARMR}, {"arm.L", HB_ARML}, {"foreArm.R", HB_FOREARMR}, {"foreArm.L", HB_FOREARML}, {"hand.R", HB_HANDR}, {"hand.L", HB_HANDL}, {"leg.R", HB_LEGR}, {"leg.L", HB_LEGL}, {"shin.R", HB_SHINR}, {"shin.L", HB_SHINL}, {"foot.R", HB_FOOTR}, {"foot.L", HB_FOOTL}};
    std::vector<u8> h(sk.b.size(), 0); const Json& H = j["hide"]; if (H.isNull()) return h; H.markAll(); const std::vector<Json> L = H.isArr() ? H.a : std::vector<Json>{H};
    for (auto& e : L) { int r = -1; std::string all; for (auto& k : K) { if (e.isStr() && e.str() == k.first) r = k.second; all += std::string(all.empty() ? "" : "、") + k.first; } if (r < 0) { c.error(where + ".hide", "不認得「" + (e.isStr() ? e.str() : e.dump()) + "」；可以寫 " + all); continue; } for (size_t b = 0; b < h.size(); b++) for (int q = (int)b; q >= 0; q = sk.b[(size_t)q].parent) if (q == r) h[b] = 1; }
    return h;
}

bool buildHuman(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    { std::string e; if (!BodyBase::get(&e)) { c.error(where, e); return false; } }
    Model& M = B.m; HumanShape& S = B.shape; S.build(c, j, where); if (S.me.p.empty()) return false; const Dummy& D = Dummy::get(); const BodyBase& BB = *S.me.b; const BodyShape& me = S.me; me.skeleton(M.skel); const FaceShape& F = S.face; const f32 G = HUMAN_SOLE;
    u32 skin = c.slot(M, j.str("skin", "skin"), where), eyeM = j.has("eyeColor") || (me.mix && me.mix->given && !j.has("eyes")) ? c.slot(M, "eye", j.color("eyeColor", me.mix ? me.mix->tone(&FaceData::iris, Vec3(0.1f)) : Vec3(0.1f)), where) : c.slot(M, j.str("eyes", "eye"), where), toothM = c.slot(M, "teeth", where);
    const bool set = me.mix && me.mix->given; Tones T; T.skin = j.color("skinTone", set ? me.mix->tone(&FaceData::skin, srgb(0xcf9d7f)) : srgb(0xcf9d7f)); T.ownLips = j.has("lips"); T.ownBlush = j.has("blush"); T.red = T.skin * Vec3(1.02f, 0.62f, 0.58f); T.blush = j.color("blush", T.red); { const Vec3 l = T.skin * lerp(Vec3(0.74f, 0.34f, 0.37f), Vec3(0.82f, 0.54f, 0.54f), S.male); T.lips = j.color("lips", set ? me.mix->tone(&FaceData::lips, l) : l); } T.lid = me.young ? 0.55f : mlerp(0.85f, 0.60f, S.male); T.arch.build(me); T.brow = j.color("browColor", j.has("hairColor") ? j.color("hairColor", Vec3(0.05f)) * 0.5f : set ? me.mix->tone(&FaceData::brow, Vec3(0.03f)) * 0.6f : Vec3(0.05f, 0.032f, 0.022f)); for (int s = 0; s < 2; s++) { auto line = [&](const char* n, std::vector<Vec3>& o) { const std::vector<u32>& L = BB.lines.at(std::string(n) + (s ? ".R" : ".L")); for (size_t i = 0; i + 1 < L.size(); i++) for (int k = 0; k < 4; k++) o.push_back(lerp(D.t[L[i]], D.t[L[i + 1]], k * 0.25f)); }; line("lashUp", T.rim[s]); line("lashLow", T.low[s]); line("lidLow", T.wet[s]); } for (auto n : {"lipInUp", "lipInLow"}) { const std::vector<u32>& L = BB.lines.at(n); for (size_t i = 0; i + 1 < L.size(); i++) for (int k = 0; k < 4; k++) T.mouth.push_back(lerp(D.t[L[i]], D.t[L[i + 1]], k * 0.25f)); } { const auto it = c.materials.find(j.str("hair", "hair")); T.scalp = j.color("hairColor", it == c.materials.end() ? srgb(0x3a261a) : it->second.base) * 0.7f; if (j.str("hairStyle", me.boy ? "short" : "long") == "long") T.rootIn = 0.007f; } T.stubble = j.f("beard", 0) > 0 ? 0.40f : 0.16f * me.manly;
    const bool general = j.has("wear") || !j.boolean("dress", false), shawl = j.boolean("shawl", true) && !general;      // general：一般衣著（不是那一套洋裝）
    if (general) planWear(c, j, B, where);
    // 被衣服蓋住的皮膚不做，免得從衣服裡冒出來。長裙底下的腿留到膝蓋上面：走路時裙襬掀起來、從開衩看進去都看得到小腿，切在小腿上會露出一條直邊
    std::vector<u8> hid(D.t.size(), 0); parallelFor(hid.size(), [&](size_t i) {
        if (D.part[i] == BP_HEAD) return; const Vec3 p = D.t[i]; if (general) { hid[i] = wearCovers(B, p); return; } const f32 a = fabsf(p.x), y = p.y - G;
        hid[i] = !(a > 0.42f || p.y < 0.62f || (p.y > 1.335f && a <= (shawl ? 0.134f : 0.150f) && !(a > lut(wrapEdge(), y) + 0.015f && (p.z < 0.02f || a > 0.101f)) && !(p.z >= 0.02f && y < 1.412f))); }, 256);
    { const std::vector<u8> h = hidden(c, j, M.skel, where); B.noHead = h[HB_HEAD]; B.shod |= h[HB_FOOTL] || h[HB_FOOTR]; if (std::count(h.begin(), h.end(), 1)) for (size_t i = 0; i < hid.size(); i++) { f32 w = 0; for (int e = 0; e < 4; e++) if (h[BB.skin[i].j[e]]) w += BB.skin[i].w[e]; if (w > 0.5f) hid[i] = 1; } }
    std::vector<u32> q, qf; std::vector<u8> qm; for (size_t f = 0; f + 3 < BB.quads.size(); f += 4) { const u32* v = &BB.quads[f]; const u8 m = BB.mat[v[0]]; if (m == BodyBase::WHITE || m == BodyBase::IRIS || m == BodyBase::PUPIL || (hid[v[0]] && hid[v[1]] && hid[v[2]] && hid[v[3]])) continue; q.insert(q.end(), v, v + 4); qm.push_back(m); qf.push_back((u32)(f / 4)); }
    Subdiv& sd = B.fine; sd.build(q); const size_t N = sd.size(); B.fineOf.assign(D.t.size(), ~0u); for (size_t i = 0; i < sd.old.size(); i++) B.fineOf[sd.old[i]] = (u32)i;
    std::vector<u8> mt(N, 0); for (size_t i = 0; i < sd.quads.size(); i++) mt[sd.quads[i]] = qm[i / 16]; for (size_t i = 0; i < sd.old.size(); i++) mt[i] = BB.mat[sd.old[i]];
    Mesh m; m.p.resize(N); m.n.assign(N, Vec3(0, 1, 0)); m.uv.resize(N); m.c.resize(N); m.aux.resize(N); m.skin.resize(N); sd.apply(me.p.data(), m.p.data()); for (size_t f = 0; f + 3 < sd.quads.size(); f += 4) m.quad(sd.quads[f], sd.quads[f + 1], sd.quads[f + 2], sd.quads[f + 3]); m.smoothNormals();
    // 預設臉帶來的顏色（膚色的幾倍）和細紋（沿法線的起伏）
    std::vector<Vec3> tint; if (me.mix && me.mix->on()) { const std::vector<Vec3> t0 = me.mix->tint(); const std::vector<f32> c0 = me.mix->crease(); std::vector<u32> at; if (!t0.empty() || !c0.empty()) at = HeadFine::get().match(sd, qf); if (!t0.empty()) { tint.assign(N, Vec3(-1)); for (size_t i = 0; i < N; i++) if (at[i] != ~0u) tint[i] = t0[at[i]]; } if (!c0.empty()) { const f32 k = F.k * (0.2086f / 0.2159f); for (size_t i = 0; i < N; i++) if (at[i] != ~0u) m.p[i] += m.n[i] * (c0[at[i]] * k); m.smoothNormals(); } }
    std::vector<Vec3> st(N); sd.apply(D.t.data(), st.data()); auto full = [&](std::initializer_list<const char*> ns) { std::vector<f32> v(D.t.size(), 0), r(N); for (auto n : ns) { auto& a = BB.maskOf(n); for (size_t h = 0; h < a.size(); h++) v[BB.head[h]] = mmin(1.0f, v[BB.head[h]] + a[h]); } sd.apply(v.data(), r.data()); return r; }; const std::vector<f32> lip = full({"lipUp", "lipLow"}), ear = full({"ears"}); FaceShape DF = D.face; DF.swept = F.swept; DF.line = F.line;
    std::vector<Vec3> lidUp[2]; for (int s = 0; s < 2; s++) { const std::vector<u32>& L = BB.lines.at(s ? "lidUp.R" : "lidUp.L"); for (size_t i = 0; i + 1 < L.size(); i++) for (int k = 0; k < 4; k++) lidUp[s].push_back(lerp(me.p[L[i]], me.p[L[i + 1]], k * 0.25f)); }
    parallelFor(N, [&](size_t i) {
        f32 w[HB_COUNT] = {}, hw = 0; for (u32 e = sd.off[i]; e < sd.off[i + 1]; e++) { const Skin4& s = BB.skin[sd.id[e]]; for (int n = 0; n < 4; n++) w[s.j[n]] += s.w[n] * sd.w[e]; } for (int b = HB_NECK2; b <= HB_EYER; b++) hw += w[b]; m.skin[i] = topWeights(w, HB_COUNT);
        if (mt[i] == BodyBase::CORNEA) {                                      // 眼球：uv.x＝離瞳孔中心的角度（虹膜照真人的大小），uv.y＝繞一圈（接縫在正上方，藏在眼瞼後面）
            const Vec3 e = me.jb[m.p[i].x > 0 ? HB_EYER : HB_EYEL], v = m.p[i] - e; const f32 r = len(v); m.uv[i] = {acosf(mclamp(-v.z / r, -1.0f, 1.0f)) * 1.22f, atan2f(v.x, -v.y) / TAU + 0.5f}; const f32 up = toLine(lidUp[m.p[i].x > 0], m.p[i]), shade = msmooth(0.0062f, 0.0016f, up / (F.k * F.hs)); m.c[i] = packRgba(lerp(Vec3(0.80f, 0.79f, 0.78f), Vec3(0.66f, 0.40f, 0.36f), 0.75f * msmooth(0.62f, 0.98f, fabsf(v.x) / r))); m.aux[i] = packAux(eyeM, shade); return; }      // 顏色：眼白往眼角變粉紅；shade：上眼皮和睫毛投下來的影子
        m.uv[i] = {m.p[i].x, m.p[i].y}; if (mt[i] == BodyBase::TEETH) { m.c[i] = packRgba(Vec3(1)); m.aux[i] = packAux(toothM); return; }
        Glaze g; Vec3 col = paintSkin(T, DF, mt[i], st[i], hw > 0.35f, msat(lip[i]), msat(ear[i]), &g, tint.empty() || tint[i].x < 0 ? nullptr : &tint[i]); m.c[i] = packRgba(col); m.aux[i] = packAux(skin, msat(g.oil), msat(g.lip), msat(g.wet));
    }, 256);
    { std::map<u32, u32> dup; for (size_t t = 0; t < m.idx.size(); t += 3) { if (mt[m.idx[t]] != BodyBase::CORNEA) continue; f32 hi = 0, lo = 1; for (int e = 0; e < 3; e++) { f32 v = m.uv[m.idx[t + (size_t)e]].y; hi = mmax(hi, v); lo = mmin(lo, v); } if (hi - lo < 0.5f) continue;      // 接縫兩側的頂點分開
        for (int e = 0; e < 3; e++) { u32& i = m.idx[t + (size_t)e]; if (i >= N || m.uv[i].y > 0.5f) continue; auto it = dup.find(i); if (it == dup.end()) { u32 k = m.vert(m.p[i], m.n[i], Vec2(m.uv[i].x, m.uv[i].y + 1), m.c[i], m.aux[i]); m.skin.push_back(m.skin[i]); it = dup.emplace(i, k).first; } i = it->second; } } }
    M.mesh.append(m);
    // 標記點（T 字座標）
    const auto& J = me.jt; const f32 hs = dist(J[HB_HANDR], J[HB_MIDR]) / dist(D.b.jt[HB_HANDR], D.b.jt[HB_MIDR]); auto mk = [&](const char* n, int b, Vec3 p) { M.marks[n] = {b, p}; };
    mk("head", HB_HEAD, F.toP(Vec3(0, 0, 0.04f) * F.k)); mk("face", HB_HEAD, F.toP(Vec3(0, -0.02f, 0.09f) * F.k)); mk("neck", HB_NECK1, J[HB_NECK1]); mk("chest", HB_CHEST, me.point("chest")); mk("waist", HB_SPINE1, Vec3(0, J[HB_SPINE1].y + 0.03f, 0)); mk("hips", HB_HIPS, Vec3(0, J[HB_HIPS].y - 0.07f, 0));
    for (int s = 0; s < 2; s++) {
        const int H = s ? HB_HANDL : HB_HANDR, E = s ? HB_EYEL : HB_EYER, A = s ? HB_FOOTL : HB_FOOTR; const int f0 = s ? HB_FINGERL : HB_FINGERR; mk(s ? "eye.L" : "eye.R", HB_HEAD, J[E] + Vec3(0, 0, -0.0145f * F.k * F.hs));
        // 握拳時中間那個洞：掌心前面 2.6 公分、從指根往手腕退 2 公分；兩端在食指和小指外側
        const Vec3 lon = norm(J[f0 + 6] - J[H]), pal = norm(cross(rot(me.c[H], BB.flex[f0 + 6]), lon)), hole = (J[f0 + 6] + J[f0 + 9]) * 0.5f + (pal * 0.026f - lon * 0.020f) * hs, half = norm(J[f0 + 12] - J[f0 + 3]) * (0.043f * hs);
        mk(s ? "hand.L" : "hand.R", H, hole); mk(s ? "thumb.L" : "thumb.R", H, hole - half); mk(s ? "pinky.L" : "pinky.R", H, hole + half); mk(s ? "foot.L" : "foot.R", A, Vec3(J[A].x, 0.04f, J[A].z - 0.06f));      // 拳頭的中心與兩端（握的東西從這裡穿過）
    }
    if (general) buildWear(c, j, B, where);
    if (j.boolean("sandals", !general)) { B.shod = true;                      // 涼鞋
        u32 lea = c.slot(M, j.str("sandalMat", "leather"), where); const Vec3 A = D.b.jt[HB_FOOTR];
        for (int s = 0; s < 2; s++) {
            f32 g = s ? -1.0f : 1.0f, X = A.x; auto P = [&](f32 x, f32 y, f32 f) { return Vec3(g * (X + x), y, -f); };
            auto sole = [&](Vec3 p) { Vec2 q2(g * p.x - X, -p.z); auto cap = [&](Vec2 a, Vec2 b, f32 ra, f32 rb) { Vec2 d = b - a; f32 t = msat(dot(q2 - a, d) / dot(d, d)); return len(q2 - a - d * t) - mlerp(ra, rb, t); }; f32 d = sd::smin(cap({0.000f, -0.040f}, {0.004f, 0.050f}, 0.0335f, 0.0330f), cap({0.003f, 0.080f}, {-0.004f, 0.140f}, 0.0465f, 0.0385f), 0.05f); d = sd::smax(d, fabsf(p.y - 0.0062f) - 0.0062f, 0.003f); return d; };
            Box3 b; b.add(P(-0.07f, -0.002f, -0.09f)); b.add(P(0.07f, 0.016f, 0.20f)); SdfOpt so; so.h = 0.0030f; so.lip = 1.3f; Mesh m2 = meshSdf(sole, b, so); m2.setMat(lea); m2.setColor(Vec3(0.95f, 0.85f, 0.75f)); setWeights(m2, HB_COUNT, [&](Vec3 p, f32* w) { f32 k = msmooth(0.085f, 0.125f, -p.z); w[s ? HB_FOOTL : HB_FOOTR] = 1 - k; w[s ? HB_TOEL : HB_TOER] = k; }); S.wear(m2); M.mesh.append(m2);
            SdfFn fs = [&](Vec3 p) { return S.trunk(p); }; StrapOpt z; z.width = 0.0125f; z.thick = 0.0026f; z.off = 0.0008f; z.mat = lea; z.step = 0.006f; z.color = Vec3(1.25f, 1.1f, 1.0f);
            auto add2 = [&](std::vector<Vec3> p, f32 w, bool cl = false) { z.width = w; z.closed = cl; Mesh q2 = strap(fs, p, z); setWeights(q2, HB_COUNT, [&](Vec3 x, f32* ww) { S.weights(x, ww); }); S.wear(q2); M.mesh.append(q2); };
            add2({P(-0.045f, 0.012f, 0.108f), P(-0.034f, 0.045f, 0.112f), P(0.000f, 0.060f, 0.112f), P(0.036f, 0.040f, 0.100f), P(0.050f, 0.012f, 0.090f)}, 0.0170f);
            add2({P(-0.043f, 0.012f, 0.085f), P(-0.028f, 0.050f, 0.075f), P(0.006f, 0.075f, 0.050f), P(0.034f, 0.070f, 0.018f), P(0.045f, 0.060f, -0.015f)}, 0.0130f); add2({P(0.050f, 0.012f, 0.070f), P(0.034f, 0.045f, 0.068f), P(0.000f, 0.072f, 0.050f), P(-0.028f, 0.075f, 0.022f), P(-0.040f, 0.062f, -0.012f)}, 0.0130f);
            add2({P(-0.036f, 0.012f, 0.030f), P(-0.036f, 0.060f, 0.025f), P(-0.006f, 0.096f, 0.032f), P(0.028f, 0.096f, 0.006f), P(0.036f, 0.092f, -0.030f)}, 0.0120f); add2({P(0.038f, 0.012f, 0.022f), P(0.036f, 0.060f, 0.022f), P(0.004f, 0.098f, 0.032f), P(-0.028f, 0.098f, 0.008f), P(-0.034f, 0.094f, -0.030f)}, 0.0120f);
            for (f32 y : {0.112f, 0.150f}) { std::vector<Vec3> r; for (int i = 0; i < 12; i++) { f32 a = TAU * i / 12; r.push_back(P(sinf(a) * 0.05f, y + 0.006f * cosf(a), cosf(a) * 0.05f - 0.016f)); } add2(r, 0.0140f, true); }
            add2({P(-0.030f, 0.012f, -0.040f), P(-0.032f, 0.055f, -0.046f), P(-0.018f, 0.100f, -0.058f)}, 0.0130f); add2({P(0.030f, 0.012f, -0.040f), P(0.032f, 0.055f, -0.046f), P(0.018f, 0.100f, -0.058f)}, 0.0130f);
        }
    }
    return c.errors.empty();
}
namespace {
void genHumanStatic(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    HumanBuild b; if (!buildHuman(c, j, b, where)) return; if (b.wear.empty()) buildDress(c, j, b, where); const bool hairdo = j.boolean("hairdo", true); if (hairdo) buildHairdo(c, j, b, where);
    Pose p; for (auto& q : b.m.skel.b) p.w.push_back(Xf(q.at)); b.shape.me.twist(p); std::vector<Mat34> bm; b.shape.me.bones(p, bm); FaceTrack ft; if (!ft.load(c, j, where)) return; FaceState fs; ft.at(0, fs, false); FaceRig face; face.init(b); face.pose(b, fs); for (int e : {HB_EYEL, HB_EYER}) p.w[(size_t)e].q = qy(fs.gx) * qx(fs.gy); b.shape.me.bones(p, bm); for (auto& g : b.beard) { const Vec3 d = face.moved(b, g.second); for (int k = 0; k < b.hair.pts; k++) b.hair.rest[g.first * (size_t)b.hair.pts + (size_t)k] += d; }
    { std::vector<Vec3> P(b.m.mesh.p.size()); std::vector<Renderer::DynMap::A> a(P.size()); skinMesh(b.m, bm, {P.data(), a.data()}, face.p, face.n, face.uv); b.m.mesh.p = P; auto sn = [](u32 v) { return octDec(Vec2((i16)(v & 65535) / 32767.0f, (i16)(v >> 16) / 32767.0f)); }; for (size_t i = 0; i < a.size(); i++) b.m.mesh.n[i] = sn(a[i].n); }
    if (hairdo && !b.hair.strands.empty()) { Mesh h = hairMesh(b.hair); std::vector<Renderer::DynMap::A> a(h.p.size()); std::vector<Vec3> P(h.p.size()); writeHair(b.hair, b.hair.rest, b.m.skel, p, {P.data(), a.data()}); auto sn = [](u32 v) { return octDec(Vec2((i16)(v & 65535) / 32767.0f, (i16)(v >> 16) / 32767.0f)); }; h.p = P; for (size_t i = 0; i < a.size(); i++) h.n[i] = sn(a[i].n); for (size_t i = 0; i < a.size(); i++) { size_t k = i & ~(size_t)1, V = (size_t)(b.hair.segs + 1) * 2, s0 = i / V * V, u = mmin(k + 2, s0 + V - 2), l = k >= s0 + 2 ? k - 2 : s0; h.uv[i] = octEnc(norm(P[u] - P[l])); } b.m.mesh.append(h); }
    out = std::move(b.m); out.mesh.skin.clear();
}
GenReg r1("humanStatic", genHumanStatic, "T 字姿勢的人（檢查造形用；會走的在 actors 裡寫 make: human）");
}
}  // namespace i2m
