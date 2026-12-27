// 什麼都能組的通用造形。同一套零件寫法，兩種做法：
//   shape  每個零件直接做成網格：稜角清楚、很輕。桌椅、車、招牌和上面的字、樓房、燈…
//   sculpt 零件是距離場，可以互相融合（blend）、挖洞（op: cut）、加起伏（noise）。陶器、動物、雕像、石頭…
// 零件的位置都是模型座標（公尺，Y 上，-Z 是前面），at 是零件的中心。
#include "../live/reduce.h"
#include "model.h"
#include "text.h"

namespace i2m {
namespace {

f32 polySd(const std::vector<Vec2>& v, Vec2 p) {                              // 多邊形的有號距離
    f32 d = dot(p - v[0], p - v[0]), s = 1;
    for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        Vec2 e = v[j] - v[i], w = p - v[i], b = w - e * msat(dot(w, e) / mmax(1e-12f, dot(e, e))); d = mmin(d, dot(b, b));
        bool c0 = p.y >= v[i].y, c1 = p.y < v[j].y, c2 = e.x * w.y > e.y * w.x; if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) s = -s;
    }
    return s * sqrtf(d);
}
enum PrimKind { P_BOX, P_ELL, P_CYL, P_CONE, P_CAP, P_TUBE, P_TORUS, P_LATHE, P_EXTRUDE, P_SHEET };
struct Prim {
    PrimKind k = P_BOX; Vec3 a{1, 1, 1}, b; f32 r0 = 0.1f, r1 = 0.1f, round = 0; std::vector<Vec2> poly; std::shared_ptr<const std::vector<Region>> area; int soft = 3; u32 fine = 0; std::vector<Vec3> path; std::vector<f32> rad; int sides = 32;
    Mat34 xf, inv; f32 sc = 1;                                                // sc：最小的縮放（距離要乘回來）
    int op = 0; f32 blend = 0, amp = 0, size = 0.1f; int oct = 3; u32 mat = 0; Vec3 col{1, 1, 1}; bool hasCol = false, hasMat = false; u32 seed = 1;

    f32 local(Vec3 p) const {
        switch (k) {
            case P_BOX: return sd::box(p, a * 0.5f, round);
            case P_ELL: return sd::ell(p, a);
            case P_CYL: return sd::cyl(p, a.x, a.y * 0.5f, round);
            case P_CONE: {                                                    // 圓台：截面是梯形
                Vec2 q(sqrtf(p.x * p.x + p.z * p.z), p.y); return polySd({{-r0, -a.y * 0.5f}, {r0, -a.y * 0.5f}, {r1, a.y * 0.5f}, {-r1, a.y * 0.5f}}, q); }
            case P_CAP: return sd::cone(p, a, b, r0, r1);
            case P_TUBE: { f32 d = 1e9f; for (size_t i = 0; i + 1 < path.size(); i++) d = mmin(d, sd::cone(p, path[i], path[i + 1], rad[i], rad[i + 1])); return d; }
            case P_TORUS: return sd::torus(p, r0, r1);
            case P_LATHE: return polySd(poly, Vec2(sqrtf(p.x * p.x + p.z * p.z), p.y));
            case P_EXTRUDE: { f32 d = 1e9f; for (auto& r : *area) d = r.sd(Vec2(p.x, p.y), d); d += round; const f32 z = fabsf(p.z) - a.z * 0.5f + round; return mmin(mmax(d, z), 0.0f) + len(Vec2(mmax(d, 0.0f), mmax(z, 0.0f))) - round; }
            default: return sd::box(p, Vec3(a.x, 0.004f, a.z) * 0.5f, 0.001f);
        }
    }
    // 木紋：長邊的方向、次長邊繞著它的角度（0–1 代表 0–180 度）。和 material.glsl 的 mWood 是一對
    void grain(Vec2& uv, f32& an) const {
        Vec3 e = localBox().size(), s(len(xf.col(0)), len(xf.col(1)), len(xf.col(2))), T, B; e = e * s;
        if (k == P_CAP || k == P_TUBE) { T = xf.dir(k == P_CAP ? b - a : path.back() - path.front()); if (len2(T) < 1e-12f) T = xf.col(0); T = norm(T); int m = 0; for (int i = 1; i < 3; i++) if (fabsf(T[i]) < fabsf(T[m])) m = i; Vec3 q; q[m] = 1; B = q; }
        else { int i = e.y > e.x * 1.001f && e.y > e.z * 1.001f ? 1 : e.z > e.x * 1.001f ? 2 : 0, j = (i + 1) % 3, l = (i + 2) % 3; if (e[l] > e[j] * 1.001f) j = l; T = norm(xf.col(i)); B = xf.col(j); }
        B = norm(B - T * dot(B, T)); uv = octEnc(T); Vec3 b1 = norm(cross(Vec3(0.39f, 0.57f, 0.723f), T)), b2 = cross(T, b1); an = atan2f(dot(B, b2), dot(B, b1)) / PI; if (an < 0) an += 1; if (an >= 1) an -= 1;
    }
    f32 dist(Vec3 p) const { f32 d = local(inv.pt(p)) * sc; if (amp > 0) d += amp * fbm(p / size, oct, seed + 40); return d; }
    Box3 localBox() const {
        Box3 q; auto pt = [&](Vec3 c, f32 r) { q.add(c - Vec3(r)); q.add(c + Vec3(r)); };
        switch (k) {
            case P_BOX: q.add(a * -0.5f); q.add(a * 0.5f); break;
            case P_ELL: q.add(-a); q.add(a); break;
            case P_CYL: q.add(Vec3(-a.x, -a.y * 0.5f, -a.x)); q.add(Vec3(a.x, a.y * 0.5f, a.x)); break;
            case P_CONE: { f32 r = mmax(r0, r1); q.add(Vec3(-r, -a.y * 0.5f, -r)); q.add(Vec3(r, a.y * 0.5f, r)); break; }
            case P_CAP: pt(a, r0); pt(b, r1); break;
            case P_TUBE: for (size_t i = 0; i < path.size(); i++) pt(path[i], rad[i]); break;
            case P_TORUS: q.add(Vec3(-r0 - r1, -r1, -r0 - r1)); q.add(Vec3(r0 + r1, r1, r0 + r1)); break;
            case P_LATHE: for (auto& v : poly) { q.add(Vec3(-v.x, v.y, -v.x)); q.add(Vec3(v.x, v.y, v.x)); } break;
            case P_EXTRUDE: for (auto& r : *area) { q.add(Vec3(r.lo.x, r.lo.y, -a.z * 0.5f)); q.add(Vec3(r.hi.x, r.hi.y, a.z * 0.5f)); } break;
            default: q.add(Vec3(-a.x * 0.5f, -0.002f, -a.z * 0.5f)); q.add(Vec3(a.x * 0.5f, 0.002f, a.z * 0.5f)); break;
        }
        return q;
    }
    Box3 box() const { Box3 l = localBox(), w; for (int i = 0; i < 8; i++) w.add(xf.pt(Vec3(i & 1 ? l.hi.x : l.lo.x, i & 2 ? l.hi.y : l.lo.y, i & 4 ? l.hi.z : l.lo.z))); return w; }
    Mesh mesh() const {
        Mesh m;
        switch (k) {
            case P_BOX: {
                f32 r = mmin(round, mmin(a.x, mmin(a.y, a.z)) * 0.4999f); Vec3 h = a * 0.5f; if (r <= 1e-5f) { m = mkBox(a); break; }
                const int B = r > 0.02f ? 5 : 3; std::vector<f32> t; auto cut = [&](f32 e) { std::vector<f32> q; for (int i = 0; i <= B; i++) q.push_back(-e + r * i / B); for (int i = B; i >= 0; i--) q.push_back(e - r * i / B); return q; };
                for (int ax = 0; ax < 3; ax++) for (int s = 0; s < 2; s++) {      // 六個面各一張網格，超出圓角中心的部分收到圓角上
                    int u = (ax + 1) % 3, v = (ax + 2) % 3; auto cu = cut(h[u]), cv = cut(h[v]); u32 b0 = (u32)m.p.size(); int n = (int)cu.size(), nv = (int)cv.size(); (void)t;
                    for (int j = 0; j < nv; j++) for (int i = 0; i < n; i++) { Vec3 q; q[ax] = s ? h[ax] : -h[ax]; q[u] = cu[(size_t)i]; q[v] = cv[(size_t)j]; Vec3 in = vmax(vmin(q, h - Vec3(r)), Vec3(r) - h), nn = norm(q - in); m.vert(in + nn * r, nn, Vec2(q[u], q[v])); }
                    for (int j = 0; j + 1 < nv; j++) for (int i = 0; i + 1 < n; i++) { u32 q = b0 + (u32)(j * n + i), w = (u32)n; if (s) m.quad(q, q + 1, q + w + 1, q + w); else m.quad(q, q + w, q + w + 1, q + 1); }
                }
                break; }
            case P_ELL: m = mkEllipsoid(a, mmax(sides, 12), mmax(sides / 2, 8)); break;
            case P_CYL: case P_CONE: {
                f32 ra = k == P_CYL ? a.x : r0, rb = k == P_CYL ? a.x : r1, h = a.y * 0.5f, e = mmin(round, mmin(mmax(mmax(ra, rb) * 0.45f, 1e-4f), h * 0.45f)); std::vector<Vec2> p; const int B = 3; p.push_back({0, -h});
                if (ra > 1e-5f) { if (e > 1e-5f && ra > e) { for (int i = 0; i <= B; i++) { f32 t = PI * 0.5f * i / B; p.push_back({ra - e + e * sinf(t), -h + e - e * cosf(t)}); } } else p.push_back({ra, -h}); }
                if (rb > 1e-5f) { if (e > 1e-5f && rb > e) { for (int i = 0; i <= B; i++) { f32 t = PI * 0.5f * i / B; p.push_back({rb - e + e * cosf(t), h - e + e * sinf(t)}); } } else p.push_back({rb, h}); }
                p.push_back({0, h}); m = mkLathe(p, sides); m.flatShade(38); break; }
            case P_CAP: { std::vector<Vec3> q; std::vector<f32> r; Vec3 d = norm(b - a); const int B = 5; for (int i = 0; i <= B; i++) { f32 t = PI * 0.5f * i / B; q.push_back(a - d * (r0 * cosf(t))); r.push_back(mmax(1e-4f, r0 * sinf(t))); } for (int i = B; i >= 0; i--) { f32 t = PI * 0.5f * i / B; q.push_back(b + d * (r1 * cosf(t))); r.push_back(mmax(1e-4f, r1 * sinf(t))); } m = mkTube(q, r, mmax(8, sides / 2)); break; }
            case P_TUBE: m = mkTube(path, rad, mmax(6, sides / 2)); break;
            case P_TORUS: { std::vector<Vec2> s; int n = mmax(8, sides / 2); for (int i = 0; i <= n; i++) { f32 t = TAU * i / n; s.push_back({r0 + r1 * cosf(t), r1 * sinf(t)}); } m = mkLathe(s, sides * 2); m.weld(1e-5f); break; }
            case P_LATHE: m = mkLathe(poly, sides); m.flatShade(38); break;
            case P_EXTRUDE: for (auto& r : *area) m.append(mkPrism(r, -a.z * 0.5f, a.z * 0.5f, round, soft)); break;
            default: { int nx = mclamp((int)(a.x / 0.1f), 1, 200), nz = mclamp((int)(a.z / 0.1f), 1, 200); m = mkGrid(a.x, a.z, nx, nz); break; }
        }
        return m;
    }
};
Vec3 v3(const Json& j, Vec3 d) { return j.isNum() ? Vec3(j.f()) : j.vec3(d); }
Mat34 place(const Json& j) { Vec3 t = j["at"].vec3(Vec3()), r = j["turn"].isNum() ? Vec3(0, j["turn"].f(), 0) : j["turn"].vec3(Vec3()), s = j["scale"].isNum() ? Vec3(j["scale"].f(1)) : j["scale"].vec3(Vec3(1)); return mtrs(t, qy(r.y * DEG) * qx(r.x * DEG) * qz(r.z * DEG), s); }

// 把折線順成曲線（Catmull–Rom，經過每個點）。旋轉體輪廓的頭尾和貼在軸上的點不動
std::vector<Vec2> soften(const std::vector<Vec2>& q, bool closed) {
    const int n = (int)q.size(), K = 6; if (n < 3) return q; std::vector<Vec2> o; auto at = [&](int i) { return q[(size_t)(closed ? (i % n + n) % n : mclamp(i, 0, n - 1))]; };
    for (int i = 0; i < (closed ? n : n - 1); i++) { Vec2 a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2); bool flat = !closed && (fabsf(b.x) < 1e-5f || fabsf(c.x) < 1e-5f); if (flat) { o.push_back(b); continue; }
        if (!closed && fabsf(a.x) < 1e-5f) a = b; if (!closed && fabsf(d.x) < 1e-5f) d = c;
        for (int k = 0; k < K; k++) { f32 t = (f32)k / K, t2 = t * t, t3 = t2 * t; Vec2 v = (b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * t2 + (b * 3.0f - a - c * 3.0f + d) * t3) * 0.5f; if (!closed) v.x = mmax(v.x, 0.0f); o.push_back(v); } }
    if (!closed) o.push_back(q.back()); return o;
}
bool readParts(GenCtx& c, const Json& def, Model& M, std::vector<Prim>& out, const std::string& where) {
    const std::string dm = def.str("material", "paint"); const bool dc = def.has("color"); const Vec3 dcol = def.color("color", Vec3(1)); const size_t bad = c.errors.size();
    if (!def["parts"].isArr() || !def["parts"].size()) { c.error(where + ".parts", "要列出零件，例如 [{ \"box\": [1, 0.5, 0.4], \"at\": [0, 0.25, 0] }]"); return false; }
    static const char* KEYS[] = {"box", "ball", "ellipsoid", "cylinder", "cone", "capsule", "tube", "torus", "lathe", "extrude", "sheet", "text"};
    for (size_t i = 0; i < def["parts"].size(); i++) {
        const Json& j = def["parts"][i]; std::string w = where + strf(".parts[%zu]", i); Prim p; std::string key; for (auto q : KEYS) if (j.has(q)) { if (!key.empty()) c.error(w, "一個零件只能有一種形狀（" + key + "、" + q + "）"); key = q; }
        if (key.empty()) { c.error(w, "少了形狀：box、ball、ellipsoid、cylinder、cone、capsule、tube、torus、lathe、extrude、sheet、text 擇一"); continue; }
        const Json& g = j[key]; p.sides = mclamp(j.i("sides", 32), 3, 256); f32 back = 0; const bool smooth = key == "extrude" && j.boolean("smooth", false);
        auto pts = [&](std::vector<Vec3>& o) { for (auto& q : g.a) o.push_back(q.vec3()); g.markAll(); };
        if (key == "box") { p.k = P_BOX; p.a = v3(g, Vec3(1)); f32 s = mmin(p.a.x, mmin(p.a.y, p.a.z)); p.round = j.f("round", mmin(0.012f, s * 0.08f)); }
        else if (key == "ball") { p.k = P_ELL; p.a = Vec3(g.f(0.5f)); }
        else if (key == "ellipsoid") { p.k = P_ELL; p.a = g.vec3(Vec3(0.5f)); }
        else if (key == "cylinder") { p.k = P_CYL; Vec2 q = g.vec2(Vec2(0.5f, 1)); p.a = Vec3(q.x, q.y, q.x); p.round = j.f("round", mmin(0.010f, mmin(q.x, q.y) * 0.08f)); }
        else if (key == "cone") { p.k = P_CONE; Vec3 q = g.vec3(Vec3(0.5f, 0, 1)); p.r0 = q.x; p.r1 = q.y; p.a = Vec3(0, q.z, 0); p.round = j.f("round", mmin(0.008f, mmax(q.x, q.y) * 0.05f)); }
        else if (key == "capsule") { p.k = P_CAP; std::vector<Vec3> q; pts(q); if (q.size() != 2) { c.error(w + ".capsule", "要兩個端點 [[x,y,z],[x,y,z]]，半徑寫在 r"); continue; } p.a = q[0]; p.b = q[1]; Vec2 r = j["r"].isNum() ? Vec2(j["r"].f(), j["r"].f()) : j.vec2("r", Vec2(0.1f, 0.1f)); p.r0 = r.x; p.r1 = r.y; }
        else if (key == "tube") {
            p.k = P_TUBE; std::vector<Vec3> q; pts(q); if (q.size() < 2) { c.error(w + ".tube", "至少要兩個點"); continue; } std::vector<Vec2> rc = j["r"].curve(); std::vector<f32> rr; for (auto& e : j["r"].a) if (e.isNum()) rr.push_back(e.f()); if (rr.empty()) rr.push_back(j["r"].f(0.05f)); (void)rc; j["r"].markAll();
            bool smooth = j.boolean("smooth", true) && q.size() > 2; int n = smooth ? (int)(q.size() - 1) * 8 : (int)q.size() - 1; for (int e = 0; e <= n; e++) { f32 u = (f32)e / n, x = u * (rr.size() - 1); size_t a0 = mmin((size_t)x, rr.size() - 1), a1 = mmin(a0 + 1, rr.size() - 1); p.path.push_back(smooth ? sampleCurve(q, u) : q[(size_t)e]); p.rad.push_back(mlerp(rr[a0], rr[a1], x - a0)); } }
        else if (key == "torus") { p.k = P_TORUS; Vec2 q = g.vec2(Vec2(0.5f, 0.1f)); p.r0 = q.x; p.r1 = q.y; }
        else if (key == "lathe") { p.k = P_LATHE; for (auto& q : g.a) p.poly.push_back(q.vec2()); g.markAll(); if (j.boolean("smooth", false)) p.poly = soften(p.poly, false); if (p.poly.size() < 2) { c.error(w + ".lathe", "要一串 [半徑, 高]，由下往上"); continue; } }
        else if (key == "extrude") {
            p.k = P_EXTRUDE; auto ring = [&](const Json& q) { std::vector<Vec2> v; for (auto& e : q.a) v.push_back(e.vec2()); q.markAll(); return smooth ? soften(v, true) : v; }; p.a.z = j.f("depth", 0.1f); p.round = j.f("round", 0); if (g.size() < 3) { c.error(w + ".extrude", "要一串 [x, y]，至少三點；厚度寫在 depth"); continue; }
            const Json& h = j["holes"]; Rings cut; if (h.size() && h[0].size() && h[0][0].isNum()) cut.push_back(ring(h)); else for (auto& q : h.a) cut.push_back(ring(q)); for (auto& q : cut) if (q.size() < 3) c.error(w + ".holes", "每個洞是一串 [x, y]，至少三點：[[[x,y],[x,y],[x,y]], …]"); const Region r = region({ring(g)}, cut); if (r.empty()) { c.error(w + ".extrude", cut.empty() ? "這幾點圍不出面積" : "被 holes 挖光了"); continue; } p.area = std::make_shared<std::vector<Region>>(1, r); }
        else if (key == "text") {                                             // 背面在 z = 0、字面朝 −Z：at 直接寫牆面的位置，字就貼在牆上
            p.k = P_EXTRUDE; const f32 size = j.f("size", 0.2f); if (!g.isStr()) { c.error(w + ".text", "要寫字，例如 \"電影院\""); continue; } if (!(size > 0.0005f && size < 1000)) { c.error(w + ".size", "字高要在 0.0005–1000 公尺之間"); continue; } p.a.z = mmax(0.0015f, j.f("depth", mclamp(size * 0.06f, 0.002f, 0.05f))); p.round = j.f("round", p.a.z < 0.004f ? 0.0f : mmin(p.a.z * 0.12f, mmin(size * 0.01f, 0.004f))); p.soft = 1; p.fine = fineAux(1e-6f * size * size * (1 + powf(size / 0.35f, 6))); back = p.a.z * 0.5f;
            auto r = std::make_shared<std::vector<Region>>(textArea(c, j, w, size)); if (r->empty()) continue; p.area = r; }
        else { p.k = P_SHEET; Vec2 q = g.vec2(Vec2(1, 1)); p.a = Vec3(q.x, 0, q.y); }
        std::string op = j.str("op", "add"); p.op = op == "cut" ? 1 : op == "keep" ? 2 : 0; if (op != "add" && op != "cut" && op != "keep") c.error(w + ".op", "只有 add、cut、keep"); p.blend = j.f("blend", def.f("blend", 0));
        if (j.has("noise")) { const Json& n = j["noise"]; p.amp = n.isNum() ? n.f() : n.f("amp", 0.01f); p.size = mmax(1e-3f, n.f("size", 0.1f)); p.oct = mclamp(n.i("octaves", 3), 1, 7); p.seed = (u32)n.i("seed", (int)i + 1); }
        p.hasMat = j.has("material"); p.hasCol = j.has("color"); p.mat = c.slot(M, j.str("material", dm), w); p.col = j.color("color", dc ? dcol : Vec3(1)); j.str("note", "");
        // 重複與鏡射
        std::vector<Mat34> xs{place(j) * mtrs(Vec3(0, 0, -back))};
        if (j.has("repeat")) { const Json& r = j["repeat"]; std::vector<Mat34> o; int n = mclamp(r.i("ring", r.i("count", 1)), 1, 2000); f32 R = r.f("radius", 0), arc = r.f("arc", 360); Vec3 st = r["step"].vec3(Vec3()), tn = r["turn"].isNum() ? Vec3(0, r["turn"].f(), 0) : r["turn"].vec3(Vec3()); int nx2 = mclamp(r.i("rows", 1), 1, 2000); Vec3 s2 = r["rowStep"].vec3(Vec3());
            for (int b = 0; b < nx2; b++) for (int a = 0; a < n; a++) { Mat34 t; if (r.has("ring")) { f32 an = arc * DEG * a / (arc >= 359.9f ? n : mmax(1, n - 1)); t = mtrs(Vec3(), qy(an)) * mtrs(Vec3(0, 0, -R)); } else t = mtrs(st * (f32)a, qy(tn.y * DEG * a) * qx(tn.x * DEG * a) * qz(tn.z * DEG * a)); t = mtrs(s2 * (f32)b) * t; for (auto& q : xs) o.push_back(t * q); } xs = o; }
        if (j.has("mirror")) { std::string ax = j.str("mirror", "x"); size_t n = xs.size(); for (char q : ax) { Vec3 s(q == 'x' ? -1.0f : 1.0f, q == 'y' ? -1.0f : 1.0f, q == 'z' ? -1.0f : 1.0f); n = xs.size(); for (size_t e = 0; e < n; e++) xs.push_back(mtrs(Vec3(), Quat(), s) * xs[e]); } }
        for (auto& x : xs) { Prim q = p; q.xf = x; q.inv = inverse(x); q.sc = mmin(len(x.col(0)), mmin(len(x.col(1)), len(x.col(2)))); out.push_back(q); if (out.size() > 20000) { c.error(w, "零件太多（重複的次數要少一點）"); return false; } }
    }
    return c.errors.size() == bad;
}
u32 grainAux(u32 mat, f32 an, size_t part) { f32 q = an * 255, a = floorf(q); return packAux(mat, a / 255, q - a, hashf((u32)part * 7919u + 13)); }
void setGrain(Mesh& m, const Prim& p, size_t part) { Vec2 uv; f32 an; p.grain(uv, an); u32 ax = grainAux(p.mat, an, part); for (auto& u : m.uv) u = uv; for (auto& a : m.aux) a = ax; }
void genShape(GenCtx& c, const Json& def, Model& M, const std::string& where) {
    std::vector<Prim> P; if (!readParts(c, def, M, P, where)) return; std::vector<Mesh> ms(P.size());
    parallelFor(P.size(), [&](size_t i) { Mesh m = P[i].mesh(); m.transform(P[i].xf); if (P[i].xf.det() < 0) for (size_t t = 0; t < m.idx.size(); t += 3) std::swap(m.idx[t + 1], m.idx[t + 2]); if (P[i].amp > 0) { for (size_t v = 0; v < m.p.size(); v++) m.p[v] += m.n[v] * (P[i].amp * fbm(m.p[v] / P[i].size, P[i].oct, P[i].seed + 40)); m.smoothNormals(); } m.setMat(P[i].mat); m.setColor(P[i].col); if (M.mats[P[i].mat].kind == K_WOOD) setGrain(m, P[i], i); else if (P[i].fine) for (u32& a : m.aux) a |= P[i].fine; ms[i] = std::move(m); }, 4);
    for (size_t i = 0; i < P.size(); i++) { if (P[i].op) { c.error(where, "shape 的零件不能挖洞（op: cut）；要挖洞請用 make: sculpt"); return; } M.mesh.append(ms[i]); }
}
void genSculpt(GenCtx& c, const Json& def, Model& M, const std::string& where) {
    std::vector<Prim> P; if (!readParts(c, def, M, P, where)) return; Box3 b; f32 pad = 0; for (auto& p : P) if (p.op == 0) { b.add(p.box()); pad = mmax(pad, p.amp * 1.5f + p.blend * 0.5f); } Vec3 e(pad + 0.002f); b.lo = b.lo - e; b.hi = b.hi + e;
    Vec3 sz = b.size(); f32 big = mmax(sz.x, mmax(sz.y, sz.z)), h = def.f("detail", big / 160); if (big / h > 900) { h = big / 900; } const f32 amp = def["noise"].isNum() ? def["noise"].f() : def["noise"].f("amp", 0), size = mmax(1e-3f, def["noise"].f("size", 0.1f)); const int oct = mclamp(def["noise"].i("octaves", 4), 1, 7);
    // 每個零件外圍一個球：離得遠就不必細算
    struct Ball { Vec3 c; f32 r; }; std::vector<Ball> bs; for (auto& p : P) { Box3 q = p.box(); bs.push_back({q.center(), len(q.size()) * 0.5f + p.amp}); }
    auto eval = [&](Vec3 p, Vec3* col, u32* mat, size_t* who) {
        f32 d = 1e9f; Vec3 cc(1); u32 mm = 0; size_t ww = 0;
        for (size_t i = 0; i < P.size(); i++) {
            const Prim& q = P[i]; f32 far_ = len(p - bs[i].c) - bs[i].r;
            if (q.op == 0) { if (far_ > d + q.blend && d < 1e8f) continue; f32 k = far_ > 0.5f + q.blend ? far_ : q.dist(p); f32 t = q.blend > 0 ? msat(0.5f + 0.5f * (d - k) / q.blend) : (k < d ? 1.0f : 0.0f); if (col) { cc = lerp(cc, q.col, d > 1e8f ? 1 : t); if (t > 0.5f || d > 1e8f) { mm = q.mat; ww = i; } } d = d > 1e8f ? k : sd::smin(d, k, q.blend); }
            else if (q.op == 1) { if (far_ > -d + q.blend + h * 4) continue; f32 k = -q.dist(p); if (col && k > d - h * 0.5f) { if (q.hasCol) cc = q.col; if (q.hasMat) { mm = q.mat; ww = i; } } d = sd::smax(d, k, q.blend); }
            else d = sd::smax(d, q.dist(p), q.blend);
        }
        if (amp > 0) d += amp * fbm(p / size, oct, 77);
        if (col) { *col = cc; *mat = mm; *who = ww; }
        return d;
    };
    SdfOpt o; o.h = h; o.lip = 1.25f + (amp > 0 || pad > 0.002f ? 0.5f : 0); M.mesh = meshSdf([&](Vec3 p) { return eval(p, nullptr, nullptr, nullptr); }, b, o); if (M.mesh.idx.empty()) { c.error(where, "雕出來是空的（零件全部被挖掉了，或 detail 太粗）"); return; }
    size_t full = M.mesh.tris(); f32 k = def.f("keepDetail", 0); if (k <= 0) simplify(M.mesh, mmax((size_t)2000, full / 6), h * 0.12f);      // 平的地方不需要那麼多三角形
    parallelFor(M.mesh.p.size(), [&](size_t i) { Vec3 col; u32 mt; size_t who; Vec3 p = M.mesh.p[i]; const f32 g = h * 0.35f; auto E = [&](Vec3 q) { return eval(q, nullptr, nullptr, nullptr); }; Vec3 n(E(p + Vec3(g, 0, 0)) - E(p - Vec3(g, 0, 0)), E(p + Vec3(0, g, 0)) - E(p - Vec3(0, g, 0)), E(p + Vec3(0, 0, g)) - E(p - Vec3(0, 0, g))); if (len2(n) > 1e-12f) M.mesh.n[i] = norm(n); eval(p, &col, &mt, &who); M.mesh.c[i] = packRgba(col); M.mesh.aux[i] = packAux(mt); M.mesh.uv[i] = Vec2(p.x + p.z, p.y); if (M.mats[mt].kind == K_WOOD) { f32 an; P[who].grain(M.mesh.uv[i], an); M.mesh.aux[i] = grainAux(mt, an, who); } }, 512);
}
// 把幾個模型擺在一起變成一個（一桌四椅、一排路燈），之後可以整組重複擺
void genGroup(GenCtx& c, const Json& def, Model& M, const std::string& where) {
    if (!def["items"].isArr() || !def["items"].size() || !c.model) { c.error(where + ".items", "要列出模型，例如 [{ \"model\": \"chair\", \"at\": [0.6, 0, 0], \"turn\": 90 }]"); return; }
    for (size_t i = 0; i < def["items"].size(); i++) {
        const Json& j = def["items"][i]; std::string w = where + strf(".items[%zu]", i); const Model* m = c.model(j["model"], w + ".model"); if (!m) return; std::vector<u32> map; for (auto& n : m->matNames) map.push_back(c.slot(M, n, w));
        auto put = [&](const Mesh& q, const Mat34& x) { size_t v0 = M.mesh.aux.size(); M.mesh.append(q, x); for (size_t v = v0; v < M.mesh.aux.size(); v++) { u32 s = M.mesh.aux[v] & 255; if (s < map.size()) M.mesh.aux[v] = (M.mesh.aux[v] & ~255u) | map[s]; } };
        Json base = j; std::vector<Mat34> xs{place(j)}; if (j.has("repeat")) { const Json& r = j["repeat"]; int n = mclamp(r.i("ring", r.i("count", 1)), 1, 1000); std::vector<Mat34> o; for (int k = 0; k < n; k++) for (auto& q : xs) o.push_back((r.has("ring") ? mtrs(Vec3(), qy(TAU * k / n)) * mtrs(Vec3(0, 0, -r.f("radius", 1))) : mtrs(r["step"].vec3(Vec3()) * (f32)k, qy(r.f("turn", 0) * DEG * k))) * q); xs = o; }
        for (auto& x : xs) { if (!m->mesh.idx.empty()) put(m->mesh, x); for (auto& p : m->parts) put(p.mesh, x * mtrs(p.pivot)); }
    }
}
const char* PARTS = "parts：box [寬,高,深]、ball 半徑、ellipsoid [rx,ry,rz]、cylinder [半徑,高]、cone [下半徑,上半徑,高]、capsule [[點],[點]]＋r、tube [[點]…]＋r、torus [大半徑,小半徑]、lathe [[半徑,高]…]、extrude [[x,y]…]＋depth、holes [[[x,y]…]…]（洞）、sheet [寬,深]、text \"字\"＋size 字高、depth 厚、font 字型的名字或檔案（img2movie list fonts）、gap 字距、vertical 直排、align、line 行距、arc 彎幾度（背面在 at，字面朝 −Z）；每個零件可寫 at、turn、scale、round、material、color、noise、mirror、repeat { count, step, turn, rows, rowStep } 或 { ring, radius }";
GenReg r1("shape", genShape, PARTS);
GenReg r3("group", genGroup, "把幾個模型組成一個：items [{ model, at, turn, scale, repeat { count, step, turn } 或 { ring, radius } }]");
GenReg r2("sculpt", genSculpt, "和 shape 同樣的 parts，但用距離場雕塑：再加 op（add、cut、keep）、blend（融合的寬度）；整體可寫 detail（格子大小）、blend、noise { amp, size }");
}  // namespace
}  // namespace i2m
