// 馬的雕塑。尺寸以肩高 1.52 公尺的騎乘馬為準；座標用 V(左右, 高, 前)：前方是 -Z。
#include "horse.h"

namespace i2m {
namespace {

inline Vec3 V(f32 x, f32 y, f32 f) { return {x, y, -f}; }
// 頭的座標：u 從頸後到鼻尖、v 往額頭那一面、x 左右
const Vec3 POLL = V(0, 1.605f, 1.035f), HU = norm(V(0, -0.800f, 0.600f)), HW = norm(V(0, 0.600f, 0.800f));
inline Vec3 H(f32 u, f32 v, f32 x) { return POLL + HU * u + HW * v + Vec3(x, 0, 0); }

struct Shape {
    Sculpt s; Loft body, neck, head; Vec3 np[5]; f32 ns[5];
    int root, sp1, chest, nk[3], hd, earB[2], scap[2], hum[2], rad[2], can[2], pas[2], hoof[2], fem[2], tib[2], canH[2], pasH[2], hoofH[2], tail[3], stir[2];

    void neckCoord(Vec3 p, f32& t, f32& v) const {                            // 沿脖子的位置、離中線多高（鬃毛那一側為正）
        f32 bd = 1e9f; Vec3 q(0, p.y, p.z); t = 0; v = 0;
        for (int i = 0; i < 4; i++) { Vec3 a = np[i], d = np[i + 1] - a; f32 L = len(d), u = dot(q - a, d) / (L * L), k = i == 0 ? mmin(u, 1.0f) : i == 3 ? mmax(u, 0.0f) : msat(u); Vec3 c = a + d * k; f32 e = len(q - c); if (e < bd) { bd = e; t = ns[i] + k * L; Vec3 up(0, -d.z / L, d.y / L); v = msign(dot(q - c, up)) * e; if (u < 0 || u > 1) v = dot(q - a, up); } }
    }
    Vec3 neckAt(f32 t, f32 v, f32 x) const { int i = 0; while (i < 3 && t > ns[i + 1]) i++; Vec3 d = np[i + 1] - np[i]; f32 L = len(d); return np[i] + d * ((t - ns[i]) / L) + Vec3(0, -d.z / L, d.y / L) * v + Vec3(x, 0, 0); }
    f32 dBody(Vec3 p) const { return body.dist(-p.z, p.y, p.x); }
    f32 dNeck(Vec3 p) const { f32 t, v; neckCoord(p, t, v); return neck.dist(t, v, p.x); }
    f32 dHead(Vec3 p) const { Vec3 q = p - POLL; return head.dist(dot(q, HU), dot(q, HW), p.x); }
    f32 trunk(Vec3 p) const {
        f32 d = dBody(p); f32 f = -p.z;
        if (f > 0.25f) { f32 n = dNeck(p); d = sd::smin(d, n, 0.13f); }
        if (f > 0.75f && p.y > 0.9f) d = sd::smin(d, dHead(p), 0.055f);
        return d;
    }
    static f32 headR(Vec3 p) { Vec3 q = p - POLL; return len(q - HU * dot(q, HU)); }                         // 離頭的中軸多遠
    f32 operator()(Vec3 p) const { return s.eval(p, trunk(p)) + 0.0012f * gnoise(p * 9.0f, 3); }
    void weights(Vec3 p, f32* w) const {
        thread_local std::vector<Sculpt::E> e; e.clear(); s.collect(p, e); f32 f = -p.z;
        { f32 a = -0.40f, b = -0.05f, c = 0.32f; if (f < b) e.push_back({dBody(p), root, sp1, msmooth(a, b, f), 0.035f}); else e.push_back({dBody(p), sp1, chest, msmooth(b, c, f), 0.035f}); }
        if (f > 0.35f) { f32 t, v; neckCoord(p, t, v); f32 d = neck.dist(t, v, p.x), L = ns[4]; int j0, j1; f32 k; if (t < L * 0.10f) { j0 = chest; j1 = nk[0]; k = msmooth(-L * 0.12f, L * 0.16f, t) ; } else if (t < L * 0.52f) { j0 = nk[0]; j1 = nk[1]; k = msmooth(L * 0.16f, L * 0.52f, t); } else { j0 = nk[1]; j1 = nk[2]; k = msmooth(L * 0.55f, L * 0.88f, t); } e.push_back({d, j0, j1, k, 0.035f}); }
        if (f > 0.8f) { Vec3 q = p - POLL; f32 u = dot(q, HU); e.push_back({dHead(p), nk[2], hd, msmooth(-0.02f, 0.10f, u), 0.025f}); }
        Sculpt::blend(e, w);
    }
    void build(Skeleton& k) {
        root = k.add("root", -1, V(0, 1.30f, -0.46f)); sp1 = k.add("spine", root, V(0, 1.33f, -0.10f)); chest = k.add("chest", sp1, V(0, 1.27f, 0.28f));
        nk[0] = k.add("neck1", chest, V(0, 1.22f, 0.60f)); nk[1] = k.add("neck2", nk[0], V(0, 1.385f, 0.79f)); nk[2] = k.add("neck3", nk[1], V(0, 1.515f, 0.925f)); hd = k.add("head", nk[2], H(0.01f, -0.015f, 0));
        const char* S[2] = {".R", ".L"};                                     // 0：+X，馬的右邊
        for (int i = 0; i < 2; i++) { f32 m = i ? -1.0f : 1.0f; earB[i] = k.add(std::string("ear") + S[i], hd, H(-0.005f, 0.060f, m * 0.050f)); }
        for (int i = 0; i < 2; i++) {
            f32 m = i ? -1.0f : 1.0f; std::string q = S[i];
            scap[i] = k.add("scapula" + q, chest, V(m * 0.10f, 1.40f, 0.45f)); hum[i] = k.add("humerus" + q, scap[i], V(m * 0.150f, 1.075f, 0.715f)); rad[i] = k.add("forearm" + q, hum[i], V(m * 0.160f, 0.925f, 0.495f)); can[i] = k.add("cannon" + q, rad[i], V(m * 0.150f, 0.500f, 0.515f)); pas[i] = k.add("pastern" + q, can[i], V(m * 0.143f, 0.165f, 0.500f)); hoof[i] = k.add("hoof" + q, pas[i], V(m * 0.143f, 0.058f, 0.560f));
        }
        for (int i = 0; i < 2; i++) {
            f32 m = i ? -1.0f : 1.0f; std::string q = S[i];
            fem[i] = k.add("femur" + q, root, V(m * 0.130f, 1.190f, -0.500f)); tib[i] = k.add("tibia" + q, fem[i], V(m * 0.180f, 0.920f, -0.345f)); canH[i] = k.add("cannonH" + q, tib[i], V(m * 0.152f, 0.595f, -0.705f)); pasH[i] = k.add("pasternH" + q, canH[i], V(m * 0.143f, 0.165f, -0.655f)); hoofH[i] = k.add("hoofH" + q, pasH[i], V(m * 0.143f, 0.058f, -0.592f));
        }
        tail[0] = k.add("tail1", root, V(0, 1.375f, -0.735f)); tail[1] = k.add("tail2", tail[0], V(0, 1.300f, -0.835f)); tail[2] = k.add("tail3", tail[1], V(0, 1.170f, -0.880f));
        for (int i = 0; i < 2; i++) stir[i] = k.add(i ? "stirrup.L" : "stirrup.R", chest, V(i ? -0.335f : 0.335f, 0.95f, 0.07f));
        // 軀幹：從臀尖到胸前
        body.s = {{-0.830f, 1.200f, 1.080f, 0.040f, 2, 2}, {-0.760f, 1.345f, 1.000f, 0.155f, 2, 2}, {-0.640f, 1.450f, 0.960f, 0.238f, 1.95f, 2}, {-0.470f, 1.502f, 0.945f, 0.276f, 1.85f, 2}, {-0.300f, 1.488f, 0.905f, 0.276f, 1.85f, 2.1f}, {-0.140f, 1.452f, 0.855f, 0.272f, 1.95f, 2.2f}, {0.010f, 1.428f, 0.815f, 0.285f, 2.0f, 2.2f}, {0.160f, 1.430f, 0.795f, 0.288f, 1.95f, 2.2f}, {0.300f, 1.462f, 0.790f, 0.268f, 1.75f, 2.1f}, {0.420f, 1.508f, 0.800f, 0.236f, 1.60f, 2.0f}, {0.520f, 1.500f, 0.815f, 0.212f, 1.60f, 2.0f}, {0.640f, 1.410f, 0.850f, 0.192f, 1.8f, 2}, {0.740f, 1.280f, 0.915f, 0.158f, 2, 2}, {0.815f, 1.150f, 1.000f, 0.070f, 2, 2}};
        np[0] = V(0, 1.150f, 0.480f); np[1] = V(0, 1.310f, 0.715f); np[2] = V(0, 1.445f, 0.870f); np[3] = V(0, 1.550f, 0.975f); np[4] = V(0, 1.615f, 1.040f); ns[0] = 0; for (int i = 0; i < 4; i++) ns[i + 1] = ns[i] + len(np[i + 1] - np[i]);
        f32 L = ns[4];
        neck.s = {{-0.10f, 0.285f, -0.300f, 0.150f, 1.7f, 2}, {L * 0.16f, 0.268f, -0.270f, 0.138f, 1.65f, 2}, {L * 0.42f, 0.224f, -0.222f, 0.112f, 1.6f, 2.1f}, {L * 0.68f, 0.176f, -0.176f, 0.092f, 1.65f, 2.1f}, {L * 0.90f, 0.124f, -0.146f, 0.080f, 1.8f, 2.2f}, {L * 1.05f, 0.074f, -0.115f, 0.066f, 2, 2.2f}};
        head.s = {{-0.045f, 0.030f, -0.060f, 0.035f, 2, 2}, {0.000f, 0.070f, -0.105f, 0.066f, 2, 2}, {0.060f, 0.096f, -0.142f, 0.080f, 2.1f, 2.1f}, {0.120f, 0.110f, -0.158f, 0.087f, 2.3f, 2.1f}, {0.185f, 0.113f, -0.150f, 0.088f, 2.6f, 2.1f}, {0.250f, 0.102f, -0.118f, 0.074f, 2.5f, 2.0f}, {0.330f, 0.086f, -0.082f, 0.059f, 2.3f, 2.0f}, {0.410f, 0.073f, -0.064f, 0.050f, 2.2f, 2.1f}, {0.480f, 0.066f, -0.058f, 0.050f, 2.2f, 2.2f}, {0.540f, 0.056f, -0.060f, 0.052f, 2.2f, 2.2f}, {0.580f, 0.042f, -0.054f, 0.047f, 2.1f, 2.1f}, {0.605f, 0.026f, -0.040f, 0.036f, 2, 2}, {0.622f, 0.006f, -0.020f, 0.016f, 2, 2}};
        for (int i = 0; i < 2; i++) {
            s.mirror = i ? -1.0f : 1.0f; s.sigma = 0.032f;
            // ── 前半身 ──
            s.ell(V(0.122f, 1.215f, 0.560f), Vec3(0.078f, 0.250f, 0.130f), 0.13f, scap[i], qx(-0.62f));                     // 肩胛
            s.ell(V(0.172f, 1.040f, 0.520f), Vec3(0.066f, 0.125f, 0.145f), 0.07f, hum[i], qx(0.35f));                       // 三頭肌
            s.ell(V(0.135f, 1.085f, 0.715f), Vec3(0.075f, 0.090f, 0.075f), 0.07f, hum[i]);                                  // 肩端
            s.ell(V(0.080f, 0.985f, 0.725f), Vec3(0.090f, 0.115f, 0.080f), 0.07f, chest);                                   // 胸肌
            s.sigma = 0.022f;
            s.cone(V(0.160f, 0.930f, 0.505f), V(0.152f, 0.560f, 0.515f), 0.078f, 0.044f, 0.05f, rad[i], rad[i]);
            s.ell(V(0.167f, 0.800f, 0.535f), Vec3(0.055f, 0.135f, 0.070f), 0.04f, rad[i]); s.ell(V(0.158f, 0.835f, 0.455f), Vec3(0.048f, 0.115f, 0.050f), 0.04f, rad[i]);
            s.sigma = 0.012f;
            s.ell(V(0.151f, 0.505f, 0.520f), Vec3(0.046f, 0.064f, 0.050f), 0.03f, can[i]); s.v.back().j0 = (i16)rad[i]; s.v.back().j1 = (i16)can[i];
            s.ell(V(0.151f, 0.505f, 0.475f), Vec3(0.026f, 0.034f, 0.026f), 0.02f, can[i]);                                  // 副腕骨
            s.cone(V(0.149f, 0.480f, 0.516f), V(0.143f, 0.195f, 0.508f), 0.0320f, 0.0285f, 0.025f, can[i]); s.cone(V(0.149f, 0.460f, 0.478f), V(0.143f, 0.200f, 0.468f), 0.0165f, 0.0190f, 0.022f, can[i]);
            s.ell(V(0.143f, 0.166f, 0.498f), Vec3(0.0400f, 0.044f, 0.0430f), 0.025f, pas[i]); s.ell(V(0.143f, 0.142f, 0.460f), Vec3(0.022f, 0.022f, 0.018f), 0.02f, pas[i]);
            s.cone(V(0.143f, 0.150f, 0.512f), V(0.143f, 0.078f, 0.552f), 0.0310f, 0.0400f, 0.02f, pas[i], hoof[i]); s.ell(V(0.143f, 0.080f, 0.548f), Vec3(0.0500f, 0.013f, 0.0530f), 0.02f, hoof[i], qx(-0.12f));
            // ── 後半身 ──
            s.sigma = 0.034f;
            s.ell(V(0.140f, 1.300f, -0.430f), Vec3(0.125f, 0.165f, 0.250f), 0.09f, root, qx(0.10f));                        // 臀中肌
            s.cone(V(0.150f, 1.195f, -0.500f), V(0.175f, 0.940f, -0.385f), 0.165f, 0.105f, 0.09f, fem[i], fem[i]);
            s.cone(V(0.120f, 1.240f, -0.680f), V(0.158f, 0.880f, -0.580f), 0.095f, 0.068f, 0.09f, fem[i], tib[i]);           // 臀尖到小腿後
            s.ell(V(0.176f, 0.935f, -0.330f), Vec3(0.062f, 0.075f, 0.060f), 0.05f, tib[i]); s.v.back().j0 = (i16)fem[i];
            s.sigma = 0.020f;
            s.cone(V(0.178f, 0.905f, -0.395f), V(0.155f, 0.625f, -0.690f), 0.088f, 0.042f, 0.05f, tib[i], tib[i]);
            s.ell(V(0.178f, 0.830f, -0.490f), Vec3(0.056f, 0.125f, 0.085f), 0.05f, tib[i], qx(-0.72f));
            s.cone(V(0.158f, 0.800f, -0.640f), V(0.152f, 0.660f, -0.758f), 0.026f, 0.0170f, 0.03f, tib[i]);                  // 跟腱
            s.sigma = 0.013f;
            s.ell(V(0.152f, 0.655f, -0.755f), Vec3(0.026f, 0.036f, 0.026f), 0.022f, canH[i]); s.ell(V(0.152f, 0.590f, -0.703f), Vec3(0.043f, 0.070f, 0.055f), 0.03f, canH[i]); s.v.back().j0 = (i16)tib[i];
            s.cone(V(0.151f, 0.560f, -0.700f), V(0.143f, 0.195f, -0.656f), 0.0350f, 0.0300f, 0.03f, canH[i]); s.cone(V(0.151f, 0.600f, -0.752f), V(0.143f, 0.200f, -0.698f), 0.0170f, 0.0195f, 0.025f, canH[i]);
            s.ell(V(0.143f, 0.166f, -0.656f), Vec3(0.0410f, 0.045f, 0.0440f), 0.025f, pasH[i]); s.ell(V(0.143f, 0.142f, -0.696f), Vec3(0.022f, 0.022f, 0.018f), 0.02f, pasH[i]);
            s.cone(V(0.143f, 0.150f, -0.642f), V(0.143f, 0.078f, -0.604f), 0.0315f, 0.0395f, 0.02f, pasH[i], hoofH[i]); s.ell(V(0.143f, 0.080f, -0.606f), Vec3(0.0490f, 0.013f, 0.0520f), 0.02f, hoofH[i], qx(-0.12f));
            // ── 頭 ──
            s.sigma = 0.02f;
            Quat hq = qbasis(Vec3(1, 0, 0), HW, HU);                                                                          // 頭的座標軸：x 左右、y＝v、z＝u
            s.ell(H(0.135f, -0.060f, 0.060f), Vec3(0.030f, 0.088f, 0.098f), 0.035f, hd, hq);                                 // 腮
            s.cone(H(0.205f, 0.012f, 0.088f), H(0.345f, 0.016f, 0.056f), 0.014f, 0.007f, 0.030f, hd);                       // 面嵴
            s.ell(H(0.150f, 0.066f, 0.076f), Vec3(0.021f, 0.018f, 0.044f), 0.034f, hd, hq);                                  // 眉骨
            s.ell(H(0.178f, 0.046f, 0.081f), Vec3(0.024f, 0.028f, 0.034f), 0.018f, hd, hq);                                  // 眼瞼
            s.ell(H(0.184f, 0.045f, 0.108f), Vec3(0.019f, 0.0145f, 0.0250f), 0.007f, hd, hq); s.cut();
            s.ell(H(0.115f, 0.075f, 0.078f), Vec3(0.022f, 0.020f, 0.034f), 0.028f, hd, hq); s.cut();                        // 顳窩
            s.ell(H(0.545f, 0.022f, 0.040f), Vec3(0.017f, 0.028f, 0.034f), 0.020f, hd, hq);                                  // 鼻翼
            s.ell(H(0.552f, 0.018f, 0.056f), Vec3(0.017f, 0.0125f, 0.0195f), 0.009f, hd, hq * qx(0.5f)); s.cut();
            s.cone(H(0.600f, -0.026f, 0.000f), H(0.560f, -0.030f, 0.040f), 0.0035f, 0.0035f, 0.008f, hd); s.cut(); s.cone(H(0.560f, -0.030f, 0.040f), H(0.485f, -0.026f, 0.056f), 0.0035f, 0.0030f, 0.008f, hd); s.cut();
            s.ell(H(0.545f, -0.050f, 0.010f), Vec3(0.027f, 0.022f, 0.034f), 0.022f, hd, hq);                                 // 下唇
            s.ell(H(0.592f, 0.000f, 0.014f), Vec3(0.032f, 0.031f, 0.027f), 0.020f, hd, hq);                                 // 下巴
            // 尾根
            s.sigma = 0.02f; if (!i) { s.cone(V(0, 1.375f, -0.715f), V(0, 1.300f, -0.835f), 0.046f, 0.034f, 0.05f, tail[0], tail[1]); s.cone(V(0, 1.300f, -0.835f), V(0, 1.150f, -0.885f), 0.034f, 0.018f, 0.02f, tail[1], tail[2]); }
        }
    }
};
// 耳朵：一片捲起來的葉形殼
Mesh earMesh(const Shape& S, int side) {
    f32 m = side ? -1.0f : 1.0f; Vec3 b = H(-0.012f, 0.052f, m * 0.050f), ax = norm(H(-0.10f, 0.135f, m * 0.034f) - H(0, 0, 0)), fw = norm(HU * 0.35f + HW * 0.75f + Vec3(m * 0.55f, 0, 0)); fw = norm(fw - ax * dot(fw, ax)); f32 L = 0.158f;
    auto f = [&](Vec3 p) {
        Vec3 q = p - b; f32 h = dot(q, ax), t = h / L; Vec3 r = q - ax * h; f32 a = dot(r, fw), c = dot(r, norm(cross(ax, fw)));
        f32 R = lutSmooth({{-0.2f, 0.024f}, {0.0f, 0.0250f}, {0.22f, 0.0305f}, {0.45f, 0.0315f}, {0.70f, 0.0235f}, {0.88f, 0.0115f}, {1.0f, 0.0015f}}, t); f32 cv = 0.020f * sq(msat(t)) - 0.010f * t;    // 耳尖往內彎
        f32 o = len(Vec2((a - cv) * 1.05f, c)) - R; o = mmax(o, mmax(h - L, -0.03f - h));
        f32 in = len(Vec2((a - cv - 0.0135f * msat(t * 5 - 0.2f)) * 0.95f, c * (1.12f))) - R * 0.80f * msat(t * 4 - 0.25f);
        return sd::smax(o, -in, 0.004f);
    };
    Box3 bb; bb.add(b - ax * 0.03f); bb.add(b + ax * L); bb = bb.grow(0.045f); SdfOpt o; o.h = 0.0032f; o.lip = 1.4f; Mesh e = meshSdf(f, bb, o);
    for (size_t i = 0; i < e.p.size(); i++) {
        Vec3 q = e.p[i] - b; f32 t = dot(q, ax) / L; Vec3 r = q - ax * (t * L); bool in = dot(e.n[i], norm(fw)) > 0.1f && len(r) < 0.024f; f32 ed = msmooth(0.74f, 0.98f, t);
        e.c[i] = packRgba(lerp(in ? srgb(0x33201a) : srgb(0x54290f), srgb(0x120d0b), ed * 0.9f)); e.uv[i] = octEnc(norm(ax - e.n[i] * dot(ax, e.n[i]) + Vec3(1e-4f, 0, 0))); e.aux[i] = 0;
    }
    e.skin.assign(e.p.size(), Skin4()); for (size_t i = 0; i < e.p.size(); i++) { f32 t = dot(e.p[i] - b, ax) / L, k = msmooth(-0.12f, 0.12f, t); Skin4 s; s.j[0] = (u16)S.earB[side]; s.w[0] = k; s.j[1] = (u16)S.hd; s.w[1] = 1 - k; s.j[2] = s.j[3] = s.j[0]; e.skin[i] = s; }
    return e;
}
Mesh hoofMesh(const Shape& S, int leg, u32 mat) {                             // leg：0 左前 1 右前 2 左後 3 右後
    bool hind = leg >= 2; f32 m = leg & 1 ? -1.0f : 1.0f, f0 = hind ? -0.560f : 0.596f, x0 = m * 0.143f, R = hind ? 0.0595f : 0.0625f, T = 0.084f;
    auto f = [&](Vec3 p) {
        f32 y = p.y, fc = f0 - y * 0.62f, r = R - y * 0.165f, a = p.x - x0, b = -p.z - fc; f32 e = b < 0 ? 0.92f : 1.06f; f32 d = len(Vec2(a, b / e)) - r;
        d = sd::smax(d, -b - r * 0.86f, 0.012f);
        f32 top = y - T + 0.10f * (b < 0 ? -b * 0.35f : 0); d = sd::smax(d, top, 0.006f); d = sd::smax(d, -y, 0.004f);
        return d + 0.0006f * sinf(y * 900);
    };
    Box3 bb; bb.add(Vec3(x0, 0, -f0)); bb = bb.grow(0.09f); bb.lo.y = -0.004f; bb.hi.y = 0.10f; bb.lo.z -= 0.0f; bb.hi.z += 0.05f; SdfOpt o; o.h = 0.0042f; o.lip = 1.3f; Mesh h = meshSdf(f, bb, o);
    for (size_t i = 0; i < h.p.size(); i++) { h.c[i] = packRgba(Vec3(mlerp(1.0f, 0.70f, msmooth(0.03f, 0.08f, h.p[i].y)))); h.aux[i] = packAux(mat); }
    Skin4 s; s.j[0] = s.j[1] = s.j[2] = s.j[3] = (u16)(hind ? S.hoofH[leg & 1] : S.hoof[leg & 1]); h.skin.assign(h.p.size(), s); return h;
}
}  // namespace

bool buildHorse(GenCtx& c, const Json& j, HorseBuild& B, const std::string& where) {
    Model& M = B.m; Shape S; S.build(M.skel); int nb = (int)M.skel.b.size();
    u32 coat = c.slot(M, j.str("coat", "coat"), where), hoofM = c.slot(M, j.str("hoof", "hoof"), where), lea = c.slot(M, j.str("tack", "leather"), where), pad = c.slot(M, j.str("blanket", "wool"), where), iron = c.slot(M, j.str("metal", "iron"), where), eyeM = c.slot(M, "horseEye", where);
    Vec3 body = j.color("color", srgb(0x6b3a1d)), dark = j.color("points", srgb(0x15100e)), light = j.color("light", srgb(0x8c532e)), muz = j.color("muzzle", srgb(0x2b211e));
    f32 h = j.f("detail", 0.0085f);
    SdfFn F = [&](Vec3 p) { return S(p); };
    // 身體：頭以外粗一點、頭細一點，兩塊重疊一公分
    Box3 bb; bb.add(Vec3(-0.36f, 0.05f, -1.62f)); bb.add(Vec3(0.36f, 1.80f, 0.95f)); SdfOpt o; o.h = h; o.lip = 1.25f; f32 cut = 0.045f; auto hu = [&](Vec3 p) { return dot(p - POLL, HU) + 0.45f * dot(p - POLL, HW); };
    Mesh m = meshSdf([&](Vec3 p) { return mmax(S(p), mmin(hu(p) - cut - 0.01f, 0.23f - Shape::headR(p))); }, bb, o);
    m.removeTris([&](Vec3 p, Vec3 n) { return fabsf(hu(p) - cut - 0.01f) < 0.006f && Shape::headR(p) < 0.22f && dot(n, HU) > 0.6f; });
    Box3 hb; hb.add(H(-0.12f, 0.16f, 0.13f)); hb.add(H(0.64f, 0.10f, -0.13f)); hb.add(H(0.64f, -0.10f, 0)); hb.add(H(0.0f, -0.24f, 0)); SdfOpt q = o; q.h = h * 0.42f; q.lip = 1.35f;
    Mesh hm = meshSdf([&](Vec3 p) { return mmax(S(p), cut - 0.01f - hu(p)); }, hb, q);
    hm.removeTris([&](Vec3 p, Vec3 n) { return fabsf(hu(p) - cut + 0.01f) < 0.005f && dot(n, HU) < -0.6f; });
    m.append(hm);
    setWeights(m, nb, [&](Vec3 p, f32* w) { S.weights(p, w); });
    smoothWeights(m, 3);
    // 毛色與順毛方向
    parallelFor(m.p.size(), [&](size_t i) {
        Vec3 p = m.p[i], n = m.n[i]; f32 f = -p.z; Vec3 g = p - POLL; f32 u = dot(g, HU), v = dot(g, HW); bool isHead = f > 0.85f && u > 0.0f && Shape::headR(p) < 0.225f;
        f32 nz = fbm(p * 4.5f, 3, 8);
        Vec3 col = lerp(body, light, msat(0.55f * msmooth(0.2f, -0.9f, n.y) + 0.35f * nz)); col = lerp(col, body * 0.55f, msat(0.6f * msmooth(0.5f, 1.0f, n.y) + 0.2f * nz) * (isHead ? 0.3f : 1));
        f32 leg = 0;
        if (p.y < 0.80f && !isHead) leg = f > 0 ? msmooth(0.70f, 0.50f, p.y + 0.06f * nz) : msmooth(0.76f, 0.56f, p.y + 0.06f * nz);
        if (isHead) { leg = mmax(leg, msmooth(0.40f, 0.545f, u + 0.03f * nz) * 0.93f); f32 e = len(p - H(0.182f, 0.045f, msign(p.x) * 0.095f)); leg = mmax(leg, 0.78f * msmooth(0.050f, 0.024f, e)); }
        col = lerp(col, isHead && u > 0.35f ? muz : dark, leg);
        if (isHead && v > 0.05f) { f32 s = fabsf(p.x + 0.003f) * 1.0f + fabsf(u - 0.165f) * 0.36f + 0.005f * nz; col = lerp(col, srgb(0xd8cdbf), msmooth(0.0165f, 0.0095f, s)); f32 st = fabsf(p.x + 0.004f * sinf(u * 40)); if (u > 0.16f && u < 0.27f) col = lerp(col, srgb(0xcabcae), 0.8f * msmooth(0.0055f, 0.002f, st)); }
        if (isHead) { f32 nd = len((p - H(0.552f, 0.018f, msign(p.x) * 0.050f)) * Vec3(1, 1, 1)); col = lerp(col, srgb(0x0c0807), msmooth(0.020f, 0.012f, nd)); }
        m.c[i] = packRgba(col);
        Vec3 T = isHead ? HU : f > 0.62f && p.y > 1.12f ? Vec3(0, -0.75f, 0.66f) : p.y < 0.88f ? Vec3(0, -1, 0.12f) : Vec3(0, -0.42f + 0.25f * msmooth(1.2f, 1.45f, p.y), 0.9f); T = norm(T - n * dot(T, n)); m.uv[i] = octEnc(T); m.aux[i] = packAux(coat);
    }, 256);
    M.mesh.append(m);
    for (int i = 0; i < 2; i++) { Mesh e = earMesh(S, i); e.setMat(coat); M.mesh.append(e); }
    for (int i = 0; i < 4; i++) M.mesh.append(hoofMesh(S, i, hoofM));
    auto rigid = [&](Mesh& q, int bone) { Skin4 s; s.j[0] = s.j[1] = s.j[2] = s.j[3] = (u16)bone; q.skin.assign(q.p.size(), s); };
    auto bodySkin = [&](Mesh& q) { setWeights(q, nb, [&](Vec3 p, f32* w) { S.weights(toSurface(F, p, 0, 4), w); }); };
    // 眼睛
    for (int i = 0; i < 2; i++) {
        f32 s = i ? -1.0f : 1.0f; Vec3 at = H(0.183f, 0.044f, s * 0.0770f); Mesh e = mkSphere(0.0252f, 32, 24); Vec3 look = norm(Vec3(s * 1.0f, 0, 0) + HU * 0.30f + HW * 0.15f); Quat r = qbetween(Vec3(0, 1, 0), look);
        for (size_t k = 0; k < e.p.size(); k++) { Vec3 d = norm(e.p[k]); e.uv[k] = {acosf(mclamp(d.y, -1.0f, 1.0f)), atan2f(d.z, d.x) / TAU + 0.5f}; e.p[k] = at + rot(r, e.p[k]); e.n[k] = rot(r, e.n[k]); e.c[k] = packRgba(Vec3(1)); e.aux[k] = packAux(eyeM); }
        rigid(e, S.hd); M.mesh.append(e); M.marks[i ? "eye.L" : "eye.R"] = {S.hd, at + look * 0.025f};
    }
    M.marks["head"] = {S.hd, H(0.22f, 0.02f, 0)}; M.marks["muzzle"] = {S.hd, H(0.56f, 0, 0)}; M.marks["poll"] = {S.hd, H(0, 0.06f, 0)}; M.marks["withers"] = {S.chest, V(0, 1.50f, 0.42f)}; M.marks["back"] = {S.sp1, V(0, 1.42f, 0)}; M.marks["chest"] = {S.chest, V(0, 1.05f, 0.80f)};
    M.marks["hoof.FR"] = {S.hoof[0], V(0.143f, 0, 0.59f)}; M.marks["hoof.FL"] = {S.hoof[1], V(-0.143f, 0, 0.59f)}; M.marks["hoof.HR"] = {S.hoofH[0], V(0.143f, 0, -0.565f)}; M.marks["hoof.HL"] = {S.hoofH[1], V(-0.143f, 0, -0.565f)};

    if (j.boolean("saddle", true)) {
        Vec3 L1(1.0f, 1, 1), L2(1.35f, 1.25f, 1.15f); (void)L2;
        // 鞍墊：編織的毯子，比鞍座大一圈；兩頭各有兩道深色條、下緣有流蘇
        { const f32 F0 = 0.365f, F1 = -0.360f, A = 1.36f; auto at = [&](f32 u, f32 v) { f32 f = mlerp(F0, F1, u), a = mlerp(-1, 1, v) * (A + 0.035f * sinf(u * 9)); return V(sinf(a) * 0.40f, 1.12f + cosf(a) * 0.40f, f); };
          const int NU = 56, NV = 100; Mesh bl = patch(F, NU, NV, at, 0.004f, 0.015f, pad, Vec3(1)); for (size_t i = 0; i < bl.p.size(); i++) { f32 u = (f32)(i % (size_t)(NU + 1)) / NU, e = mmin(u, 1 - u); f32 k = msmooth(0.012f, 0.0f, fabsf(e - 0.085f) - 0.014f) + msmooth(0.008f, 0.0f, fabsf(e - 0.145f) - 0.005f); bl.c[i] = packRgba(lerp(Vec3(1), Vec3(0.42f, 0.34f, 0.32f), msat(k))); } bodySkin(bl); M.mesh.append(bl);
          Rng fr(77); Mesh fg; for (int s = 0; s < 2; s++) for (int i = 0; i < 150; i++) { f32 u = (i + 0.2f + 0.6f * fr.f()) / 150, L = fr.range(0.024f, 0.036f), dv = L / (0.8f * A); f32 v0 = s ? 1.0f : 0.0f, g = s ? 1.0f : -1.0f; std::vector<Vec3> q; for (int k = 0; k <= 3; k++) { f32 t = k / 3.0f; q.push_back(toSurface(F, at(msat(u + 0.004f * t * fr.sgn()), v0 + g * dv * t - g * 0.004f), 0.010f - 0.004f * t)); } Mesh t = mkTube(q, {0.0016f, 0.0021f, 0.0018f, 0.0010f}, 4, false); t.setMat(pad); t.setColor(Vec3(0.92f)); for (size_t z = 0; z < t.uv.size(); z++) t.uv[z] = {u, t.uv[z].y}; fg.append(t); } bodySkin(fg); M.mesh.append(fg); }
        // 鞍座
        auto seat = [&](Vec3 p) {
            f32 b = S(p), f = -p.z, d = sd::smax(b - 0.062f, mmax(fabsf(f - 0.015f) - 0.225f, fabsf(p.x) - 0.155f + 0.12f * sq((f - 0.02f) / 0.23f)), 0.045f);
            Vec3 q = p - V(0, 1.532f, -0.198f); q = rot(qx(-0.42f), q); f32 ca = sd::ell(q + Vec3(0, 0, -0.9f * q.x * q.x), Vec3(0.172f, 0.090f, 0.021f)); d = sd::smin(d, ca, 0.060f);
            f32 rim = fabsf(ca + 0.002f); (void)rim;
            d = sd::smin(d, sd::ell(p - V(0, 1.520f, 0.222f), Vec3(0.128f, 0.066f, 0.052f)), 0.075f);
            f32 seatDip = sd::ell(p - V(0, 1.668f, 0.005f), Vec3(0.26f, 0.150f, 0.190f)); d = sd::smax(d, -seatDip, 0.06f);
            d = sd::smin(d, sd::cone(p, V(0, 1.565f, 0.240f), V(0, 1.622f, 0.264f), 0.028f, 0.0215f), 0.026f); d = sd::smin(d, sd::ell(rot(qx(0.30f), p - V(0, 1.637f, 0.270f)), Vec3(0.042f, 0.0140f, 0.044f)), 0.012f);
            return sd::smax(d, 0.018f - b, 0.010f);
        };
        Box3 sb; sb.add(V(-0.24f, 1.25f, -0.34f)); sb.add(V(0.24f, 1.72f, 0.36f)); SdfOpt so; so.h = 0.0055f; so.lip = 1.4f; Mesh st = meshSdf(seat, sb, so);
        for (size_t i = 0; i < st.p.size(); i++) { Vec3 p = st.p[i]; f32 w = msat(0.35f * msmooth(0.6f, 1.0f, st.n[i].y) + 0.9f * msmooth(1.622f, 1.650f, p.y) + 0.4f * fbm(p * 9, 3, 4)); st.c[i] = packRgba(L1); st.aux[i] = packAux(lea, w * 0.6f); st.uv[i] = {p.x, p.z}; }
        bodySkin(st); for (auto& s : st.skin) { s.j[0] = (u16)S.chest; s.j[1] = (u16)S.sp1; s.j[2] = s.j[3] = s.j[0]; s.w[0] = 0.55f; s.w[1] = 0.45f; s.w[2] = s.w[3] = 0; }
        M.mesh.append(st);
        for (int i = 0; i < 2; i++) {
            f32 s = i ? -1.0f : 1.0f;
            // 側片：上寬下窄、下緣圓
            Mesh fl = patch(F, 26, 34, [&](f32 u, f32 v) { f32 w = mlerp(0.360f, 0.200f, msmooth(0.0f, 0.75f, v)), cf = mlerp(0.035f, 0.090f, v), rd = v > 0.86f ? sqrtf(mmax(0.0f, 1 - sq((v - 0.86f) / 0.15f))) : 1; f32 f = cf + (0.5f - u) * w * (0.35f + 0.65f * rd), a = mlerp(0.52f, 1.86f, v); return V(s * sinf(a) * 0.42f, 1.12f + cosf(a) * 0.40f, f); }, 0.024f, 0.006f, lea, L1); bodySkin(fl); M.mesh.append(fl);
            // 小側墊（鞍座旁邊的圓片）
            Mesh jk = patch(F, 18, 14, [&](f32 u, f32 v) { f32 a0 = u * TAU, r = 1; (void)a0; (void)r; f32 e = sqrtf(mmax(0.02f, 1 - sq(2 * u - 1))); f32 a = 0.50f + 0.42f * v * e; return V(s * sinf(a) * 0.42f, 1.12f + cosf(a) * 0.40f, mlerp(0.20f, -0.16f, u)); }, 0.031f, 0.006f, lea, L1); bodySkin(jk); M.mesh.append(jk);
            // 鐙帶與馬鐙
            std::vector<Vec3> sp; for (int k = 0; k <= 5; k++) { f32 y = mlerp(1.36f, 0.95f, k / 5.0f); sp.push_back(toSurface(F, V(s * 0.40f, y, 0.075f), 0.034f)); }
            Vec3 lo = sp.back(); lo.x = s * mmax(fabsf(lo.x), 0.318f); StrapOpt so2; so2.width = 0.030f; so2.thick = 0.005f; so2.mat = lea; so2.snap = false; so2.color = L1;
            for (int k = 1; k <= 3; k++) sp.push_back(lo + Vec3(s * 0.004f * k, -0.065f * k, 0)); Vec3 top = sp.back();
            Mesh ls = strap(F, sp, so2); setWeights(ls, nb, [&](Vec3 p, f32* w) { f32 k = msmooth(1.02f, 0.92f, p.y); S.weights(toSurface(F, p, 0, 4), w); for (int z = 0; z < nb; z++) w[z] *= 1 - k; w[S.stir[i]] += k * 2; }); M.mesh.append(ls);
            { Vec3 bq = lerp(sp[3], sp[4], 0.4f); Mesh bk = mkTube({bq + Vec3(s * 0.007f, 0.022f, -0.019f), bq + Vec3(s * 0.007f, 0.022f, 0.019f), bq + Vec3(s * 0.007f, -0.022f, 0.019f), bq + Vec3(s * 0.007f, -0.022f, -0.019f), bq + Vec3(s * 0.007f, 0.022f, -0.019f)}, {0.003f, 0.003f, 0.003f, 0.003f, 0.003f}, 6); bk.setMat(iron); bodySkin(bk); M.mesh.append(bk); }
            std::vector<Vec3> ip; const f32 O[13][2] = {{0, 0}, {0.020f, -0.006f}, {0.036f, -0.030f}, {0.049f, -0.070f}, {0.058f, -0.112f}, {0.056f, -0.128f}, {0, -0.132f}, {-0.056f, -0.128f}, {-0.058f, -0.112f}, {-0.049f, -0.070f}, {-0.036f, -0.030f}, {-0.020f, -0.006f}, {0, 0}};
            for (auto& e : O) ip.push_back(top + Vec3(0, e[1] + 0.012f, e[0])); std::vector<Vec3> id; for (int k = 0; k <= 60; k++) id.push_back(sampleCurve(ip, k / 60.0f)); Mesh si = mkTube(id, std::vector<f32>(id.size(), 0.0062f), 8); si.setMat(iron); rigid(si, S.stir[i]); M.mesh.append(si);
            Mesh tr = mkBox(Vec3(0.034f, 0.010f, 0.108f)); tr.transform(mtrs(top + Vec3(0, -0.118f, 0))); tr.setMat(iron); rigid(tr, S.stir[i]); M.mesh.append(tr); M.marks[i ? "stirrup.L" : "stirrup.R"] = {S.stir[i], top + Vec3(0, -0.12f, 0)};
            // 鞍袋：鼓鼓的皮袋＋蓋子＋扣帶
            auto rb = [](Vec2 a, Vec2 hh, f32 r) { Vec2 z(fabsf(a.x) - hh.x + r, fabsf(a.y) - hh.y + r); return mmin(mmax(z.x, z.y), 0.0f) + len(Vec2(mmax(z.x, 0.0f), mmax(z.y, 0.0f))) - r; };
            auto bag = [&](Vec3 p) { f32 b = S(p), a = atan2f(s * p.x, p.y - 1.12f), y = (a - 1.36f) * 0.40f, f = -p.z + 0.265f; if (s * p.x < 0.05f) return 0.1f; f32 e = rb({f, y}, {0.128f, 0.128f}, 0.050f); f32 bul = 0.088f - 0.030f * sq(f / 0.128f) - 0.024f * sq((y - 0.03f) / 0.128f); f32 d = sd::smax(sd::smax(b - bul, 0.020f - b, 0.02f), e, 0.034f); f32 fe = rb({f, y + 0.050f}, {0.134f, 0.088f}, 0.055f); f32 fd = sd::smax(sd::smax(b - bul - 0.0065f, bul - 0.002f - b, 0.003f), fe, 0.006f); return mmin(d, fd) + 0.0012f * gnoise(p * 28, 5); };
            Box3 gb; gb.add(V(s * 0.05f, 0.88f, -0.46f)); gb.add(V(s * 0.46f, 1.48f, -0.08f)); SdfOpt go; go.h = 0.0062f; go.lip = 1.7f; Mesh bg = meshSdf(bag, gb, go);
            for (size_t k = 0; k < bg.p.size(); k++) { Vec3 p = bg.p[k]; f32 a = atan2f(s * p.x, p.y - 1.12f), y = (a - 1.36f) * 0.40f, ef = msmooth(0.026f, 0.040f, y) * msmooth(0.05f, 0.041f, y); bg.c[k] = packRgba(Vec3(1.55f, 1.4f, 1.25f) * 0.62f); bg.aux[k] = packAux(lea, msat(0.35f + 0.4f * fbm(p * 8, 3, 6) + 0.5f * ef)); } bodySkin(bg); M.mesh.append(bg);
            SdfFn G = [&, bag](Vec3 p) { return bag(p); };
            for (int k = -1; k <= 1; k += 2) { StrapOpt z; z.width = 0.020f; z.thick = 0.004f; z.off = 0.001f; z.mat = lea; std::vector<Vec3> zp; for (int e = 0; e <= 5; e++) { f32 a = 1.36f + mlerp(-0.30f, 0.27f, e / 5.0f); zp.push_back(V(s * sinf(a) * 0.45f, 1.12f + cosf(a) * 0.45f, -0.265f + k * 0.062f)); } Mesh zz = strap(G, zp, z); bodySkin(zz); M.mesh.append(zz); Vec3 bq = toSurface(G, zp[4], 0.005f); Mesh bk = mkTube({bq + Vec3(0, 0.013f, -0.013f), bq + Vec3(0, 0.013f, 0.013f), bq + Vec3(0, -0.013f, 0.013f), bq + Vec3(0, -0.013f, -0.013f), bq + Vec3(0, 0.013f, -0.013f)}, std::vector<f32>(5, 0.0022f), 5); bk.setMat(iron); bodySkin(bk); M.mesh.append(bk); }
            // 鞍上垂下的細繩
            for (int k = 0; k < 2; k++) { std::vector<Vec3> tp; for (int e = 0; e <= 6; e++) tp.push_back(toSurface(F, V(s * 0.42f, 1.16f - 0.052f * e, -0.115f - 0.02f * k - 0.012f * sinf(e * 1.3f + k)), 0.030f + (e < 1 ? 0.03f : 0.008f))); StrapOpt z; z.width = 0.007f; z.thick = 0.003f; z.mat = lea; z.snap = false; Mesh t2 = strap(F, tp, z); bodySkin(t2); M.mesh.append(t2); }
        }
        // 肚帶、胸帶
        { std::vector<Vec3> p; for (int k = 0; k < 16; k++) { f32 a = TAU * k / 16; p.push_back(V(sinf(a) * 0.45f, 1.12f + cosf(a) * 0.45f, 0.275f + 0.03f * (1 - cosf(a)) * 0.5f)); } StrapOpt z; z.width = 0.075f; z.thick = 0.007f; z.off = 0.002f; z.closed = true; z.mat = lea; z.step = 0.016f; Mesh g = strap(F, p, z); g.removeTris([&](Vec3 q, Vec3) { return q.y > 1.22f; }); bodySkin(g); M.mesh.append(g); }
        { StrapOpt z; z.width = 0.034f; z.thick = 0.006f; z.off = 0.002f; z.mat = lea; Vec3 cc = toSurface(F, V(0, 1.02f, 0.90f), 0.006f); Mesh a = strap(F, {V(0.30f, 1.355f, 0.235f), V(0.32f, 1.285f, 0.36f), V(0.30f, 1.190f, 0.52f), V(0.25f, 1.105f, 0.69f), V(0.13f, 1.040f, 0.84f), cc, V(-0.13f, 1.040f, 0.84f), V(-0.25f, 1.105f, 0.69f), V(-0.30f, 1.190f, 0.52f), V(-0.32f, 1.285f, 0.36f), V(-0.30f, 1.355f, 0.235f)}, z); bodySkin(a); M.mesh.append(a);
          z.width = 0.030f; Mesh b = strap(F, {cc, V(0, 0.93f, 0.82f), V(0, 0.85f, 0.66f), V(0, 0.78f, 0.50f), V(0, 0.77f, 0.30f)}, z); bodySkin(b); M.mesh.append(b);
          Vec3 gn = norm(sdfGrad(F, cc, 0.01f)); std::vector<Vec3> rp; for (int k = 0; k <= 28; k++) { f32 e = TAU * k / 28; Vec3 X(1, 0, 0), Y = norm(cross(gn, X)); rp.push_back(cc + gn * 0.010f + X * (cosf(e) * 0.029f) + Y * (sinf(e) * 0.029f)); } Mesh r = mkTube(rp, std::vector<f32>(rp.size(), 0.0045f), 8); r.setMat(iron); bodySkin(r); M.mesh.append(r); Mesh kn = mkEllipsoid(Vec3(0.013f, 0.013f, 0.005f), 14, 8); kn.transform(mtrs(cc + gn * 0.008f, qbetween(Vec3(0, 0, 1), gn))); kn.setMat(iron); bodySkin(kn); M.mesh.append(kn);
          for (int i = 0; i < 2; i++) { Vec3 bq = toSurface(F, V(i ? -0.325f : 0.325f, 1.262f, 0.40f), 0.009f), bn = norm(sdfGrad(F, bq, 0.01f)), T = norm(V(0, -0.5f, 0.8f)); T = norm(T - bn * dot(T, bn)); Vec3 X = cross(T, bn); std::vector<Vec3> e; for (int k = 0; k <= 4; k++) { const f32 Q[5][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}, {1, 1}}; e.push_back(bq + X * (Q[k][0] * 0.021f) + T * (Q[k][1] * 0.024f)); } Mesh bk = mkTube(e, std::vector<f32>(5, 0.0030f), 6); bk.setMat(iron); bodySkin(bk); M.mesh.append(bk); } }
    }
    if (j.boolean("bridle", true)) {
        StrapOpt z; z.width = 0.020f; z.thick = 0.0045f; z.off = 0.0015f; z.mat = lea; z.step = 0.008f;
        auto add = [&](const std::vector<Vec3>& p, f32 w, bool cl = false) { z.width = w; z.closed = cl; Mesh q2 = strap(F, p, z); setWeights(q2, nb, [&](Vec3 x, f32* ww) { f32 u = dot(x - POLL, HU); if (u > 0.05f) ww[S.hd] = 1; else S.weights(toSurface(F, x, 0, 4), ww); ww[S.hd] += 1.5f; }); M.mesh.append(q2); };
        const f32 br = 0.462f, bv = -0.034f;
        add({H(br - 0.03f, bv + 0.004f, 0.075f), H(0.36f, -0.012f, 0.085f), H(0.24f, -0.012f, 0.10f), H(0.12f, 0.004f, 0.11f), H(0.03f, 0.030f, 0.095f), H(-0.035f, 0.075f, 0.05f), H(-0.045f, 0.090f, 0), H(-0.035f, 0.075f, -0.05f), H(0.03f, 0.030f, -0.095f), H(0.12f, 0.004f, -0.11f), H(0.24f, -0.012f, -0.10f), H(0.36f, -0.012f, -0.085f), H(br - 0.03f, bv + 0.004f, -0.075f)}, 0.019f);
        add({H(0.055f, 0.022f, 0.11f), H(0.066f, 0.080f, 0.085f), H(0.072f, 0.125f, 0.035f), H(0.073f, 0.13f, 0), H(0.072f, 0.125f, -0.035f), H(0.066f, 0.080f, -0.085f), H(0.055f, 0.022f, -0.11f)}, 0.021f);
        add({H(0.335f, 0.11f, 0), H(0.337f, 0.085f, 0.055f), H(0.342f, 0.010f, 0.085f), H(0.350f, -0.070f, 0.055f), H(0.352f, -0.10f, 0), H(0.350f, -0.070f, -0.055f), H(0.342f, 0.010f, -0.085f), H(0.337f, 0.085f, -0.055f)}, 0.027f, true);
        add({H(0.035f, 0.020f, 0.10f), H(0.040f, -0.060f, 0.10f), H(0.050f, -0.150f, 0.065f), H(0.055f, -0.185f, 0), H(0.050f, -0.150f, -0.065f), H(0.040f, -0.060f, -0.10f), H(0.035f, 0.020f, -0.10f)}, 0.014f);
        for (int i = 0; i < 2; i++) {
            f32 s = i ? -1.0f : 1.0f; Vec3 ct = toSurface(F, H(br, bv, s * 0.08f), 0.010f); std::vector<Vec3> rp; for (int k = 0; k <= 30; k++) { f32 e = TAU * k / 30; rp.push_back(ct + HU * (cosf(e) * 0.031f) + HW * (sinf(e) * 0.031f) + Vec3(s * 0.004f, 0, 0)); }
            Mesh r = mkTube(rp, std::vector<f32>(rp.size(), 0.0042f), 8); r.setMat(iron); rigid(r, S.hd); M.mesh.append(r); M.marks[i ? "bit.L" : "bit.R"] = {S.hd, ct + HU * 0.026f - HW * 0.016f + Vec3(s * 0.005f, 0, 0)};
            Vec3 e0 = toSurface(F, H(br - 0.012f, bv, s * 0.08f), 0.006f), e1 = H(br - 0.02f, bv, s * 0.02f); Mesh bt = mkTube({e0, e1}, {0.0055f, 0.0065f}, 8); bt.setMat(iron); rigid(bt, S.hd); M.mesh.append(bt);
            for (f32 u : {0.205f, 0.40f}) { Vec3 bq = toSurface(F, H(u, -0.012f, s * 0.12f), 0.0075f), bn = norm(sdfGrad(F, bq, 0.006f)), T = norm(HU - bn * dot(HU, bn)), X = cross(T, bn); std::vector<Vec3> e; const f32 Q[5][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}, {1, 1}}; for (auto& w : Q) e.push_back(bq + X * (w[0] * 0.0125f) + T * (w[1] * 0.011f)); Mesh bk = mkTube(e, std::vector<f32>(5, 0.0021f), 5); bk.setMat(iron); rigid(bk, S.hd); M.mesh.append(bk); }
        }
    }
    // ── 鬃毛、額毛、尾巴：引導髮 ──
    { HairSet& hs = B.mane; hs.pts = 14; hs.segs = 11; hs.width = 0.00080f; hs.clump = 0.62f; hs.wave = 0.0085f; hs.waveLen = 0.17f; hs.frizz = 0.010f; hs.mat = c.slot(M, j.str("mane", "mane"), where); Rng r(17); f32 L = S.ns[4]; const int G = 78; f32 sideOf[G];
      for (int i = 0; i < G; i++) { f32 t = mlerp(L * 1.03f, L * 0.02f, (f32)i / (G - 1)), top = S.neck.at(t).top; Vec3 p = toSurface(F, S.neckAt(t, top, 0), 0); f32 side = hashf(hash32((u32)i / 5 + 91)) < 0.12f ? -1.0f : 1.0f; sideOf[i] = side; HairRoot g; g.p = p; g.n = norm(sdfGrad(F, p, 0.01f)); g.dir = norm(g.n * 0.8f + Vec3(side * 0.9f, 0.05f, 0.10f + 0.2f * r.sgn())); g.len = mlerp(0.40f, 0.27f, msmooth(0.55f, 1.0f, (f32)i / G)) * (0.80f + 0.40f * r.f()) * (i < 4 ? 0.8f : 1); f32 w[64] = {}; S.weights(p, w); int b = S.nk[1]; for (int k = 0; k < nb; k++) if (w[k] > w[b]) b = k; g.bone = b; g.stiff = 0.35f; g.group = 0; hs.guides.push_back(g); }
      const int FG = 14; u32 f0 = (u32)hs.guides.size(); for (int i = 0; i < FG; i++) { f32 x = ((i % 7) / 6.0f - 0.5f) * 0.050f; HairRoot g; g.p = toSurface(F, H(i < 7 ? 0.004f : 0.026f, 0.10f, x), 0); g.n = norm(sdfGrad(F, g.p, 0.008f)); g.dir = norm(g.n * 0.75f + HU * 0.75f + Vec3(x * 7 - 0.12f, 0, 0)); g.len = r.range(0.20f, 0.31f); g.bone = S.hd; g.stiff = 0.35f; g.group = 1; hs.guides.push_back(g); }
      int n = j.i("maneStrands", 30000); for (int i = 0; i < n; i++) { HairStrand s; f32 a = r.f() * (G - 1.001f); u32 k = (u32)a; f32 u = a - k; if (sideOf[k] != sideOf[k + 1]) u = u < 0.5f ? 0.0f : 1.0f; /* 兩束倒向不同側：不要在中間內插，會穿過脖子 */ s.g[0] = k; s.g[1] = k + 1; s.g[2] = k; s.w[0] = 1 - u; s.w[1] = u; s.w[2] = 0; s.off = Vec3(r.gauss() * 0.0085f, 0, r.sgn() * 0.004f); s.len = r.range(0.50f, 1.08f); s.rnd = r.f(); s.curl = r.f() * TAU; s.group = 0; hs.strands.push_back(s); }
      n = j.i("forelockStrands", 4200); for (int i = 0; i < n; i++) { HairStrand s; u32 k = f0 + (u32)r.irange(0, 5) + (r.chance(0.5f) ? 7u : 0u); f32 u = r.f(); s.g[0] = k; s.g[1] = k + 1; s.g[2] = k; s.w[0] = 1 - u; s.w[1] = u; s.w[2] = 0; s.off = Vec3(r.sgn() * 0.004f, 0, r.sgn() * 0.009f); s.len = r.range(0.5f, 1.05f); s.rnd = r.f(); s.curl = r.f() * TAU; s.group = 1; hs.strands.push_back(s); } }
    { HairSet& hs = B.tail; hs.pts = 14; hs.segs = 12; hs.width = 0.0010f; hs.clump = 0.62f; hs.wave = 0.008f; hs.waveLen = 0.24f; hs.frizz = 0.012f; hs.mat = c.slot(M, j.str("mane", "mane"), where); Rng r(23); const int G = 40;
      for (int i = 0; i < G; i++) { f32 t = powf((i + 0.5f) / G, 0.85f), a = i * 2.39996f; Vec3 p = sampleCurve(std::vector<Vec3>{V(0, 1.385f, -0.735f), V(0, 1.300f, -0.838f), V(0, 1.150f, -0.888f)}, t); Vec3 ax = norm(V(0, -0.8f, -0.4f)), sd1(1, 0, 0), bk = norm(cross(ax, sd1)); if (bk.z < 0) bk = -bk; Vec3 o = sd1 * (cosf(a) * 0.95f) + bk * (0.45f + 0.55f * sinf(a)); HairRoot g; g.p = p + norm(o) * mlerp(0.036f, 0.016f, t); g.n = norm(o); g.dir = norm(g.n * 0.45f + ax); g.len = mlerp(0.62f, 0.86f, t) * r.range(0.85f, 1.08f); g.bone = t < 0.4f ? S.tail[0] : t < 0.75f ? S.tail[1] : S.tail[2]; g.stiff = 0.2f; g.group = 0; hs.guides.push_back(g); }
      int n = j.i("tailStrands", 14000); for (int i = 0; i < n; i++) { HairStrand s; u32 k = (u32)r.irange(0, G - 1); u32 k2 = (u32)mclamp((int)k + (r.chance(0.5f) ? 5 : 8) * (r.chance(0.5f) ? 1 : -1), 0, G - 1), k3 = (u32)mclamp((int)k + (r.chance(0.5f) ? 3 : 13) * (r.chance(0.5f) ? 1 : -1), 0, G - 1); f32 a = r.f(), b = r.f(); if (a + b > 1) { a = 1 - a; b = 1 - b; } s.g[0] = k; s.g[1] = k2; s.g[2] = k3; s.w[0] = 1 - a * 0.6f - b * 0.6f; s.w[1] = a * 0.6f; s.w[2] = b * 0.6f; s.off = Vec3(r.gauss() * 0.006f, r.gauss() * 0.006f, r.gauss() * 0.006f); s.len = r.range(0.5f, 1.05f); s.rnd = r.f(); s.curl = r.f() * TAU; s.group = 0; hs.strands.push_back(s); } }
    M.mats[eyeM].x1 = 0.95f; M.mats[eyeM].x2 = 0.52f;
    return c.errors.empty();
}
namespace {
void genHorseStatic(GenCtx& c, const Json& j, Model& out, const std::string& where) { HorseBuild b; if (buildHorse(c, j, b, where)) { out = std::move(b.m); out.mesh.skin.clear(); } }
GenReg r1("horseStatic", genHorseStatic, "站著不動的馬（檢查造形用；會走的在 actors 裡寫 make: horse）");
}
}  // namespace i2m
