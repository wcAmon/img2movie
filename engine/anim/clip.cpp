#include "clip.h"

namespace i2m {

bool WalkClip::load(const std::string& dir, const Skeleton& sk, f32 ss, std::string* err) {
    std::string a, b; if (!readFile(joinPath(dir, "local_rotations_xyzw.f32"), a) || !readFile(joinPath(dir, "root_positions.f32"), b)) { *err = "讀不到 " + dir + " 裡的 local_rotations_xyzw.f32 和 root_positions.f32"; return false; }
    int T = (int)(b.size() / 12); if (T < 60 || a.size() != (size_t)T * 30 * 16) { *err = dir + "：格數太少或大小不對"; return false; }
    const f32 *R = (const f32*)a.data(), *P = (const f32*)b.data(), LR = (sk.b[0].at.y - HUMAN_SOLE) / 1.010f; std::vector<Vec3> root((size_t)T); std::vector<Quat> q((size_t)T * 30);      // LR：這個人的腿是動作資料的幾倍長；骨盆的高度和步幅一起縮放
    for (int t = 0; t < T; t++) { root[(size_t)t] = Vec3(-P[t * 3], P[t * 3 + 1], -P[t * 3 + 2]) * LR; for (int j = 0; j < 30; j++) { const f32* s = R + (t * 30 + j) * 4; q[(size_t)(t * 30 + j)] = {-s[0], s[1], -s[2], s[3]}; } }                  // 面向 +Z → 面向 -Z
    // 正向運動學：腳踝、腳趾
    std::vector<Vec3> toe[2]; std::vector<Quat> fq[2]; for (int s = 0; s < 2; s++) { toe[s].resize((size_t)T); fq[s].resize((size_t)T); }
    for (int t = 0; t < T; t++) { std::vector<Xf> w(30); for (int j = 0; j < 30; j++) { int p = sk.b[(size_t)j].parent; Quat l = q[(size_t)(t * 30 + j)]; if (p < 0) w[0] = Xf(root[(size_t)t], l); else w[(size_t)j] = Xf(w[(size_t)p].pt(sk.b[(size_t)j].at - sk.b[(size_t)p].at), norm(w[(size_t)p].q * l)); } for (int s = 0; s < 2; s++) { toe[s][(size_t)t] = w[(size_t)(s ? HB_TOER : HB_TOEL)].p; fq[s][(size_t)t] = w[(size_t)(s ? HB_FOOTR : HB_FOOTL)].q; } }
    // 著地：腳趾速度小
    auto planted = [&](int s, int t) { if (t <= 0 || t >= T - 1) return false; Vec3 d = toe[s][(size_t)t + 1] - toe[s][(size_t)t - 1]; return len(xz(d)) * fps * 0.5f < 0.40f; };
    std::vector<int> mid; for (int t = 1; t < T; t++) if (planted(0, t) && !planted(0, t - 1)) { int e = t; while (e < T && planted(0, e)) e++; if (e - t > 6 && t > 24 && e < T - 24) mid.push_back((t + e) / 2); t = e; }
    if (mid.size() < 2) { *err = dir + "：找不到至少兩步完整的走路。走路線（path）只能用走路的片段，例如 stroll、walk；跑步、跳舞這些寫 at 和 motion，不要寫 path"; return false; }
    int t0 = mid.front(), t1 = mid.back(), per = (t1 - t0) / (int)(mid.size() - 1), n = t1 - t0;
    // 平滑的中心線（一個步幅的移動平均）
    std::vector<Vec3> c((size_t)T); for (int t = 0; t < T; t++) { int h = mmin(per / 2, mmin(t, T - 1 - t)); Vec3 m; for (int k = -h; k <= h; k++) m += root[(size_t)(t + k)]; c[(size_t)t] = m / (f32)(2 * h + 1); c[(size_t)t].y = 0; }
    Vec3 dir0 = norm(c[(size_t)t1] - c[(size_t)t0]); (void)dir0; std::vector<f32> s((size_t)T, 0.0f); for (int t = t0 + 1; t < T; t++) s[(size_t)t] = s[(size_t)t - 1] + dist(c[(size_t)t], c[(size_t)t - 1]); for (int t = t0 - 1; t >= 0; t--) s[(size_t)t] = s[(size_t)t + 1] - dist(c[(size_t)t], c[(size_t)t + 1]);
    auto tang = [&](int t) { int a2 = mmax(t0 - 10, t - per / 2), b2 = mmin(mmin(T - 1, t1 + 10), t + per / 2); return norm(c[(size_t)b2] - c[(size_t)a2]); };
    // 世界 → 路線座標（右, 高, 前）
    auto flat = [&](Vec3 p, int hint) { int bi = hint; f32 bd = 1e9f; for (int k = mmax(1, hint - 40); k < mmin(T - 1, hint + 40); k++) { f32 e = len2(xz(p) - c[(size_t)k]); if (e < bd) { bd = e; bi = k; } } Vec3 d = tang(bi), r = cross(d, Vec3(0, 1, 0)), v = xz(p) - c[(size_t)bi]; return Vec3(dot(v, r), p.y, s[(size_t)bi] + dot(v, d)); };
    auto unyaw = [&](int t) { return conj(qlook(tang(t))); };
    auto frameAt = [&](int t) { Frame F; F.s = s[(size_t)t]; Vec3 h = flat(root[(size_t)t], t); F.hip = Vec3(h.x, h.y, h.z - F.s); Quat u = unyaw(t); for (int j = 0; j < 30; j++) F.q[j] = q[(size_t)(t * 30 + j)]; F.hipQ = norm(u * F.q[0]); for (int k = 0; k < 2; k++) { F.toe[k] = flat(toe[k][(size_t)t], t); F.footQ[k] = norm(u * fq[k][(size_t)t]); F.plant[k] = planted(k, t) ? 1.0f : 0.0f; } return F; };
    std::vector<Frame> g; for (int t = t0; t <= t1; t++) g.push_back(frameAt(t)); f32 L = g.back().s - g[0].s, s0 = g[0].s;
    // 接縫：最後 10 格漸漸換成「上一輪開頭之前」的樣子
    const int B = 10; for (int k = 0; k < B; k++) { int i = n - B + k; if (t0 - B + k < 1) continue; Frame w = frameAt(t0 - B + k); f32 u = ease((k + 1.0f) / (B + 1)); Frame& e = g[(size_t)i]; e.s = mlerp(e.s, w.s + L, u); e.hip = lerp(e.hip, w.hip, u); e.hipQ = nlerp(e.hipQ, w.hipQ, u); for (int j = 0; j < 30; j++) e.q[j] = nlerp(e.q[j], w.q[j], u); for (int m = 0; m < 2; m++) { e.toe[m] = lerp(e.toe[m], w.toe[m] + Vec3(0, 0, L), u); e.footQ[m] = nlerp(e.footQ[m], w.footQ[m], u); } }
    g.pop_back();
    // 踩住的腳釘成同一點（環狀地找連續的著地段）
    f32 ground = 1e9f; for (auto& e : g) for (int m = 0; m < 2; m++) if (e.plant[m] > 0) ground = mmin(ground, e.toe[m].y);
    int N = (int)g.size(); for (int m = 0; m < 2; m++) {
        std::vector<Vec3> fix((size_t)N); int st = 0; while (st < N && g[(size_t)st].plant[m] > 0) st++; if (st == N) continue;
        for (int i = 0; i < N;) { int k = (st + i) % N; if (g[(size_t)k].plant[m] <= 0) { i++; continue; } int e = i; Vec3 sum; while (e < N && g[(size_t)((st + e) % N)].plant[m] > 0) { int z = (st + e) % N; Vec3 p = g[(size_t)z].toe[m]; if (z < k) p.z += L; sum += p; e++; } int cnt = e - i; if (cnt < 5) { for (int y = i; y < e; y++) g[(size_t)((st + y) % N)].plant[m] = 0; i = e; continue; } sum = sum / (f32)cnt; for (int y = i; y < e; y++) { int z = (st + y) % N; Vec3 p = sum; if (z < k) p.z -= L; fix[(size_t)z] = p - g[(size_t)z].toe[m]; fix[(size_t)z].y = ground - g[(size_t)z].toe[m].y; } i = e; }
        // 修正量在離地前後 5 格淡入淡出
        std::vector<Vec3> o((size_t)N); for (int i = 0; i < N; i++) { if (g[(size_t)i].plant[m] > 0) { o[(size_t)i] = fix[(size_t)i]; continue; } for (int k = 1; k <= 5; k++) { int a1 = (i + k) % N, b1 = (i - k + N) % N; if (g[(size_t)a1].plant[m] > 0) { o[(size_t)i] = fix[(size_t)a1] * (1 - ease(k / 6.0f)); break; } if (g[(size_t)b1].plant[m] > 0) { o[(size_t)i] = fix[(size_t)b1] * (1 - ease(k / 6.0f)); break; } } }
        for (int i = 0; i < N; i++) { g[(size_t)i].toe[m] += o[(size_t)i]; g[(size_t)i].toe[m].y = mmax(0.0f, g[(size_t)i].toe[m].y - ground); }
    }
    for (auto& e : g) { e.s = (e.s - s0) * ss; e.hip.z *= ss; for (int m = 0; m < 2; m++) e.toe[m].z = (e.toe[m].z - s0) * ss; }
    f = g; loop = L * ss; return true;
}
void WalkClip::at(f32 d, Sample& o) const {
    f32 lp = floorf(d / loop), x = d - lp * loop; int N = (int)f.size(), i = 0; { int lo = 0, hi = N; while (hi - lo > 1) { int m = (lo + hi) / 2; (f[(size_t)m].s <= x ? lo : hi) = m; } i = lo; }
    const Frame &a = f[(size_t)i], &b = f[(size_t)((i + 1) % N)]; f32 add = i + 1 == N ? loop : 0, u = msat((x - a.s) / mmax(1e-5f, b.s + add - a.s));
    o.hip = lerp(a.hip, b.hip, u); o.hip.z = -o.hip.z; o.hipQ = nlerp(a.hipQ, b.hipQ, u); for (int j = 0; j < 30; j++) o.q[j] = nlerp(a.q[j], b.q[j], u);
    for (int m = 0; m < 2; m++) { Vec3 p = lerp(a.toe[m], b.toe[m] + Vec3(0, 0, add), u); p.z = -(p.z - x); o.toe[m] = p; o.footQ[m] = nlerp(a.footQ[m], b.footQ[m], u); o.plant[m] = mlerp(a.plant[m], b.plant[m], u); }
}
}  // namespace i2m
