#include "foliage.h"

namespace i2m {

// 和 gen/plants.cpp 的 leaf() 同一套頂點與三角形
const int LEAF_NV[5] = {7, 13, 8, 7, 0}, LEAF_NT[5] = {6, 12, 8, 6, 0};
const f32 LEAF_UV[4][13][2] = {
    {{0, 0}, {-0.86f, 0.26f}, {0.86f, 0.26f}, {-0.72f, 0.62f}, {0.72f, 0.62f}, {0, 0.48f}, {0, 1}},
    {{0, 0.38f}, {0, 0}, {0.42f, -0.06f}, {0.92f, 0.20f}, {0.56f, 0.36f}, {0.80f, 0.70f}, {0.30f, 0.64f}, {0, 1}, {-0.30f, 0.64f}, {-0.80f, 0.70f}, {-0.56f, 0.36f}, {-0.92f, 0.20f}, {-0.42f, -0.06f}},
    {{0, 0}, {-0.9f, 0.28f}, {0.9f, 0.28f}, {0, 0.3f}, {-0.7f, 0.65f}, {0.7f, 0.65f}, {0, 0.66f}, {0, 1}},
    {{0, 0}, {-0.95f, 0.30f}, {0.95f, 0.30f}, {-0.80f, 0.78f}, {0.80f, 0.78f}, {0, 0.48f}, {0, 1}}};
const u8 LEAF_IX[4][36] = {
    {0, 5, 1, 0, 2, 5, 1, 5, 3, 5, 2, 4, 3, 5, 6, 5, 4, 6},
    {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 6, 0, 6, 7, 0, 7, 8, 0, 8, 9, 0, 9, 10, 0, 10, 11, 0, 11, 12, 0, 12, 1},
    {0, 3, 1, 0, 2, 3, 1, 3, 6, 1, 6, 4, 3, 2, 5, 3, 5, 6, 4, 6, 7, 6, 5, 7},
    {0, 5, 1, 0, 2, 5, 1, 5, 3, 5, 2, 4, 3, 5, 6, 5, 4, 6}};

namespace {

bool near2(Vec2 a, f32 x, f32 y) { return fabsf(a.x - x) < 1e-4f && fabsf(a.y - y) < 1e-4f; }

struct Scan {
    const Mesh& m; const std::vector<Material>& mats; Foliage& F; u16 limb; Vec3 off;
    u32 kindOf(u32 slot) const { return slot < mats.size() ? mats[slot].kind : 0; }
    u32 I(size_t t, int k) const { return m.idx[t * 3 + (size_t)k]; }

    int leafAt(size_t t) {                                                    // 從第 t 個三角形開始是不是一片葉子；是就回傳幾個三角形
        const u32 b = mmin(I(t, 0), mmin(I(t, 1), I(t, 2)));
        for (int s = 0; s < 4; s++) {
            const int nt = LEAF_NT[s], nv = LEAF_NV[s]; if (t + (size_t)nt > m.tris() || b + (u32)nv > m.verts()) continue;
            bool ok = true; for (int k = 0; k < nt * 3 && ok; k++) ok = m.idx[t * 3 + (size_t)k] == b + LEAF_IX[s][k]; if (!ok) continue;
            bool uv = true, flat = true; for (int k = 0; k < nv; k++) { const Vec2 q = m.uv[b + (u32)k]; uv &= near2(q, LEAF_UV[s][k][0], LEAF_UV[s][k][1]); flat &= near2(q, 0, 1); }
            if (!uv && !flat) continue;
            const Vec3* P = &m.p[b]; LeafRec l; l.stem = (u32)F.stem.size(); l.shape = (u8)s; l.flat = flat && !uv; l.limb = limb;
            // 中肋上的兩點（y1 與 1）解出「往葉尖」和「葉面方向×捲曲」：P(y) = 柄 + dir·L·y − nrm·curl·L·y²/2
            const int mid = s == 1 ? 0 : s == 2 ? 6 : 5, tip = s == 1 ? 7 : nv - 1, base = s == 1 ? 1 : 0, r = s == 1 ? 5 : s == 2 ? 2 : 2, q = s == 1 ? 9 : 1; const f32 y1 = LEAF_UV[s][mid][1];
            const Vec3 a = P[mid] - P[base], e = P[tip] - P[base], C = (a - e * y1) / (y1 * y1 - y1), D = e - C;      // a = D y1 + C y1²、e = D + C
            const f32 xr = LEAF_UV[s][r][0], yr = LEAF_UV[s][r][1]; const Vec3 wd = (P[r] - P[q]) / (2 * xr);      // 半寬向量（往 +x）
            l.L = len(D); l.W = 2 * len(wd); if (l.L < 1e-6f || l.W < 1e-7f) return 0;
            const Vec3 Y = D / l.L, X = norm(wd - Y * dot(wd, Y)), Z = cross(X, Y); l.q = qbasis(X, Y, Z); l.curl = -2 * dot(C, Z) / l.L;
            const Vec3 c = (P[r] + P[q]) * 0.5f - (P[base] + D * yr + C * (yr * yr)); l.fold = dot(c, Z) / (xr * l.W * 0.5f);
            l.p = P[base] + off; const u32 ax = m.aux[b]; l.mat = ax & 255; l.rnd = ax >> 16 & 255; l.dry = ax >> 24; l.tint = m.c[b] >> 8 & 255; F.leaf.push_back(l); return nt;
        }
        return 0;
    }
    int bladeAt(size_t t) {
        if (t + 7 > m.tris()) return 0;
        const u32 b = I(t, 0); static const u8 X[21] = {0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 7, 4, 7, 6, 6, 7, 8}; if (b + 9 > m.verts()) return 0;
        for (int k = 0; k < 21; k++) if (m.idx[t * 3 + (size_t)k] != b + X[k]) return 0;
        for (int q = 0; q < 4; q++) if (!near2(m.uv[b + (u32)q * 2], -1, q / 4.0f)) return 0;
        const Vec3* P = &m.p[b]; BladeRec g; const Vec3 c0 = (P[0] + P[1]) * 0.5f, c1 = (P[2] + P[3]) * 0.5f, c2 = (P[4] + P[5]) * 0.5f, s = P[1] - P[0]; g.w = len(s); g.h = len(c1 - c0) * 4;
        const Vec3 o = norm(Vec3(s.z, 0, -s.x)); const Vec3 d0 = c1 - c0, d1 = c2 - c1; g.yaw = atan2f(o.z, o.x); g.e0 = atan2f(dot(d0, o), d0.y); const f32 e1 = atan2f(dot(d1, o), d1.y); g.bend = (e1 - g.e0) / 0.22f;      // 每一段的傾角加 bend·(0.4 + t)·0.55
        g.p = c0 + off; g.mat = m.aux[b] & 255; g.rnd = m.aux[b] >> 16 & 255; g.tint = m.c[b] >> 8 & 255; F.blade.push_back(g); return 7;
    }
    int fuzzAt(size_t t) {
        const u32 b = I(t, 0); if (kindOf(m.aux[b] & 255) != K_MOSS) return 0;
        if (I(t, 1) != b + 1 || I(t, 2) != b + 2 || b + 3 > m.verts()) return 0;
        const Vec3 *P = &m.p[b], c = (P[0] + P[1]) * 0.5f; FuzzRec z; z.p = c + off; z.d = P[2] - c; z.w = len(P[1] - P[0]) * 0.5f; if (z.w > 0.01f || len(z.d) > 0.06f || z.w > len(z.d)) return 0;
        z.n = m.n[b]; z.mat = m.aux[b] & 255; z.c0 = m.c[b] & 255; for (int k = 0; k < 3; k++) z.c1[k] = m.c[b + 2] >> (8 * k) & 255; F.fuzz.push_back(z); return 1;
    }
    int tubeAt(size_t t) {                                                    // mkTube：一圈一圈，後面可能接兩個蓋子
        const u32 b = I(t, 0), nv = (u32)m.verts(); if (b + 6 > nv) return 0;
        const bool one = near2(m.uv[b], m.uv[b + 1].x, m.uv[b + 1].y);         // 整段同一個 uv（葉柄、草稈）
        int S = 0;
        if (one) { if (I(t, 1) != b + 1) return 0; S = (int)(I(t, 2) - b) - 1; } else { if (fabsf(m.uv[b].x) > 1e-5f || fabsf(m.uv[b].y) > 1e-5f) return 0; for (int s = 3; s <= 12; s++) if (b + (u32)s < nv && fabsf(m.uv[b + (u32)s].x - 1) < 1e-5f) { S = s + 1; break; } }
        if (S < 4 || S > 13) return 0;
        const int side = S - 1; size_t q = t; int n = 1;
        while (q + (size_t)side * 2 <= m.tris()) {                            // 一段管壁：side 個四邊形
            const u32 r = b + (u32)(n - 1) * (u32)S; bool ok = r + (u32)S * 2 <= nv;
            for (u32 i = 0; i < (u32)side && ok; i++) { const u32 a = r + i, e[6] = {a, a + 1, a + (u32)S + 1, a, a + (u32)S + 1, a + (u32)S}; for (int k = 0; k < 6; k++) ok &= m.idx[(q + i * 2) * 3 + (size_t)k] == e[k]; }
            if (!ok) break;
            q += (size_t)side * 2; n++;
        }
        if (n < 2) return 0;
        StemRec s; s.side = (u8)side; s.limb = limb; s.col = m.c[b]; s.aux = m.aux[b]; s.v = one ? m.uv[b].y : -1;
        for (int j = 0; j < n; j++) {
            const u32 r = b + (u32)(j * S); Vec3 c; for (int i = 0; i < side; i++) c += m.p[r + (u32)i]; c = c / (f32)side; f32 lo = 1e9f, hi = 0; for (int i = 0; i < side; i++) { const f32 d = len(m.p[r + (u32)i] - c); lo = mmin(lo, d); hi = mmax(hi, d); }
            if (hi > lo * 1.02f + 1e-6f || hi > 0.06f) return 0;                // 截面不是圓的（有樹皮起伏的樹幹）或太粗：當一般網格
            s.p.push_back(c + off); s.r.push_back(hi);
        }
        u32 cv = b + (u32)(n * S);                                             // 蓋子：中心一點、外圈 S 點、side 個三角形
        for (int e = 0; e < 2 && q + (size_t)side <= m.tris() && cv + (u32)S < nv; e++) { bool ok = true; for (u32 i = 0; i < (u32)side && ok; i++) ok = I(q + i, 0) == cv && I(q + i, 1) == cv + 1 + (e ? i : i + 1) && I(q + i, 2) == cv + 1 + (e ? i + 1 : i); if (!ok) break; q += (size_t)side; cv += (u32)S + 1; }
        F.stem.push_back(std::move(s)); return (int)(q - t);
    }
    int pinnaAt(size_t t) {                                                   // 蕨的羽片：一條窄帶，兩側每一節各兩片小裂片。頂點順序：l0 r0［裂片 4＋4］l1 r1 …
        const u32 nv = (u32)m.verts(); if (I(t, 0) < 2) return 0;
        const u32 b = I(t, 0) - 2; if (b + 12 > nv || !near2(m.uv[b], 0.15f, 0) || !near2(m.uv[b + 1], -0.15f, 0)) return 0;
        int T = 0; size_t q = t; std::vector<Vec3> c{(m.p[b] + m.p[b + 1]) * 0.5f};
        while (T < 16) {                                                      // 每一節：裂片 4 個三角形，再下一段窄帶 2 個
            const u32 r = b + (u32)T * 10; if (r + 12 > nv || q + 6 > m.tris() || fabsf(m.uv[r + 10].x - 0.15f) > 1e-4f) break;
            if (I(q + 4, 0) != r || I(q + 4, 1) != r + 1) break;
            q += 6; T++; c.push_back((m.p[r + 10] + m.p[r + 11]) * 0.5f);
        }
        if (T < 3) return 0;
        LeafRec l; l.shape = 4; l.limb = limb; l.stem = (u32)F.stem.size(); const Vec3 e = c.back() - c[0], a = c[(size_t)(T / 2)] - c[0]; const f32 y1 = (f32)(T / 2) / T; const Vec3 C = (a - e * y1) / (y1 * y1 - y1), D = e - C;
        const Vec3 wv = m.p[b] - m.p[b + 1]; l.L = len(D); const Vec3 Y = D / mmax(1e-9f, l.L); Vec3 X = norm(wv - Y * dot(wv, Y)), Z = cross(X, Y); if (dot(Z, m.n[b]) < 0) { X = -X; Z = -Z; }
        l.W = len(wv) / 0.16f; l.q = qbasis(X, Y, Z); l.curl = -2 * dot(C, Z) / l.L; l.fold = (f32)T; l.p = c[0] + off; const u32 ax = m.aux[b]; l.mat = ax & 255; l.rnd = ax >> 16 & 255; l.dry = ax >> 24; l.tint = m.c[b] >> 8 & 255;
        F.leaf.push_back(l); return (int)(q - t);
    }
    void run(Mesh& rest) {
        const size_t T = m.tris(); std::vector<u32> keep;
        for (size_t t = 0; t < T;) {
            int n = leafAt(t); if (!n) n = pinnaAt(t); if (!n) n = bladeAt(t); if (!n) n = tubeAt(t); if (!n && T - t > 0) n = fuzzAt(t);
            if (n) { t += (size_t)n; continue; }
            for (int k = 0; k < 3; k++) keep.push_back(I(t, k));
            t++;
        }
        if (keep.empty()) return;
        rest = m; rest.idx = std::move(keep); rest.compact(); for (auto& p : rest.p) p += off;
    }
};
}  // namespace

Foliage findFoliage(const Model& m) {
    Foliage F; F.rest.resize(m.parts.size() + 1); const Mesh* one = &m.mesh;
    for (size_t k = 0; k <= m.parts.size(); k++) { const Mesh& q = k ? m.parts[k - 1].mesh : *one; if (q.idx.empty()) continue; Scan s{q, m.mats, F, (u16)k, k ? m.parts[k - 1].pivot : Vec3()}; s.run(F.rest[k]); }
    // 只有管子，而且每一根都是六邊以上：那是繩子、欄杆、把手，不是植物（植物的細莖是三到五邊）。照一般網格減面、烘光，不要當成莖去抽稀
    bool man = F.leaf.empty() && F.blade.empty() && F.fuzz.empty() && !F.stem.empty(); for (auto& s : F.stem) man &= s.side >= 6;
    if (man) { F.stem.clear(); for (size_t k = 0; k <= m.parts.size(); k++) { F.rest[k] = k ? m.parts[k - 1].mesh : *one; if (k) for (auto& p : F.rest[k].p) p += m.parts[k - 1].pivot; } }
    return F;
}
void growLeaf(Mesh& m, const LeafRec& l) {
    if (l.shape > 3) return;
    const Vec3 X = rot(l.q, Vec3(1, 0, 0)), Y = rot(l.q, Vec3(0, 1, 0)), Z = rot(l.q, Vec3(0, 0, 1)); const u32 b = (u32)m.verts(), ax = l.mat | (u32)l.rnd << 16 | (u32)l.dry << 24, col = l.tint * 0x010101u;
    for (int k = 0; k < LEAF_NV[l.shape]; k++) {
        const f32 x = LEAF_UV[l.shape][k][0], y = LEAF_UV[l.shape][k][1], z = fabsf(x) * l.fold * l.W * 0.5f - l.curl * l.L * y * y * 0.5f;
        m.vert(l.p + Y * (y * l.L) + X * (x * l.W * 0.5f) + Z * z, norm(Z - X * (msign(x) * (fabsf(x) > 0.02f ? l.fold : 0) * 0.8f) + Y * (l.curl * y)), l.flat ? Vec2(0, 1) : Vec2(x, y), col, ax);
    }
    for (int k = 0; k < LEAF_NT[l.shape] * 3; k++) m.idx.push_back(b + LEAF_IX[l.shape][k]);
}
void growBlade(Mesh& m, const BladeRec& g) {
    const Vec3 o(cosf(g.yaw), 0, sinf(g.yaw)), s(-o.z, 0, o.x); Vec3 p = g.p; f32 e = g.e0; u32 pl = 0, pr = 0; const u32 ax = g.mat | (u32)g.rnd << 16, col = g.tint * 0x010101u;
    for (int q = 0; q <= 4; q++) {
        const f32 t = q / 4.0f, ww = g.w * 0.5f * (q == 4 ? 0 : 1 - 0.55f * t); const Vec3 d = Vec3(0, cosf(e), 0) + o * sinf(e), N = norm(cross(s, d));
        if (q == 4) { const u32 tp = m.vert(p, N, {0, 1}, col, ax); m.tri(pl, pr, tp); }
        else { const u32 l = m.vert(p - s * ww, norm(N - s * 0.5f), {-1, t}, col, ax), r = m.vert(p + s * ww, norm(N + s * 0.5f), {1, t}, col, ax); if (q) m.quad(pl, pr, r, l); pl = l; pr = r; }
        p += d * (g.h / 4); e += g.bend * (0.4f + t) * 0.55f;
    }
}

}  // namespace i2m
