// 植物。葉子全部是真的幾何（沒有透明貼圖）：一片葉子 4–12 個三角形，靠實例化鋪滿整座森林。
#include "ground.h"

namespace i2m {
namespace {

struct LeafP { f32 L, W; int shape = 0; f32 fold = 0.25f, curl = 0.2f; f32 rnd = 0.5f, dry = 0; f32 tint = 1; };        // shape：0 卵形、1 常春藤、2 長披針、3 圓
// 一片葉子：base 是葉柄處，dir 往葉尖，nrm 葉面朝向
void leaf(Mesh& m, u32 mat, Vec3 base, Vec3 dir, Vec3 nrm, const LeafP& q) {
    dir = norm(dir); Vec3 side = norm(cross(dir, nrm)); nrm = norm(cross(side, dir));
    u32 col = packRgba(Vec3(q.tint)), ax = packAux(mat, 0, q.rnd, q.dry);
    auto v = [&](f32 x, f32 y) {                                                                                      // x：-1..1（半寬）、y：0..1
        f32 z = fabsf(x) * q.fold * q.W * 0.5f - q.curl * q.L * y * y * 0.5f;
        Vec3 n = norm(nrm - side * (msign(x) * (fabsf(x) > 0.02f ? q.fold : 0) * 0.8f) + dir * (q.curl * y));
        return m.vert(base + dir * (y * q.L) + side * (x * q.W * 0.5f) + nrm * z, n, {x, y}, col, ax);
    };
    if (q.shape == 1) {                                                                                               // 五裂的常春藤葉
        static const f32 O[13][2] = {{0, 0}, {0.42f, -0.06f}, {0.92f, 0.20f}, {0.56f, 0.36f}, {0.80f, 0.70f}, {0.30f, 0.64f}, {0, 1}, {-0.30f, 0.64f}, {-0.80f, 0.70f}, {-0.56f, 0.36f}, {-0.92f, 0.20f}, {-0.42f, -0.06f}, {0, 0}};
        u32 c = v(0, 0.38f), pr = v(O[0][0], O[0][1]);
        for (int i = 1; i < 12; i++) { u32 k = v(O[i][0], O[i][1]); m.tri(c, pr, k); pr = k; }
        m.tri(c, pr, m.idx[m.idx.size() - 33 + 1]);
    } else if (q.shape == 2) {
        u32 a = v(0, 0), l1 = v(-0.9f, 0.28f), r1 = v(0.9f, 0.28f), c1 = v(0, 0.3f), l2 = v(-0.7f, 0.65f), r2 = v(0.7f, 0.65f), c2 = v(0, 0.66f), t = v(0, 1);
        m.tri(a, c1, l1); m.tri(a, r1, c1); m.quad(l1, c1, c2, l2); m.quad(c1, r1, r2, c2); m.tri(l2, c2, t); m.tri(c2, r2, t);
    } else {
        f32 y1 = q.shape == 3 ? 0.30f : 0.26f, y2 = q.shape == 3 ? 0.78f : 0.62f, w1 = q.shape == 3 ? 0.95f : 0.86f, w2 = q.shape == 3 ? 0.80f : 0.72f;
        u32 a = v(0, 0), l1 = v(-w1, y1), r1 = v(w1, y1), l2 = v(-w2, y2), r2 = v(w2, y2), c = v(0, 0.48f), t = v(0, 1);
        m.tri(a, c, l1); m.tri(a, r1, c); m.tri(l1, c, l2); m.tri(c, r1, r2); m.tri(l2, c, t); m.tri(c, r2, t);
    }
}
Vec3 rndDir(Rng& r) { f32 z = r.sgn(), a = r.f() * TAU, k = sqrtf(mmax(0.0f, 1 - z * z)); return {k * cosf(a), z, k * sinf(a)}; }
void barkTube(Mesh& out, u32 mat, const std::vector<Vec3>& p, const std::vector<f32>& r, int side, f32 moss) {
    Mesh t = mkTube(p, r, side, true);
    for (size_t i = 0; i < t.p.size(); i++) { t.c[i] = packRgba(Vec3(0.85f), 0.2f); t.aux[i] = packAux(mat, msat(moss)); }
    out.append(t);
}
thread_local f32 gDense = 1;                                                                                          // 枝條的疏密（樹冠濃不濃）
struct LeafStyle { u32 mat; f32 size, aspect; int shape; f32 dry; };

// 一根枝條與它的小枝、葉子
void branch(Mesh& m, Rng& r, u32 bark, const LeafStyle& ls, Vec3 p, Vec3 d, f32 L, f32 R, int level, f32 leafEvery, f32 droop, f32 moss) {
    int n = level == 0 ? 7 : 5;
    std::vector<Vec3> P{p}; std::vector<f32> Q{R};
    Vec3 q = p, e = d;
    for (int i = 1; i <= n; i++) {
        e = norm(e + rndDir(r) * (level == 0 ? 0.22f : 0.30f) + Vec3(0, level == 0 ? 0.05f : -droop * 0.2f, 0));
        q += e * (L / n); P.push_back(q); Q.push_back(R * mlerp(1.0f, level >= 2 ? 0.35f : 0.28f, (f32)i / n));
    }
    barkTube(m, bark, P, Q, level == 0 ? 8 : level == 1 ? 5 : 3, moss * (level == 0 ? 1 : 0.3f));
    auto at = [&](f32 t) { return sampleCurve(P, t); };
    if (level < 2) {
        int k = level == 0 ? mmax(6, (int)(L * 7.5f * gDense)) : mmax(4, (int)(L * 11.0f * gDense));
        for (int i = 0; i < k; i++) {
            f32 t = mlerp(level == 0 ? 0.22f : 0.15f, 1.0f, (i + r.f()) / k); Vec3 b = at(t), ax = norm(at(mmin(1.0f, t + 0.03f)) - at(t - 0.03f));
            Vec3 o = norm(cross(ax, rndDir(r))); Vec3 dd = norm(ax * r.range(0.35f, 0.9f) + o + Vec3(0, 0.12f - droop * 0.4f, 0));
            branch(m, r, bark, ls, b, dd, L * (level == 0 ? r.range(0.26f, 0.46f) : r.range(0.35f, 0.6f)) * (1.15f - 0.5f * t), R * (level == 0 ? 0.30f : 0.38f), level + 1, leafEvery, droop, moss);
        }
    }
    if (level >= 1) {                                                                                                  // 葉子長在細枝上
        int k = mmax(2, (int)(L / leafEvery)); f32 a = r.f() * TAU;
        for (int i = 0; i < k; i++) {
            f32 t = level == 1 ? 0.45f + 0.55f * (i + 1.0f) / k : 0.10f + 0.90f * (i + 1.0f) / k; Vec3 b = at(t), ax = norm(at(mmin(1.0f, t + 0.05f)) - at(t - 0.05f)); a += 2.4f;
            Vec3 s = perp(ax), u = cross(ax, s), o = s * cosf(a) + u * sinf(a);
            Vec3 dir = norm(ax * 0.55f + o + Vec3(0, -0.25f - droop, 0) + rndDir(r) * 0.35f), nn = norm(Vec3(0, 1, 0) + o * 0.4f + rndDir(r) * 0.55f);
            LeafP lp; lp.L = ls.size * r.range(0.7f, 1.25f); lp.W = lp.L * ls.aspect; lp.shape = ls.shape; lp.rnd = r.f(); lp.dry = r.chance(ls.dry) ? r.f() : 0; lp.tint = r.range(0.72f, 1.0f); lp.curl = r.range(0.1f, 0.5f);
            leaf(m, ls.mat, b, dir, nn, lp);
        }
    }
}

void genTree(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 H = j.f("height", 9), R = j.f("trunk", H * 0.022f), spread = j.f("spread", H * 0.32f), crook = j.f("crook", 0.5f), first = j.f("firstBranch", 0.32f), droop = j.f("droop", 0.25f), moss = j.f("moss", 0.35f);
    int limbs = j.i("limbs", 16); Rng r((u64)j.i("seed", 1) * 7919 + 13); f32 le = j.f("leafSpacing", 0.055f);
    LeafStyle ls{c.slot(out, j.str("leaf", "leaf"), where), j.f("leafSize", 0.085f), j.f("leafAspect", 0.55f), j.i("leafShape", 0), j.f("dry", 0.03f)};
    u32 bark = c.slot(out, j.str("bark", "bark"), where);
    Vec3 lean = j.vec3("lean", Vec3());
    // 樹幹：有根盤、稍微彎
    int n = 16; std::vector<Vec3> P; std::vector<f32> Q; f32 ph = r.f() * 9;
    for (int i = 0; i <= n; i++) {
        f32 t = (f32)i / n, y = H * 0.86f * t;
        P.push_back(Vec3(noise1(t * 2.3f + ph, 3), 0, noise1(t * 2.3f + ph, 4)) * (crook * H * 0.10f * t) + lean * (t * t * 0.6f + t * 0.4f) + Vec3(0, y - 0.15f * (i == 0), 0));
        Q.push_back(R * (mlerp(1.0f, 0.22f, powf(t, 0.85f)) + 0.65f * expf(-t * H * 1.5f)));
    }
    Mesh tr = mkTube(P, Q, 22, true);
    for (size_t i = 0; i < tr.p.size(); i++) {                                                                          // 樹皮的粗棱與板根
        f32 a = tr.uv[i].x * TAU, y = tr.uv[i].y; f32 rt = expf(-y * 1.7f);
        f32 d = R * (0.10f * fbm(Vec3(cosf(a) * 2.2f, y * 0.7f, sinf(a) * 2.2f), 4, 5) + 0.55f * rt * mmax(0.0f, cosf(a * 5 + ph) + 0.35f * cosf(a * 3 + ph * 2)));
        tr.p[i] += tr.n[i] * d; tr.c[i] = packRgba(Vec3(0.9f), 0.2f); tr.aux[i] = packAux(bark, msat(moss * (0.5f + rt + 0.5f * fbm(tr.p[i] * 0.9f, 3, 6))));
    }
    tr.smoothNormals();
    out.mesh.append(tr);
    out.parts.resize((size_t)limbs);
    std::vector<Rng> rr; for (int i = 0; i < limbs; i++) rr.push_back(Rng(r.next(), (u64)i + 5));
    parallelFor((size_t)limbs, [&](size_t i) {
        Rng q = rr[i]; f32 t = mlerp(first, 1.0f, (i + 0.5f * q.f()) / limbs), a = i * 2.39996f + q.sgn() * 0.4f;
        Vec3 b = sampleCurve(P, t); f32 up = mlerp(0.25f, 1.6f, sq((f32)i / limbs)) + q.sgn() * 0.12f;
        Vec3 d = norm(Vec3(cosf(a), up, sinf(a))); f32 sh = sinf(PI * mclamp(remap(t, first, 1, 0.30f, 0.93f), 0.0f, 1.0f));
        f32 L = spread * (0.55f + 0.75f * sh) * q.range(0.8f, 1.2f);
        Part& pt = out.parts[i]; pt.pivot = b; pt.wind = j.f("wind", 0.018f);
        gDense = j.f("dense", 1); branch(pt.mesh, q, bark, ls, b, d, L, lut({{0, R}, {1, R * 0.25f}}, t) * 0.52f, 0, le, droop, moss); gDense = 1;
        for (auto& p : pt.mesh.p) p -= b;
    });
    out.wind = 0;
}
GenReg r1("tree", genTree, "樹：height、trunk（半徑）、spread、limbs、leafSize、leafShape、droop、crook、lean、firstBranch、wind");

// 一根帶葉的枝條（掛在粗樹幹上，或從畫面外伸進來）：從原點往 -Z 長
void genLimb(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 L = j.f("length", 2), R = j.f("radius", 0.03f); Rng r((u64)j.i("seed", 1) * 6553 + 7);
    LeafStyle ls{c.slot(out, j.str("leaf", "leaf"), where), j.f("leafSize", 0.07f), j.f("leafAspect", 0.55f), j.i("leafShape", 0), j.f("dry", 0.03f)};
    out.parts.resize(1); out.parts[0].wind = j.f("wind", 0.03f); gDense = j.f("dense", 1);
    branch(out.parts[0].mesh, r, c.slot(out, j.str("bark", "bark"), where), ls, Vec3(), norm(j.vec3("dir", Vec3(0, 0.1f, -1))), L, R, 0, j.f("leafSpacing", 0.05f), j.f("droop", 0.4f), j.f("moss", 0.3f)); gDense = 1;
}
GenReg r10("limb", genLimb, "一根帶葉的枝條，從原點往 -Z（或 dir）長：length、radius、leafSize、droop、dense");

// 粗樹幹（近景用）：距離場做的，有深溝與板根
void genTrunk(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    std::vector<Vec3> P; for (auto& q : j["path"].a) P.push_back(q.vec3());
    if (P.size() < 2) { c.error(where + ".path", "至少要兩點"); return; }
    f32 R0 = j.f("radius", 0.22f), R1 = j.f("radiusTop", R0 * 0.75f), flare = j.f("flare", 0.6f), rough = j.f("rough", 1); u32 seed = (u32)j.i("seed", 1);
    std::vector<Vec3> S; const int n = 40; for (int i = 0; i <= n; i++) S.push_back(sampleCurve(P, (f32)i / n));
    std::vector<std::pair<std::vector<Vec3>, Vec2>> br;                                                                // 枝：路徑與半徑
    for (auto& b : j["branches"].a) { std::vector<Vec3> q; for (auto& k : b["path"].a) q.push_back(k.vec3()); if (q.size() < 2) continue; std::vector<Vec3> d; for (int i = 0; i <= 14; i++) d.push_back(sampleCurve(q, i / 14.0f)); br.push_back({d, b.vec2("radius", Vec2(0.08f, 0.03f))}); }
    auto f = [&](Vec3 p) {
        f32 d = 1e9f;
        for (int i = 0; i < n; i++) { f32 t; f32 k = sd::cone(p, S[(size_t)i], S[(size_t)i + 1], 0, 0, &t); f32 u = (i + t) / n, y = p.y - P[0].y; f32 r = mlerp(R0, R1, u); Vec3 ax = lerp(S[(size_t)i], S[(size_t)i + 1], t); f32 a = atan2f(p.z - ax.z, p.x - ax.x); r += R0 * flare * expf(-mmax(0.0f, y) * 2.6f) * (0.55f + 0.45f * cosf(a * 5 + seed)); d = mmin(d, k - r); }
        for (auto& b : br) for (size_t i = 0; i + 1 < b.first.size(); i++) { f32 m = (f32)(b.first.size() - 1); d = sd::smin(d, sd::cone(p, b.first[i], b.first[i + 1], mlerp(b.second.x, b.second.y, i / m), mlerp(b.second.x, b.second.y, (i + 1) / m)), 0.08f); }
        if (d > 0.12f) return d - 0.05f;
        // 縱溝：順著樹幹的長脊，深淺不一；再加樹瘤一樣的大起伏
        f32 g = ridged(Vec3(p.x * 5.5f, p.y * 1.1f, p.z * 5.5f), 3, seed), g2 = ridged(Vec3(p.x * 15.0f, p.y * 2.6f, p.z * 15.0f), 3, seed + 3);
        return d - rough * (0.050f * g + 0.022f * g2 - 0.045f + 0.034f * fbm(p * 2.2f, 3, seed + 1) + 0.006f * fbm(Vec3(p.x * 30, p.y * 8, p.z * 30), 2, seed + 2));
    };
    Box3 bb; for (auto& p : S) bb.add(p); for (auto& b : br) for (auto& p : b.first) bb.add(p);
    bb = bb.grow(R0 * (1.2f + flare)); SdfOpt o; o.h = j.f("detail", 0.012f); o.lip = 1.8f; o.project = 2;
    out.mesh = meshSdf(f, bb, o);
    u32 sl = c.slot(out, j.str("material", "bark"), where); f32 moss = j.f("moss", 0.4f); Mesh& m = out.mesh;
    parallelFor(m.p.size(), [&](size_t i) { m.c[i] = packRgba(Vec3(0.9f), 0.2f); m.aux[i] = packAux(sl, msat(moss * (0.4f + 0.8f * msat(m.n[i].y) + 0.5f * expf(-(m.p[i].y - P[0].y) * 1.2f) + 0.6f * fbm(m.p[i] * 1.4f, 3, seed + 5)))); }, 512);
}
GenReg r2("trunk", genTrunk, "近景的粗樹幹：path（曲線）、radius、radiusTop、flare（板根）、branches");

// 灌木：從地面長出很多枝
void genBush(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 H = j.f("height", 0.8f), W = j.f("width", 0.9f); int n = j.i("stems", 14); Rng r((u64)j.i("seed", 1) * 104729 + 7);
    LeafStyle ls{c.slot(out, j.str("leaf", "leaf"), where), j.f("leafSize", 0.05f), j.f("leafAspect", 0.6f), j.i("leafShape", 0), j.f("dry", 0.03f)}; u32 bark = c.slot(out, j.str("bark", "bark"), where);
    f32 sp = j.f("leafSpacing", 0.03f), droop = j.f("droop", 0.2f);
    for (int i = 0; i < n; i++) {
        f32 a = i * 2.39996f + r.sgn() * 0.3f, k = sqrtf((i + 0.5f) / n); Vec3 d = norm(Vec3(cosf(a) * k * W / H, 1.1f, sinf(a) * k * W / H));
        branch(out.mesh, r, bark, ls, Vec3(cosf(a), 0, sinf(a)) * (k * 0.08f * W) - Vec3(0, 0.03f, 0), d, H * r.range(0.75f, 1.15f), 0.004f + 0.004f * H, 1, sp, droop, 0.1f);
    }
    out.wind = j.f("wind", 0.05f);
}
GenReg r3("bush", genBush, "灌木：height、width、stems、leafSize、leafShape、droop");

void genFern(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 L0 = j.f("size", 0.7f); int n = j.i("fronds", 13); Rng r((u64)j.i("seed", 1) * 31337 + 1); u32 sl = c.slot(out, j.str("leaf", "fern"), where); Mesh& m = out.mesh;
    f32 up = j.f("upright", 1.0f);
    for (int i = 0; i < n; i++) {
        f32 a = i * 2.39996f + r.sgn() * 0.35f, L = L0 * r.range(0.65f, 1.1f), el = r.range(0.9f, 1.35f) * up, rn = r.f(), tint = r.range(0.75f, 1.0f), dry = r.chance(0.04f) ? 0.7f : 0;
        Vec3 h(cosf(a), 0, sinf(a)), sd(-sinf(a), 0, cosf(a)); f32 tw = r.sgn() * 0.3f;
        const int S = 40; Vec3 p = h * 0.015f, d; std::vector<Vec3> ax{p}; std::vector<Vec3> dr;
        for (int k = 0; k < S; k++) { f32 t = (f32)k / S, e = el - (1.55f + 0.5f * rn) * t * t - 0.25f * t; d = h * cosf(e) + Vec3(0, sinf(e), 0) + sd * (tw * t); d = norm(d); p += d * (L / S); ax.push_back(p); dr.push_back(d); }
        dr.push_back(d);
        std::vector<Vec3> q; std::vector<f32> qr; for (int k = 0; k <= S; k += 5) { q.push_back(ax[(size_t)k]); qr.push_back(0.0028f * L0 / 0.7f * (1.1f - (f32)k / S)); }
        Mesh st = mkTube(q, qr, 3, false); for (size_t v = 0; v < st.p.size(); v++) { st.c[v] = packRgba(Vec3(0.7f, 0.62f, 0.4f)); st.aux[v] = packAux(sl, 0, 0.3f, 0.35f); st.uv[v] = {0.5f, 0.3f}; } m.append(st);
        // 羽片：從葉柄 1/6 處開始，中段最長、往尖端收；每片羽片再分成一對一對分得開的小裂片
        for (int k = 5; k <= S; k++) for (int s = -1; s <= 1; s += 2) {
            f32 t = ((f32)k - 5) / (S - 5), len_ = L * 0.235f * powf(msat(t * 5.0f + 0.35f), 0.6f) * powf(1.02f - t, 0.78f) * r.range(0.90f, 1.08f); if (len_ < 0.004f) len_ = 0.004f;
            Vec3 D = dr[(size_t)k], N = norm(cross(cross(D, Vec3(0, 1, 0)), D)), side = norm(cross(D, N)) * (f32)s, pd = norm(side + D * (0.22f + 0.55f * t) - N * r.range(0.02f, 0.22f));
            Vec3 wd = norm(cross(N, pd)); f32 w = L / S * 0.58f; u32 col = packRgba(Vec3(tint * r.range(0.82f, 1.0f))), au = packAux(sl, 0, msat(rn * 0.8f + 0.1f * r.f()), dry);
            Vec3 b = ax[(size_t)k] + D * ((s > 0 ? 0.25f : -0.25f) * L / S);                                         // 左右錯開
            const int T = mclamp((int)(len_ / (0.0085f * L0 / 0.7f)), 3, 12);
            f32 step = len_ / T, nw = w * 0.16f;                                                                      // nw：中肋兩側連著的窄邊
            u32 pl = 0, pr = 0;
            for (int e = 0; e <= T; e++) {
                f32 v = (f32)e / T, dn = len_ * 0.26f * v * v, k0 = 1 - 0.75f * v * v; Vec3 cp = b + pd * (len_ * v) - Vec3(0, dn, 0);
                u32 l = m.vert(cp + wd * (nw * k0), N, {0.15f, v}, col, au), rr = m.vert(cp - wd * (nw * k0), N, {-0.15f, v}, col, au);
                if (e) m.quad(pl, pr, rr, l);
                if (e < T) for (int u = -1; u <= 1; u += 2) {                                                         // 小裂片：往前斜的圓鈍三角
                    f32 ww = w * k0 * (0.92f + 0.10f * r.f()); Vec3 o = wd * (f32)u, r0 = cp + o * (nw * k0 * 0.8f), r1 = r0 + pd * (step * 0.80f), tp = cp + o * ww + pd * (step * 0.95f) - N * (ww * 0.12f), sh = cp + o * (ww * 0.72f) + pd * (step * 0.28f); Vec3 nn = norm(N + o * 0.22f);
                    u32 a0 = m.vert(r0, N, {0.2f * u, v}, col, au), a1 = m.vert(sh, nn, {0.8f * u, v}, col, au), a2 = m.vert(tp, nn, {1.0f * u, v}, col, au), a3 = m.vert(r1, N, {0.2f * u, v}, col, au);
                    if (u > 0) { m.tri(a0, a2, a1); m.tri(a0, a3, a2); } else { m.tri(a0, a1, a2); m.tri(a0, a2, a3); }
                }
                pl = l; pr = rr;
            }
        }
    }
    out.wind = j.f("wind", 0.045f);
}
GenReg r4("fern", genFern, "蕨：size（葉長）、fronds、upright");

void genGrass(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    f32 H = j.f("height", 0.18f), W = j.f("width", 0.0042f), R = j.f("radius", 0.22f), bend = j.f("bend", 0.6f); int n = j.i("blades", 170); Rng r((u64)j.i("seed", 1) * 4447 + 1); u32 sl = c.slot(out, j.str("leaf", "grass"), where); Mesh& m = out.mesh;
    f32 seeds = j.f("seedheads", 0);
    for (int i = 0; i < n; i++) {
        f32 a = r.f() * TAU, k = powf(r.f(), 0.6f) * R; Vec3 b(cosf(a) * k, -0.015f, sinf(a) * k); f32 h = H * r.range(0.45f, 1.15f) * (1.1f - 0.45f * k / R), w = W * r.range(0.7f, 1.3f), rn = r.f();
        f32 y = r.f() * TAU; Vec3 o = norm(Vec3(cosf(y), 0, sinf(y)) + Vec3(cosf(a), 0, sinf(a)) * 0.6f), s(-o.z, 0, o.x); f32 bd = bend * r.range(0.3f, 1.3f); u32 col = packRgba(Vec3(r.range(0.72f, 1.0f)));
        const int S = 4; u32 pl = 0, pr = 0; Vec3 p = b; f32 e = r.range(0.0f, 0.25f);
        for (int q = 0; q <= S; q++) {
            f32 t = (f32)q / S; Vec3 d = norm(Vec3(0, cosf(e), 0) + o * sinf(e)); Vec3 N = norm(cross(s, d)) ; f32 ww = w * 0.5f * (q == S ? 0 : 1 - 0.55f * t);
            u32 au = packAux(sl, 0, rn);
            if (q == S) { u32 tp = m.vert(p, N, {0, 1}, col, au); m.tri(pl, pr, tp); }
            else { u32 l = m.vert(p - s * ww, norm(N - s * 0.5f), {-1, t}, col, au), rr = m.vert(p + s * ww, norm(N + s * 0.5f), {1, t}, col, au); if (q) m.quad(pl, pr, rr, l); pl = l; pr = rr; }
            p += d * (h / S); e += bd * (0.4f + t) * 1.1f / S * 2;
        }
        if (seeds > 0 && r.chance(seeds)) {                                                                              // 抽穗
            Vec3 q = b; f32 hh = h * 1.9f; Vec3 lean = o * 0.18f; std::vector<Vec3> P; std::vector<f32> Q; for (int v = 0; v <= 5; v++) { f32 t = v / 5.0f; P.push_back(q + Vec3(0, hh * t, 0) + lean * (hh * t * t)); Q.push_back(0.0009f); }
            Mesh st = mkTube(P, Q, 3, false); for (size_t v = 0; v < st.p.size(); v++) { st.c[v] = packRgba(Vec3(0.9f, 0.85f, 0.6f)); st.aux[v] = packAux(sl, 0, 0.9f); st.uv[v] = {0, 0.8f}; } m.append(st);
            for (int v = 0; v < 14; v++) { f32 t = 0.72f + 0.28f * v / 14; Vec3 pp = sampleCurve(P, t), dd = norm(Vec3(cosf(v * 2.4f), 1.6f, sinf(v * 2.4f))); LeafP lp; lp.L = 0.011f; lp.W = 0.004f; lp.rnd = 0.95f; Mesh lf; leaf(lf, sl, pp, dd, Vec3(cosf(v * 2.4f), 0, sinf(v * 2.4f)), lp); for (auto& u : lf.uv) u = {0, 1}; m.append(lf); }
        }
    }
    out.wind = j.f("wind", 0.10f);
}
GenReg r5("grass", genGrass, "一叢草：height、radius、blades、bend、seedheads（抽穗比例）");

// 小草花：kind＝clover（三葉）、nettle（對生葉直立）、dock（貼地大葉）、buttercup（黃花）、umbel（小白花）
void genHerb(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    std::string k = j.str("kind", "clover"); f32 S = j.f("size", 0.3f); int n = j.i("count", 14); Rng r((u64)j.i("seed", 1) * 6007 + 3); u32 lf = c.slot(out, j.str("leaf", "leaf"), where); Mesh& m = out.mesh;
    auto stem = [&](Vec3 a, Vec3 b, Vec3 bow, f32 rad) { std::vector<Vec3> P; std::vector<f32> Q; for (int i = 0; i <= 5; i++) { f32 t = i / 5.0f; P.push_back(lerp(a, b, t) + bow * (4 * t * (1 - t))); Q.push_back(rad * (1.2f - 0.6f * t)); } Mesh s = mkTube(P, Q, 4, false); for (size_t v = 0; v < s.p.size(); v++) { s.c[v] = packRgba(Vec3(0.75f)); s.aux[v] = packAux(lf, 0, 0.35f); s.uv[v] = {0.5f, 0.3f}; } m.append(s); return P; };
    auto lp = [&](f32 L, f32 asp, int sh) { LeafP q; q.L = L; q.W = L * asp; q.shape = sh; q.rnd = r.f() * 0.92f; q.tint = r.range(0.75f, 1.0f); q.curl = r.range(0.1f, 0.5f); return q; };
    for (int i = 0; i < n; i++) {
        f32 a = i * 2.39996f + r.sgn() * 0.4f, d = sqrtf((i + 0.5f) / n) * S * 0.5f; Vec3 o(cosf(a), 0, sinf(a)), b = o * d;
        if (k == "clover") {
            f32 h = S * r.range(0.18f, 0.45f); Vec3 t = b * 1.25f + Vec3(0, h, 0); stem(b * 0.6f, t, o * 0.01f, 0.0009f);
            for (int q = 0; q < 3; q++) { f32 e = a + q * TAU / 3; leaf(m, lf, t, Vec3(cosf(e), 0.25f, sinf(e)), Vec3(0, 1, 0), lp(S * 0.10f, 0.95f, 3)); }
        } else if (k == "nettle") {
            f32 h = S * r.range(0.6f, 1.1f); Vec3 t = b * 1.5f + Vec3(0, h, 0); auto P = stem(b * 0.7f, t, o * (0.03f * S), 0.0022f * S / 0.3f); int pr = 6;
            for (int q = 1; q <= pr; q++) for (int s = 0; s < 2; s++) { f32 u = (f32)q / pr, e = a + q * PI / 2 + s * PI; Vec3 dr(cosf(e), 0.35f - 0.5f * (1 - u), sinf(e)); leaf(m, lf, sampleCurve(P, u), dr, Vec3(0, 1, 0), lp(S * 0.22f * (1.15f - 0.65f * u), 0.55f, 0)); }
        } else if (k == "dock") {
            f32 L = S * r.range(0.6f, 1.1f); leaf(m, lf, o * 0.02f, o + Vec3(0, r.range(0.5f, 1.3f), 0), Vec3(0, 1, 0) - o * 0.4f, [&] { auto q = lp(L, 0.36f, 2); q.curl = 0.9f; return q; }());
        } else if (k == "buttercup" || k == "umbel") {
            u32 pt = c.slot(out, j.str("petal", "petal"), where); f32 h = S * r.range(0.6f, 1.15f); Vec3 t = b * 1.4f + Vec3(0, h, 0); stem(b * 0.6f, t, o * (0.05f * S), 0.0011f);
            for (int q = 0; q < 3; q++) { f32 e = a + q * 2.1f; leaf(m, lf, b * 0.7f + Vec3(0, h * 0.1f * q, 0), Vec3(cosf(e), 0.6f, sinf(e)), Vec3(0, 1, 0), lp(S * 0.16f, 0.6f, 0)); }
            Vec3 fn = norm(Vec3(0, 1, 0) + o * 0.45f);
            auto flower = [&](Vec3 p, f32 R, int np) { for (int q = 0; q < np; q++) { f32 e = q * TAU / np; Vec3 u = perp(fn), v = cross(fn, u); LeafP w; w.L = R; w.W = R * 1.0f; w.shape = 3; w.curl = -0.5f; w.rnd = 0.3f; leaf(m, pt, p, u * cosf(e) + v * sinf(e) + fn * 0.35f, fn, w); } };
            if (k == "buttercup") flower(t, 0.011f, 5);
            else for (int q = 0; q < 16; q++) { f32 e = q * 2.4f, z = sqrtf(q / 16.0f) * 0.035f; Vec3 p = t + Vec3(cosf(e) * z, 0.02f - z * 0.25f, sinf(e) * z); stem(t - Vec3(0, 0.02f, 0), p, Vec3(), 0.0005f); flower(p, 0.0042f, 4); }
        } else { c.error(where + ".kind", "不認得「" + k + "」（clover、nettle、dock、buttercup、umbel）"); return; }
    }
    out.wind = j.f("wind", 0.06f);
}
GenReg r6("herb", genHerb, "小草花：kind＝clover、nettle、dock、buttercup、umbel；size、count");

// ───────────────────────────── 爬在別的東西上的 ─────────────────────────────
struct Host { Bvh bvh; bool ok = false; };
Host hostOf(GenCtx& c, const Json& j, const std::string& where) {
    Host h; std::vector<Vec3> p; std::vector<u32> ix;
    for (auto& id : j["on"].a) {
        bool f = false;
        for (auto& q : c.placed) if (q.id == id.str()) {
            f = true; u32 b = (u32)p.size(); for (auto& v : q.model->mesh.p) p.push_back(q.xf.pt(v)); for (u32 i : q.model->mesh.idx) ix.push_back(b + i);
        }
        if (!f) c.error(where + ".on", "place 裡沒有 id 是「" + id.str() + "」的東西");
    }
    if (j["on"].a.empty()) c.error(where + ".on", "要寫爬在誰身上（place 的 id，一個陣列）");
    if (!ix.empty()) { h.bvh.build(p, ix); h.ok = true; }
    return h;
}
void genIvy(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    Host H = hostOf(c, j, where); if (!H.ok) return;
    u32 lf = c.slot(out, j.str("leaf", "ivy"), where), bk = c.slot(out, j.str("bark", "bark"), where);
    f32 ls = j.f("leafSize", 0.062f), dens = j.f("density", 1), hangMax = j.f("hang", 0.9f); int shape = j.i("leafShape", 1);
    struct Str { std::vector<Vec3> p, n; std::vector<u8> free; f32 r; };
    std::vector<Str> all;
    std::vector<std::pair<const Json*, u32>> jobs; u32 sd = (u32)j.i("seed", 1);
    for (auto& s : j["strands"].a) { int n = s.i("count", 10); for (int i = 0; i < n; i++) jobs.push_back({&s, hash3(sd, (u32)jobs.size(), 77)}); s.markAll(); }
    if (jobs.empty()) { c.error(where + ".strands", "要寫 strands：[{ at, radius 或 box, count, length, toward }]"); return; }
    all.resize(jobs.size() * 4);
    parallelFor(jobs.size(), [&](size_t ji) {
        const Json& s = *jobs[ji].first; Rng r(jobs[ji].second);
        Vec3 at = s.vec3("at", Vec3()), bx = s.vec3("box", Vec3(s.f("radius", 0.5f))), to = norm(s.vec3("toward", Vec3(0, 1, 0))); f32 L = s.f("length", 2) * r.range(0.45f, 1.15f), bias = s.f("bias", 0.35f), wander = s.f("wander", 0.45f);
        Vec3 q, n; bool ok = false;
        for (int k = 0; k < 24 && !ok; k++) { Vec3 p = at + Vec3(r.sgn() * bx.x, r.sgn() * bx.y, r.sgn() * bx.z); ok = H.bvh.closest(p, mmax(0.6f, mmax(bx.x, mmax(bx.y, bx.z))), &q, &n) < 1e8f && len(q - p) < mmax(0.6f, mmax(bx.x, mmax(bx.y, bx.z))); }
        if (!ok) return;
        struct W { Vec3 p, n, t; f32 L, r; int gen; };
        std::vector<W> st{{q, n, norm(to + rndDir(r) * 0.6f), L, 0.0045f + 0.003f * r.f(), 0}}; int slot = 0;
        while (!st.empty() && slot < 4) {
            W w = st.back(); st.pop_back(); Str& o = all[ji * 4 + (size_t)slot++]; o.r = w.r;
            const f32 ds = 0.032f; f32 hang = 0, turn = 0; int N = (int)(w.L / ds); Vec3 p = w.p, nn = w.n, t = w.t; bool fr = false;
            for (int i = 0; i < N; i++) {
                o.p.push_back(p + nn * 0.008f); o.n.push_back(nn); o.free.push_back(fr);
                turn = turn * 0.86f + r.sgn() * wander * 0.35f;
                if (!fr) {
                    t = t + to * (bias * 0.22f) + cross(nn, t) * turn; t = t - nn * dot(t, nn); t = norm(t);
                    Vec3 np = p + t * ds, cq, cn; f32 d = H.bvh.closest(np + nn * 0.01f, 0.11f, &cq, &cn);
                    if (d < 0.105f) { nn = norm(nn * 0.55f + cn * 0.45f); p = cq; }
                    else { if (hangMax <= 0.01f) break; fr = true; p = np; }
                } else {
                    hang += ds; if (hang > hangMax * (0.5f + r.f() * 0.2f + 0.5f * hashf(jobs[ji].second))) break;
                    t = norm(t * 0.80f + Vec3(0, -0.30f, 0) + rndDir(r) * 0.07f); Vec3 np = p + t * ds, cq, cn;
                    f32 d = H.bvh.closest(np, 0.035f, &cq, &cn); if (d < 0.034f) np = cq + (dot(np - cq, cn) < 0 ? -cn : cn) * 0.035f;
                    p = np; nn = norm(nn * 0.96f + Vec3(t.z, 0.1f, -t.x) * 0.04f);
                }
                if (w.gen < 1 && (int)st.size() + slot < 4 && r.chance(0.035f)) st.push_back({p, nn, norm(t + cross(nn, t) * (r.chance(0.5f) ? 1.0f : -1.0f)), w.L * r.range(0.3f, 0.6f), w.r * 0.7f, w.gen + 1});
            }
        }
    });
    // 每一股：莖＋葉。垂在空中的部分獨立成一塊，會隨風擺
    std::vector<Mesh> onWall(all.size()); std::vector<Part> hangs(all.size());
    parallelFor(all.size(), [&](size_t i) {
        Str& s = all[i]; if (s.p.size() < 4) return; Rng r(hash3((u32)i, sd, 5));
        size_t fs = s.p.size(); for (size_t k = 0; k < s.p.size(); k++) if (s.free[k]) { fs = k; break; }
        auto emit = [&](Mesh& m, size_t a, size_t b, Vec3 org) {
            if (b - a < 2) return;
            std::vector<Vec3> P; std::vector<f32> Q; for (size_t k = a; k < b; k += 2) { P.push_back(s.p[k] - org); Q.push_back(s.r * (1.1f - 0.8f * (f32)k / s.p.size())); }
            if (P.size() < 2) return;
            Mesh st = mkTube(P, Q, 4, false); for (size_t v = 0; v < st.p.size(); v++) { st.c[v] = packRgba(Vec3(0.75f, 0.68f, 0.5f), 0.2f); st.aux[v] = packAux(bk, 0.15f); } m.append(st);
            for (size_t k = a; k < b; k++) {
                f32 t = (f32)k / s.p.size(); int q = (int)(dens * 1.25f + r.f());
                for (int e = 0; e < q; e++) {
                    Vec3 n = s.n[k], tg = norm(s.p[mmin(k + 1, s.p.size() - 1)] - s.p[k ? k - 1 : 0]), sdv = cross(n, tg) * (r.chance(0.5f) ? 1.0f : -1.0f); LeafP lp; lp.L = ls * r.range(0.55f, 1.25f) * (1.08f - 0.5f * t); lp.W = lp.L * 1.05f; lp.shape = shape; lp.rnd = r.f() * 0.985f; lp.tint = r.range(0.62f, 1.0f); lp.fold = 0.22f; lp.curl = r.range(0.0f, 0.5f);
                    Vec3 dir, nn, b0;
                    if (s.free[k]) { Vec3 o = rndDir(r); o = norm(o - tg * dot(o, tg)); dir = norm(o * 0.8f + Vec3(0, -0.75f, 0)); nn = norm(o + Vec3(0, 0.55f, 0) + rndDir(r) * 0.3f); b0 = s.p[k] + o * 0.012f; }
                    else { dir = norm(sdv * r.range(0.4f, 1.0f) + tg * r.range(-0.2f, 0.7f) + Vec3(0, -0.45f, 0) + n * r.range(0.05f, 0.45f)); nn = norm(n + Vec3(0, 0.35f, 0) + rndDir(r) * 0.45f); b0 = s.p[k] + n * r.range(0.008f, 0.045f) + sdv * r.range(0.0f, 0.03f); }
                    leaf(m, lf, b0 - org, dir, nn, lp);
                }
            }
        };
        emit(onWall[i], 0, mmin(fs + 1, s.p.size()), Vec3());
        if (fs + 3 < s.p.size()) { hangs[i].pivot = s.p[fs]; hangs[i].wind = j.f("wind", 0.07f); emit(hangs[i].mesh, fs, s.p.size(), s.p[fs]); }
    });
    for (auto& m : onWall) if (!m.idx.empty()) out.mesh.append(m);
    for (auto& h : hangs) if (!h.mesh.idx.empty()) out.parts.push_back(std::move(h));
}
GenReg r7("ivy", genIvy, "常春藤：on（爬在哪些 place id 上）、strands[{at, box 或 radius, count, length, toward, wander}]、leafSize、density、hang（垂掛長度）", true);

// 苔蘚的絨毛：朝上、潮濕的面長出一兩公分的短絨
void genMoss(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    Host H = hostOf(c, j, where); if (!H.ok) return;
    u32 sl = c.slot(out, j.str("material", "moss"), where), seed = (u32)j.i("seed", 1); f32 h = j.f("height", 0.014f), dens = j.f("density", 9000), cover = j.f("cover", 0.5f), minUp = j.f("up", 0.25f), nsz = j.f("patch", 0.35f);
    Vec3 at = j.vec3("at", Vec3()); f32 rad = j.f("radius", 1e9f);
    size_t nt = H.bvh.order.size(); std::vector<Mesh> ms((nt + 4095) / 4096);
    parallelFor(ms.size(), [&](size_t b) {
        Rng r(hash2(seed, (u32)b)); Mesh& m = ms[b];
        for (size_t t = b * 4096; t < mmin(nt, (b + 1) * 4096); t++) {
            Vec3 p0 = H.bvh.tv[t * 3], e1 = H.bvh.tv[t * 3 + 1] - p0, e2 = H.bvh.tv[t * 3 + 2] - p0, cr = cross(e1, e2); f32 A = len(cr) * 0.5f; if (A < 1e-10f) continue; Vec3 n = cr / (2 * A);
            if (n.y < minUp - 0.3f || len(p0 - at) > rad) continue;
            f32 ms_ = 0.5f + 0.75f * fbm(p0 / nsz, 4, seed + 3) + 0.45f * (n.y - 0.6f); f32 k = msmooth(1 - cover, 1.18f - cover, ms_) * msmooth(minUp - 0.3f, minUp + 0.2f, n.y); if (k <= 0.01f) continue;
            f32 cnt = A * dens * k; int q = (int)(cnt + r.f());
            for (int i = 0; i < q; i++) {
                f32 u = r.f(), v = r.f(); if (u + v > 1) { u = 1 - u; v = 1 - v; } Vec3 p = p0 + e1 * u + e2 * v; Vec3 d = norm(n + rndDir(r) * 0.75f), s = norm(cross(d, rndDir(r))); f32 hh = h * r.range(0.5f, 1.2f) * (0.4f + 0.6f * k), w = hh * 0.22f;
                u32 cb = packRgba(Vec3(r.range(0.30f, 0.45f))), ct = packRgba(Vec3(r.range(0.75f, 1.0f), r.range(0.8f, 1.0f), 0.8f)), au = packAux(sl); u32 a = m.vert(p - s * w - n * 0.002f, n, {}, cb, au), bb = m.vert(p + s * w - n * 0.002f, n, {}, cb, au), tp = m.vert(p + d * hh, norm(n + d), {}, ct, au); m.tri(a, bb, tp);
            }
        }
    });
    for (auto& m : ms) if (!m.idx.empty()) out.mesh.append(m);
}
GenReg r8("moss", genMoss, "苔蘚絨毛：on（長在哪些 place id 上）、cover（0–1）、height、density（每平方公尺幾根）", true);

// 落葉與細枝：散在地上
void genLitter(GenCtx& c, const Json& j, Model& out, const std::string& where) {
    if (!c.ground) { c.error(where, "落葉要有 ground"); return; }
    u32 lf = c.slot(out, j.str("leaf", "leaf"), where), bk = c.slot(out, j.str("bark", "bark"), where); Vec3 at = j.vec3("at", Vec3()); f32 R = j.f("radius", 8), ls = j.f("leafSize", 0.055f); int n = j.i("count", 4000), tw = j.i("twigs", 200); Rng r((u64)j.i("seed", 1) * 991); f32 dry = j.f("dry", 0.8f);
    for (int i = 0; i < n; i++) { f32 a = r.f() * TAU, k = sqrtf(r.f()) * R; Vec3 p = at + Vec3(cosf(a) * k, 0, sinf(a) * k); if (fbm(Vec3(p.x * 0.7f, 2, p.z * 0.7f), 3, 9) < r.sgn() * 0.45f) continue; p.y = c.ground->walk(p.x, p.z) + r.range(0.004f, 0.014f); Vec3 nn = norm(c.ground->normal(p.x, p.z) + rndDir(r) * 0.38f); f32 b = r.f() * TAU; LeafP lp; lp.L = ls * r.range(0.6f, 1.25f); lp.W = lp.L * r.range(0.45f, 0.65f); lp.rnd = r.f(); lp.dry = r.chance(dry) ? r.range(0.75f, 1.0f) : 0.2f; lp.tint = r.range(0.45f, 0.95f); lp.fold = r.range(0.1f, 0.7f); lp.curl = r.range(-0.6f, 0.6f); leaf(out.mesh, lf, p, Vec3(cosf(b), 0, sinf(b)), nn, lp); }
    for (int i = 0; i < tw; i++) { f32 a = r.f() * TAU, k = sqrtf(r.f()) * R; Vec3 p = at + Vec3(cosf(a) * k, 0, sinf(a) * k); p.y = c.ground->walk(p.x, p.z) + 0.004f; f32 b = r.f() * TAU, L = r.range(0.06f, 0.25f); std::vector<Vec3> P; std::vector<f32> Q; for (int q = 0; q <= 4; q++) { f32 t = q / 4.0f; Vec3 w = p + Vec3(cosf(b), 0, sinf(b)) * (L * t) + rndDir(r) * (0.02f * L); w.y = mmax(w.y, c.ground->walk(w.x, w.z) + 0.003f); P.push_back(w); Q.push_back(0.0022f * (1.2f - 0.7f * t)); } barkTube(out.mesh, bk, P, Q, 4, 0); }
}
GenReg r9("litter", genLitter, "落葉與細枝：at、radius、count、twigs、leafSize、dry", true);

}  // namespace
}  // namespace i2m
