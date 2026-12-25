#include "human.h"
#include "../anim/rig.h"

namespace i2m {

void LandmarkSurf::fit(const std::vector<Vec3>& pts, f32 smooth) {
    size_t n = pts.size(), N = n + 4; d.resize(n); std::vector<f64> A(N * (N + 1), 0.0); auto at = [&](size_t r, size_t c) -> f64& { return A[r * (N + 1) + c]; };
    for (size_t i = 0; i < n; i++) d[i] = norm(pts[i]);
    for (size_t i = 0; i < n; i++) { for (size_t j = 0; j < n; j++) { f64 r = len(d[i] - d[j]); at(i, j) = r * r * r; } at(i, i) += smooth; f64 q[4] = {1, d[i].x, d[i].y, d[i].z}; for (size_t k = 0; k < 4; k++) at(i, n + k) = at(n + k, i) = q[k]; at(i, N) = len(pts[i]); }
    for (size_t c = 0; c < N; c++) {                                          // 部分選主元的高斯消去
        size_t p = c; for (size_t r = c + 1; r < N; r++) if (fabs(at(r, c)) > fabs(at(p, c))) p = r;
        if (p != c) for (size_t k = 0; k <= N; k++) std::swap(at(p, k), at(c, k));
        f64 iv = 1 / at(c, c); for (size_t r = 0; r < N; r++) { if (r == c) continue; f64 f = at(r, c) * iv; if (f == 0) continue; for (size_t k = c; k <= N; k++) at(r, k) -= f * at(c, k); }
    }
    w.resize(n); for (size_t i = 0; i < n; i++) w[i] = (f32)(at(i, N) / at(i, i)); for (size_t k = 0; k < 4; k++) lin[k] = (f32)(at(n + k, N) / at(n + k, n + k));
}
f32 LandmarkSurf::eval(Vec3 u) const { f32 r = lin[0] + lin[1] * u.x + lin[2] * u.y + lin[3] * u.z; for (size_t i = 0; i < d.size(); i++) { f32 e = len2(u - d[i]); r += w[i] * e * sqrtf(e); } return r; }

// ── 臉的曲線 ──
static f32 fis(f32 dx) { return mclamp((dx + 0.0142f) / 0.0290f, 0.0f, 1.0f); }                    // 內眼角 0 → 外眼角 1
f32 FaceShape::lidU(f32 dx) const { f32 s = fis(dx), c = mlerp(-0.0016f, 0.0006f, s), w = powf(s, 0.80f); return c + 0.0047f * (1 - 0.14f * male) * powf(mmax(0.0f, 4 * w * (1 - w)), 0.70f); }
f32 FaceShape::lidL(f32 dx) const { f32 s = fis(dx), c = mlerp(-0.0016f, 0.0006f, s), w = powf(s, 1.15f); return c - 0.0044f * powf(mmax(0.0f, 4 * w * (1 - w)), 0.85f); }
f32 FaceShape::crease(f32 dx) const { f32 s = fis(dx); return lidU(dx) + 0.0008f + 0.0030f * powf(mmax(0.0f, 4 * s * (1 - s)), 0.6f); }
f32 FaceShape::mouthY(f32 a) const { return -0.0662f - 0.0006f * gaussf(a, 0.0040f) + 0.0010f * gaussf(a - 0.009f, 0.005f) + 0.0006f * msmooth(0.015f, 0.026f, a); }
f32 FaceShape::lipTop(f32 a) const { f32 t = msat(a / 0.0248f); return mouthY(a) + 0.0082f * (1 - 0.32f * male) * powf(mmax(0.0f, 1 - powf(t, 1.7f)), 0.95f) - 0.0013f * gaussf(a, 0.0030f) + 0.0004f * gaussf(a - 0.0060f, 0.0025f); }
f32 FaceShape::lipBot(f32 a) const { f32 t = msat(a / 0.0235f); return mouthY(a) - 0.0098f * (1 - 0.26f * male) * powf(mmax(0.0f, 1 - powf(t, 2.1f)), 0.80f); }
f32 FaceShape::lipMask(Vec3 q) const { f32 a = fabsf(q.x); if (a > 0.0262f || q.z < 0.06f || q.y > -0.050f || q.y < -0.085f) return 0; return msmooth(0.0009f, -0.0006f, mmax(q.y - lipTop(a), lipBot(a) - q.y)); }
f32 FaceShape::hairline(f32 az) const { return lutSmooth({{0, 0.0690f}, {0.30f, 0.0675f}, {0.62f, 0.0560f}, {0.95f, 0.0420f}, {1.22f, 0.0180f}, {1.45f, 0.0060f}, {1.68f, 0.0060f}, {1.90f, -0.0100f}, {2.15f, -0.0440f}, {2.6f, -0.0620f}, {PI, -0.0660f}}, az); }
f32 FaceShape::base(Vec3 q) const { f32 r = len(q); if (r < 1e-4f) return -0.07f; if (r > 0.19f) return r - 0.14f; return (r - skull.eval(q / r)) * 0.92f; }
f32 FaceShape::dist(Vec3 q) const {
    f32 d = base(q); f32 a = fabsf(q.x); if (d > 0.035f) return d;
    if (q.z > 0.045f) {
        // 鼻子
        if (q.y < 0.035f && q.y > -0.065f && a < 0.035f) {
            f32 n = sd::cone(q, Vec3(0, 0.0060f, 0.0868f), Vec3(0, -0.0270f, 0.1010f + 0.0015f * male), 0.0062f * (1 + 0.14f * male), 0.0066f * (1 + 0.12f * male)); d = sd::smin(d, n, 0.0150f);
            n = sd::ell(q - Vec3(0, -0.0335f, 0.1035f + 0.0015f * male), Vec3(0.0084f, 0.0082f, 0.0100f) * (1 + 0.12f * male)); d = sd::smin(d, n, 0.0085f);
            n = sd::ell(Vec3(a - 0.0098f - 0.0014f * male, q.y + 0.0380f, q.z - 0.0935f), Vec3(0.0052f, 0.0060f, 0.0100f)); d = sd::smin(d, n, 0.0055f);
            n = sd::cone(q, Vec3(0, -0.0415f, 0.1050f), Vec3(0, -0.0455f, 0.0955f), 0.0032f, 0.0040f); d = sd::smin(d, n, 0.0040f);
            n = sd::ell(rot(qy(0.30f) * qx(0.25f), Vec3(a - 0.0060f, q.y + 0.0447f, q.z - 0.0990f)), Vec3(0.0030f, 0.0042f, 0.0058f)); d = sd::smax(d, -n, 0.0022f);
        }
        // 眼瞼：蓋在眼球上的殼，開一道杏仁形的縫
        f32 dx = a - eye.x; if (fabsf(dx) < 0.026f && fabsf(q.y) < 0.024f) {
            Vec3 e(dx, q.y, q.z - eye.z), l = rot(qy(-eyeYaw), Vec3(e.x, e.y, -e.z)); f32 lid = sd::ell(l, eyeR + Vec3(0.0019f, 0.0016f, 0.0017f)); d = sd::smin(d, lid, 0.0048f);
            f32 up = lidU(dx), lo = lidL(dx), cr = crease(dx), in = msmooth(0.0165f, 0.0125f, fabsf(dx));
            d += 0.0009f * gaussf(q.y - cr, 0.0010f) * in - 0.0006f * gaussf(q.y - cr - 0.0026f, 0.0016f) * in - 0.0005f * gaussf(q.y - lo + 0.0016f, 0.0013f) * in;
            f32 op = mmax(mmax(q.y - up, lo - q.y), mmax(fabsf(dx - 0.0003f) - 0.0148f, 0.0030f - e.z)); d = sd::smax(d, -op * 0.9f, 0.0010f);
        }
        // 嘴唇、人中
        if (q.y < -0.040f && q.y > -0.090f && a < 0.034f) {
            f32 my = mouthY(a), ed = msmooth(0.0262f, 0.0170f, a), t;
            if (q.y >= my) { t = (q.y - my) / mmax(1e-4f, lipTop(a) - my); if (t < 1.35f) d -= ed * (0.0036f * powf(mmax(0.0f, sinf(PI * mmin(1.0f, powf(t / 1.35f, 0.75f)))), 0.9f)); d -= 0.0007f * gaussf(q.y - lipTop(a) - 0.0004f, 0.0008f) * ed; }
            else { t = (my - q.y) / mmax(1e-4f, my - lipBot(a)); if (t < 1.4f) d -= ed * (0.0044f * powf(mmax(0.0f, sinf(PI * mmin(1.0f, powf(t / 1.4f, 0.78f)))), 0.9f)); }
            d += 0.0017f * gaussf(q.y - my, 0.0008f) * msmooth(0.0270f, 0.0215f, a) + 0.0007f * gaussf(len(Vec2(a - 0.0268f, q.y - my)), 0.0022f);
            d += 0.0011f * gaussf(q.x, 0.0030f) * msmooth(-0.0585f, -0.0545f, q.y) * msmooth(-0.0455f, -0.0490f, q.y) - 0.0005f * gaussf(a - 0.0058f, 0.0018f) * msmooth(-0.0585f, -0.0545f, q.y) * msmooth(-0.0455f, -0.0490f, q.y);
        }
    }
    // 耳朵
    if (a > 0.052f && q.z < 0.03f && q.z > -0.05f && q.y < 0.035f && q.y > -0.055f) {
        Vec3 e = Vec3(a - 0.0690f, q.y + 0.0100f, q.z + 0.0085f) * 1.30f; e = rot(qx(-0.18f), e); e = rot(qy(-0.30f), e);        // 往後外張開
        f32 sh = 1 + 0.28f * msat(e.y / 0.03f); Vec3 r(0.0052f, 0.0305f, 0.0172f * sh); f32 pl = sd::ell(e, r);
        f32 rim = len(Vec2(len(Vec2(e.z / sh, e.y * 0.56f)) - 0.0148f, e.x - 0.0028f)) - 0.0027f; rim = mmax(rim, -0.024f - e.y);
        f32 con = sd::ell(e - Vec3(0.0050f, -0.0035f, 0.0025f), Vec3(0.0060f, 0.0120f, 0.0085f)); f32 fo = sd::ell(e - Vec3(0.0050f, 0.0140f, -0.0010f), Vec3(0.0030f, 0.0090f, 0.0100f));
        f32 ear = sd::smin(pl, rim, 0.0030f); ear = sd::smax(ear, -con, 0.0030f); ear = sd::smax(ear, -fo, 0.0025f); ear = sd::smin(ear, sd::ell(e - Vec3(0.0005f, -0.0265f, 0.0040f), Vec3(0.0040f, 0.0072f, 0.0068f)), 0.0040f);
        d = sd::smin(d, ear / 1.30f, 0.0050f);
    }
    return d;
}

static Vec3 V(f32 x, f32 y, f32 f) { return {x, y, -f}; }

void HumanShape::build(Skeleton& k, const Json& j) {
    sk = &k; const f32 G = HUMAN_SOLE; const Json& bd = j["body"]; male = face.male = bd.str("sex", "female") == "male" ? 1.0f : msat(bd.f("male", 0)); const f32 wt = mclamp(bd.f("weight", 0), -1.0f, 1.5f), bu = bd.f("bust", 1 - male), ra = 1 + 0.15f * male + 0.16f * wt, rl = 1 + 0.05f * male + 0.12f * wt, rn = 1 + 0.15f * male + 0.12f * wt;
    // SOMA30 的骨架位移（公尺）；原始資料面向 +Z，這裡轉成面向 -Z
    static const char* NM[30] = {"Hips", "Spine1", "Spine2", "Chest", "Neck1", "Neck2", "Head", "Jaw", "LeftEye", "RightEye", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "LeftHandThumbEnd", "LeftHandMiddleEnd", "RightShoulder", "RightArm", "RightForeArm", "RightHand", "RightHandThumbEnd", "RightHandMiddleEnd", "LeftLeg", "LeftShin", "LeftFoot", "LeftToeBase", "RightLeg", "RightShin", "RightFoot", "RightToeBase"};
    static const i8 PA[30] = {-1, 0, 1, 2, 3, 4, 5, 6, 6, 6, 3, 10, 11, 12, 13, 13, 3, 16, 17, 18, 19, 19, 0, 22, 23, 24, 0, 26, 27, 28};
    static const f32 OF[30][3] = {{0, 0, 0}, {-0.00013727f, 0.0500376f, -0.00053727f}, {0, 0.0712530f, -0.00029825f}, {0, 0.0755006f, -0.0081597f}, {-0.0018168f, 0.2631130f, -0.0055335f}, {0, 0.0770940f, 0.0230259f}, {0, 0.0612892f, 0.0195371f}, {0, 0.0047559f, 0.0309494f}, {0.0320638f, 0.0538021f, 0.0758688f}, {-0.0322244f, 0.0536187f, 0.0755823f}, {0.0162165f, 0.2323716f, 0.0511341f}, {0.1491985f, 0, -0.0550233f}, {0.2873931f, 0, 0}, {0.2709398f, 0, 0}, {0.1226863f, -0.0322018f, 0.0483307f}, {0.1901196f, -0.0031288f, -0.0003396f}, {-0.0138012f, 0.2318031f, 0.0521416f}, {-0.1503720f, 0, -0.0554560f}, {-0.2873664f, 0, 0}, {-0.2713362f, 0, 0}, {-0.1226425f, -0.0321145f, 0.0480404f}, {-0.1900059f, -0.0030662f, -0.0003157f}, {0.1004321f, -0.0843453f, 0.0259565f}, {0, -0.4322175f, -0.0080291f}, {0, -0.4215510f, -0.0348152f}, {0, -0.0505947f, 0.1323153f}, {-0.1004728f, -0.0829526f, 0.0262032f}, {0, -0.4336221f, -0.0080556f}, {0, -0.4211739f, -0.0347840f}, {0, -0.0507961f, 0.1328420f}};
    for (int i = 0; i < 30; i++) { Vec3 o(-OF[i][0], OF[i][1], -OF[i][2]); k.add(NM[i], PA[i], PA[i] < 0 ? Vec3(0, 1.010f + G, 0) : k.b[(size_t)PA[i]].at + o); }
    face.O = Vec3(0, k.b[HB_HEAD].at.y + 0.0538f, k.b[HB_HEAD].at.z - 0.0020f);
    for (int s = 0; s < 2; s++) k.add(s ? "LidR" : "LidL", HB_HEAD, face.toP(Vec3((s ? 1.0f : -1.0f) * face.eye.x, 0, face.eye.z)));
    k.b[HB_EYEL].at = k.b[HB_LIDL].at; k.b[HB_EYER].at = k.b[HB_LIDR].at;

    // ── 頭的標誌點（左右, 高, 前）：成年女性的人體測量值 ──
    static const f32 LM[][3] = {
        {0, .1130f, -.005f}, {0, .1085f, .035f}, {0, .0930f, .0650f}, {0, .0690f, .0860f}, {0, .0450f, .0945f}, {0, .0220f, .0965f}, {0, .0040f, .0915f}, {0, -.0200f, .0895f}, {0, -.0440f, .0945f}, {0, -.0560f, .0970f}, {0, -.0660f, .0960f}, {0, -.0765f, .0945f}, {0, -.0850f, .0918f}, {0, -.0945f, .0945f}, {0, -.1040f, .0900f}, {0, -.1095f, .0780f}, {0, -.1050f, .0480f}, {0, -.0980f, .0180f},
        {0, .1065f, -.045f}, {0, .0830f, -.078f}, {0, .0460f, -.0945f}, {0, .0080f, -.0960f}, {0, -.0300f, -.0850f}, {0, -.0600f, -.0630f}, {0, -.0850f, -.0350f},
        {.0250f, .0680f, .0810f}, {.0450f, .0650f, .0640f}, {.0610f, .0550f, .0320f}, {.0240f, .0430f, .0912f}, {.0450f, .0400f, .0760f}, {.0600f, .0320f, .0470f},
        {.0150f, .0210f, .0945f}, {.0310f, .0230f, .0895f}, {.0450f, .0200f, .0775f}, {.0565f, .0110f, .0560f},
        {.0140f, .0010f, .0830f}, {.0310f, .0110f, .0810f}, {.0310f, .0000f, .0755f}, {.0310f, -.0115f, .0785f}, {.0480f, .0000f, .0675f}, {.0205f, -.0110f, .0815f},
        {.0125f, -.0200f, .0850f}, {.0160f, -.0350f, .0860f}, {.0440f, -.0230f, .0735f}, {.0320f, -.0300f, .0815f}, {.0580f, -.0180f, .0495f}, {.0660f, -.0140f, .0200f},
        {.0405f, -.0460f, .0765f}, {.0560f, -.0450f, .0505f}, {.0250f, -.0500f, .0865f}, {.0265f, -.0660f, .0840f}, {.0240f, -.0800f, .0835f}, {.0435f, -.0660f, .0640f}, {.0345f, -.0850f, .0665f}, {.0510f, -.0660f, .0270f}, {.0530f, -.0580f, .0060f},
        {.0135f, -.0960f, .0900f}, {.0220f, -.0985f, .0780f}, {.0165f, -.1068f, .0780f}, {.0325f, -.0960f, .0560f}, {.0430f, -.0830f, .0300f}, {.0220f, -.1030f, .0380f},
        {.0690f, .0200f, .0150f}, {.0705f, .0050f, -.0080f}, {.0745f, .0450f, -.0300f}, {.0680f, .0760f, -.0200f}, {.0500f, .0970f, -.0100f}, {.0280f, .1090f, -.0080f}, {.0350f, .0920f, .0480f}, {.0550f, .0780f, .0300f},
        {.0725f, .0150f, -.0450f}, {.0550f, .0300f, -.0780f}, {.0590f, -.0150f, -.0620f}, {.0460f, -.0450f, -.0450f}, {.0400f, .0850f, -.0600f}, {.0540f, -.0400f, -.0120f}, {.0625f, -.0250f, .0020f}};
    std::vector<Vec3> pts; for (auto& p : LM) { Vec3 q(p[0], p[1], p[2]);
        if (male > 0) { f32 y = q.y; if (y < -0.050f && q.z < 0.075f && q.z > 0) q.x *= 1 + 0.10f * male; if (y < -0.080f && q.z > 0.070f) { q.x *= 1 + 0.16f * male; q.z += 0.0035f * male; q.y -= 0.003f * male; } if (y > 0.012f && y < 0.030f && q.z > 0.06f) q.z += 0.0042f * male; if (y > 0.060f && q.z > 0.055f) q.z -= 0.0045f * male; if (y < -0.015f && y > -0.050f && q.x > 0.030f && q.z > 0.045f) { q.z -= 0.0025f * male; q.x *= 1 - 0.02f * male; } }
        if (wt != 0 && q.y < -0.020f && q.y > -0.110f && q.z < 0.090f && q.z > -0.02f) q.x *= 1 + 0.10f * wt;
        pts.push_back(q); if (p[0] > 0) pts.push_back({-q.x, q.y, q.z}); }
    if (j.has("face")) for (auto& e : j["face"].a) if (e.a.size() >= 3) { Vec3 q = e.vec3(); pts.push_back(q); if (fabsf(q.x) > 1e-4f) pts.push_back({-q.x, q.y, q.z}); }
    face.skull.fit(pts, 2e-4f);

    // ── 軀幹：沿高度的截面（前緣, 後緣, 半寬） ──
    auto L = [&](f32 y, f32 fr, f32 bk, f32 w, f32 nu = 2.1f, f32 nl = 2.2f) { torso.s.push_back({y + G, fr, bk, w, nu, nl}); };
    L(0.800f, 0.050f, -0.070f, 0.110f); L(0.850f, 0.080f, -0.110f, 0.166f); L(0.910f, 0.092f, -0.124f, 0.177f); L(0.970f, 0.092f, -0.118f, 0.170f); L(1.030f, 0.086f, -0.092f, 0.147f); L(1.090f, 0.080f, -0.074f, 0.126f); L(1.150f, 0.086f, -0.073f, 0.126f); L(1.210f, 0.096f, -0.082f, 0.136f); L(1.270f, 0.102f, -0.092f, 0.146f); L(1.330f, 0.094f, -0.097f, 0.152f); L(1.385f, 0.074f, -0.093f, 0.150f); L(1.425f, 0.056f, -0.082f, 0.128f); L(1.460f, 0.040f, -0.066f, 0.088f); L(1.490f, 0.030f, -0.052f, 0.056f);
    if (male > 0 || wt != 0) for (auto& q : torso.s) {
        f32 y = q.t - G; q.w += male * lut({{0.80f, -0.004f}, {0.85f, -0.010f}, {0.91f, -0.012f}, {0.97f, -0.008f}, {1.03f, 0.004f}, {1.09f, 0.018f}, {1.15f, 0.020f}, {1.21f, 0.018f}, {1.27f, 0.018f}, {1.33f, 0.020f}, {1.385f, 0.022f}, {1.425f, 0.020f}, {1.46f, 0.014f}, {1.49f, 0.007f}}, y); q.top += male * lut({{0.85f, 0.0f}, {1.03f, 0.006f}, {1.09f, 0.012f}, {1.21f, 0.010f}, {1.33f, 0.010f}, {1.46f, 0.004f}}, y); q.bot -= male * lut({{0.85f, -0.010f}, {0.97f, -0.010f}, {1.09f, 0.006f}, {1.27f, 0.010f}, {1.40f, 0.008f}, {1.49f, 0.004f}}, y);
        f32 b = gaussf(y - 1.06f, 0.13f); q.top += wt * (0.065f * b + 0.012f); q.w += wt * (0.034f * b + 0.012f); q.bot -= wt * (0.018f * gaussf(y - 0.95f, 0.12f) + 0.008f);
    }
    Sculpt& s = body; auto at = [&](int b) { return k.b[(size_t)b].at; };
    s.sigma = 0.022f;
    { Vec3 a = at(HB_NECK1), c = at(HB_HEAD); s.cone(a + V(0, -0.030f, 0.002f), a + V(0, 0.055f, 0.010f), 0.053f * rn, 0.0465f * rn, 0.035f, HB_NECK1, HB_NECK1); s.cone(a + V(0, 0.050f, 0.010f), c + V(0, 0.000f, -0.010f), 0.0465f * rn, 0.0455f * rn, 0.030f, HB_NECK2, HB_NECK2); }
    for (int i = 0; i < 2; i++) {
        s.mirror = i ? -1.0f : 1.0f; s.sigma = 0.028f; int sh = i ? HB_SHOULDERL : HB_SHOULDERR, ar = sh + 1, fa = sh + 2, ha = sh + 3, lg = i ? HB_LEGL : HB_LEGR, sn = lg + 1, ft = lg + 2, to = lg + 3;
        Vec3 A = at(HB_ARMR), E = at(HB_FOREARMR), W = at(HB_HANDR), Hp = at(HB_LEGR), Kn = at(HB_SHINR), An = at(HB_FOOTR);
        if (bu >= 1) s.ell(V(0.076f, 1.282f + G, 0.070f), Vec3(0.060f, 0.060f, 0.052f), 0.055f, HB_CHEST); else s.ell(lerp(V(0.072f, 1.322f + G, 0.058f), V(0.076f, 1.282f + G, 0.070f), bu), lerp(Vec3(0.074f, 0.052f, 0.040f), Vec3(0.060f, 0.060f, 0.052f), bu), 0.055f, HB_CHEST);
        s.cone(V(0.028f, 1.520f + G, -0.024f), V(0.135f, 1.452f + G, -0.018f), 0.024f, 0.028f, 0.050f, HB_CHEST, sh);
        s.cone(V(0.016f, 1.452f + G, 0.046f), V(0.140f, 1.470f + G, 0.012f), 0.0065f, 0.0080f, 0.020f, HB_CHEST, sh);
        s.cone(V(0.043f, 1.590f + G, -0.010f), V(0.013f, 1.462f + G, 0.044f), 0.0085f, 0.0065f, 0.022f, HB_NECK2, HB_CHEST);
        s.ell(V(A.x + 0.008f, A.y - 0.006f, -A.z), Vec3(0.056f, 0.052f, 0.050f) * ra, 0.050f, ar);
        s.cone(A + Vec3(0.02f, -0.004f, 0), E, 0.0460f * ra, 0.0350f * ra, 0.030f, ar, ar);
        s.sigma = 0.018f; s.cone(E, W, 0.0365f * ra, 0.0245f * (1 + 0.4f * (ra - 1)), 0.020f, fa, fa); s.ell(lerp(E, W, 0.24f) + Vec3(0, 0.002f, 0), Vec3(0.085f, 0.0370f * ra, 0.0405f * ra), 0.020f, fa); s.ell(W + Vec3(-0.012f, 0.002f, 0), Vec3(0.026f, 0.0190f, 0.0270f), 0.015f, fa);
        s.sigma = 0.030f; s.cone(Hp + Vec3(0.002f, -0.03f, 0), Kn, 0.086f * rl, 0.053f * rl, 0.050f, lg, lg); s.ell(Kn + V(0, 0, 0.012f), Vec3(0.046f, 0.055f, 0.046f), 0.03f, sn);
        s.cone(Kn, An + Vec3(0, 0.02f, 0), 0.051f * rl, 0.0320f, 0.025f, sn, sn); s.ell(Kn + V(0, -0.125f, -0.022f), Vec3(0.046f * rl, 0.105f, 0.044f * rl), 0.03f, sn);
        // 腳
        f32 X = An.x; s.sigma = 0.014f; s.cone(An + V(0, 0.01f, 0), V(X, 0.040f + G, 0.075f), 0.0330f, 0.0235f, 0.030f, ft, ft); s.ell(V(X, 0.030f + G, -0.040f), Vec3(0.0290f, 0.0310f, 0.0330f), 0.025f, ft); s.ell(An + V(-0.030f, -0.006f, 0.002f), Vec3(0.010f, 0.012f, 0.011f), 0.012f, ft); s.ell(An + V(0.031f, -0.014f, -0.008f), Vec3(0.010f, 0.012f, 0.011f), 0.012f, ft);
        s.cone(V(X, 0.030f + G, -0.030f), V(X + 0.006f, 0.022f + G, 0.090f), 0.0280f, 0.0230f, 0.020f, ft, ft); s.ell(V(X + 0.002f, 0.0230f + G, 0.103f), Vec3(0.0420f, 0.0210f, 0.0400f), 0.022f, ft); s.v.back().j1 = (i16)to;
        const f32 T[5][5] = {{-0.0265f, 0.128f, -0.0270f, 0.168f, 0.0128f}, {-0.0065f, 0.130f, -0.0075f, 0.170f, 0.0095f}, {0.0090f, 0.127f, 0.0095f, 0.162f, 0.0090f}, {0.0230f, 0.120f, 0.0250f, 0.151f, 0.0086f}, {0.0345f, 0.110f, 0.0380f, 0.137f, 0.0084f}};
        for (auto& t : T) { s.cone(V(X + t[0], 0.0220f + G, t[1]), V(X + mlerp(t[0], t[2], 0.6f), 0.0235f + G, mlerp(t[1], t[3], 0.55f)), t[4] * 0.92f, t[4] * 0.90f, 0.010f, to); s.cone(V(X + mlerp(t[0], t[2], 0.6f), 0.0235f + G, mlerp(t[1], t[3], 0.55f)), V(X + t[2], t[4] + 0.001f + G, t[3]), t[4] * 0.90f, t[4], 0.004f, to); }
        (void)ha;
    }
    // ── 手：直接雕成握著韁繩的樣子。手掌朝下（-Y），手指往外（+X）、大拇指在前（-Z） ──
    for (int i = 0; i < 2; i++) {
        const Json& hj = j["hands"][i ? "left" : "right"]; std::string gr = hj.str("grip", hj.has("at") || hj.has("near") ? "fist" : "relaxed"); fist[i] = gr == "fist"; const f32 curl = gr == "open" ? 0.0f : gr == "relaxed" ? 0.27f : 0.9f;
        Sculpt& h = i ? handL : handR; h.mirror = i ? -1.0f : 1.0f; h.sigma = 0.01f; int ha = i ? HB_HANDL : HB_HANDR; Vec3 W = at(HB_HANDR); auto P = [&](f32 x, f32 y, f32 z) { return W + Vec3(x, y, z); };
        h.cone(P(-0.050f, 0.001f, 0), P(0.004f, 0, 0), 0.0245f, 0.0200f, 0.012f, i ? HB_FOREARML : HB_FOREARMR, ha);
        h.box(P(0.047f, 0.002f, 0.001f), Vec3(0.043f, 0.0118f, 0.0335f), 0.0112f, 0.016f, ha, qz(-0.05f)); h.ell(P(0.036f, -0.010f, -0.020f), Vec3(0.030f, 0.0135f, 0.0150f), 0.014f, ha, qy(0.35f)); h.ell(P(0.040f, -0.009f, 0.022f), Vec3(0.032f, 0.0115f, 0.0120f), 0.014f, ha);
        const f32 K[4][3] = {{0.0880f, 0.0005f, -0.0255f}, {0.0915f, 0.0020f, -0.0065f}, {0.0865f, 0.0008f, 0.0120f}, {0.0780f, -0.0020f, 0.0285f}}, LN[4][3] = {{0.0395f, 0.0245f, 0.0190f}, {0.0435f, 0.0285f, 0.0200f}, {0.0405f, 0.0270f, 0.0195f}, {0.0315f, 0.0195f, 0.0175f}}, RD[4] = {0.0084f, 0.0087f, 0.0082f, 0.0073f};
        for (int f = 0; f < 4; f++) {
            f32 a = (i ? 50.0f : 58.0f) * DEG + f * 0.05f, b = a + (i ? 80 : 88) * DEG, c = b + 48 * DEG; if (!fist[i]) { f32 cu = gr == "point" ? (f == 0 ? 0.03f : 1.0f) : curl * (1 + 0.18f * f); a = mlerp(3.0f, 58.0f, cu) * DEG; b = a + mlerp(8.0f, 88.0f, cu) * DEG; c = b + mlerp(5.0f, 48.0f, cu) * DEG; } Vec3 q0 = P(K[f][0], K[f][1], K[f][2]); f32 sp = (f - 1.4f) * -0.020f; auto D = [&](f32 e) { return norm(Vec3(cosf(e), -sinf(e), sp)); };
            Vec3 q1 = q0 + D(a) * LN[f][0], q2 = q1 + D(b) * LN[f][1], q3 = q2 + D(c) * LN[f][2]; f32 r = RD[f];
            h.cone(P(K[f][0] - 0.030f, 0.004f, K[f][2] * 0.90f), q0, r * 0.7f, r * 1.12f, 0.010f, ha); h.cone(q0, q1, r * 1.08f, r * 0.98f, 0.006f, ha); h.cone(q1, q2, r * 1.00f, r * 0.90f, 0.0025f, ha); h.cone(q2, q3, r * 0.90f, r * 0.80f, 0.0025f, ha);
        }
        Vec3 t0 = P(0.022f, -0.010f, -0.026f), t1 = P(0.056f, -0.0235f, -0.0455f), t2 = P(0.0850f, -0.0370f, -0.0430f), t3 = P(0.1040f, -0.0480f, -0.0270f); if (!fist[i] && gr != "point") { t1 = P(0.0520f, -0.0170f, -0.0470f); t2 = P(0.0800f, -0.0245f, -0.0560f); t3 = P(0.1040f, -0.0290f, -0.0575f); } h.cone(t0, t1, 0.0140f, 0.0110f, 0.014f, ha); h.cone(t1, t2, 0.0105f, 0.0096f, 0.005f, ha); h.cone(t2, t3, 0.0096f, 0.0080f, 0.004f, ha);
    }
}
f32 HumanShape::trunk(Vec3 p) const { f32 d = p.y > 0.70f ? torso.dist(p.y, -p.z, p.x) : 1e9f; return body.eval(p, d); }
f32 HumanShape::all(Vec3 p) const {
    f32 d = trunk(p); Vec3 q = face.toQ(p); if (len(q) < 0.24f) d = sd::smin(d, face.dist(q), 0.0005f + mlerp(0.034f * msmooth(-0.022f, -0.055f, q.y), 0.016f * msmooth(-0.040f, -0.085f, q.y), msmooth(-0.030f, 0.030f, q.z)));
    f32 hx = sk->b[HB_HANDR].at.x; if (p.x > hx - 0.07f) d = sd::smin(d, handR.eval(p), 0.006f); else if (p.x < -hx + 0.07f) d = sd::smin(d, handL.eval(p), 0.006f);
    return d;
}
void HumanShape::weights(Vec3 p, f32* w) const {
    thread_local std::vector<Sculpt::E> e; e.clear(); body.collect(p, e);
    if (p.y > 0.75f && p.y < 1.56f) { f32 d = torso.dist(p.y, -p.z, p.x); auto y = [&](int b) { return sk->b[(size_t)b].at.y; }; int j0, j1; f32 k; f32 yy = p.y;
        if (yy < y(HB_SPINE1) + 0.02f) { j0 = HB_HIPS; j1 = HB_SPINE1; k = msmooth(y(HB_HIPS) - 0.03f, y(HB_SPINE1) + 0.03f, yy) * 0.8f; } else if (yy < y(HB_SPINE2) + 0.02f) { j0 = HB_SPINE1; j1 = HB_SPINE2; k = msmooth(y(HB_SPINE1), y(HB_SPINE2) + 0.03f, yy); } else if (yy < y(HB_NECK1) - 0.05f) { j0 = HB_SPINE2; j1 = HB_CHEST; k = msmooth(y(HB_SPINE2), y(HB_CHEST) + 0.05f, yy); } else { j0 = HB_CHEST; j1 = HB_NECK1; k = msmooth(y(HB_NECK1) - 0.045f, y(HB_NECK1) + 0.05f, yy); }
        e.push_back({d, j0, j1, k, 0.030f}); }
    Vec3 q = face.toQ(p); if (len(q) < 0.22f) { f32 d = face.base(q), k = msmooth(-0.135f, -0.085f, q.y + 0.35f * q.z); e.push_back({d, HB_NECK2, HB_HEAD, k, 0.018f}); }
    f32 hx = sk->b[HB_HANDR].at.x; if (p.x > hx - 0.07f) handR.collect(p, e); else if (p.x < -hx + 0.07f) handL.collect(p, e);
    Sculpt::blend(e, w);
    if (len(q) < 0.22f) { f32 hw = msmooth(-0.108f, -0.070f, q.y + 0.6f * q.z); if (hw > 0) { for (int i = 0; i < HB_COUNT; i++) w[i] *= 1 - hw; w[HB_HEAD] += hw; } }      // 後腦與下巴完全跟著頭（不然頭一轉，頭皮會比頭髮慢半拍）
    if (q.z > 0.05f) for (int s = 0; s < 2; s++) { f32 dx = (s ? 1.0f : -1.0f) * q.x - face.eye.x; if (fabsf(dx) > 0.019f || fabsf(q.y) > 0.014f) continue; f32 cr = face.crease(dx) + 0.0012f, up = face.lidU(dx), mid = (up + face.lidL(dx)) * 0.5f; if (q.y < mid) continue; f32 k = msmooth(cr + 0.0010f, up + 0.0004f, q.y) * msmooth(0.0180f, 0.0130f, fabsf(dx)); if (k <= 0) continue; f32 t = 0; for (int i = 0; i < HB_COUNT; i++) t += w[i]; for (int i = 0; i < HB_COUNT; i++) w[i] *= 1 - k; w[s ? HB_LIDR : HB_LIDL] += k * t; }
}

bool buildHuman(GenCtx& c, const Json& j, HumanBuild& B, const std::string& where) {
    Model& M = B.m; HumanShape& S = B.shape; S.build(M.skel, j); const int nb = HB_COUNT; FaceShape& F = S.face;
    u32 skin = c.slot(M, j.str("skin", "skin"), where), eyeM = j.has("eyeColor") ? c.slot(M, "eye", j.color("eyeColor", Vec3(0.1f)), where) : c.slot(M, j.str("eyes", "eye"), where);
    Vec3 tone = j.color("skinTone", srgb(0xcf9d7f)), t0 = srgb(0xcf9d7f), tk(1 + (tone.x / t0.x - 1) * 0.85f, 1 + (tone.y / t0.y - 1) * 0.85f, 1 + (tone.z / t0.z - 1) * 0.85f);                    // tk：膚色比預設深多少，嘴唇、眼皮、耳朵跟著一起
    Vec3 lips = j.color("lips", (S.male > 0.5f ? srgb(0xb07a68) : srgb(0xa65a50)) * tk), blush = j.color("blush", srgb(0xc87c63) * tk), scalpC = j.has("hairColor") ? j.color("hairColor", Vec3(0.1f)) * 0.8f : srgb(0x3a261a);
    const bool general = j.has("wear") || !j.boolean("dress", false);      // 一般衣著（不是那一套洋裝）
    if (general) planWear(c, j, B, where);
    SdfFn all = [&](Vec3 p) { return S.all(p); };
    auto paint = [&](Mesh& m) {
        parallelFor(m.p.size(), [&](size_t i) {
            Vec3 p = m.p[i], q = F.toQ(p); f32 a = fabsf(q.x), oil = 0.25f; Vec3 col = tone * (1 + 0.05f * fbm(p * 22, 3, 3)); bool head = len(q) < 0.17f;
            if (head) {
                f32 fr = msmooth(0.03f, 0.06f, q.z);
                f32 ck = gaussf(len(Vec2(a - 0.040f, (q.y + 0.026f) * 1.15f)), 0.015f) * fr; col = lerp(col, blush, 0.42f * ck);
                f32 ns = gaussf(len(q - Vec3(0, -0.036f, 0.108f)), 0.011f); col = lerp(col, blush, 0.30f * ns); oil += 0.35f * ns + 0.30f * gaussf(a, 0.016f) * msmooth(0.0f, 0.03f, q.y) * fr;
                f32 er = msmooth(0.066f, 0.075f, a) * msmooth(0.03f, 0.0f, q.z) * msmooth(-0.07f, -0.05f, q.y); col = lerp(col, blush, 0.45f * er);
                f32 dx = a - F.eye.x; if (fr > 0 && fabsf(dx) < 0.022f && fabsf(q.y) < 0.02f) {
                    f32 up = F.lidU(dx), lo = F.lidL(dx); f32 in = msmooth(0.0185f, 0.0145f, fabsf(dx)); f32 e = mmax(q.y - up, lo - q.y);
                    col = lerp(col, srgb(0x9a6350) * tk, 0.50f * in * gaussf(q.y - F.crease(dx), 0.0016f)); if (q.y > (up + lo) * 0.5f) col = lerp(col, srgb(0xa87460) * tk, 0.42f * in * msmooth(0.0065f, 0.0f, q.y - up));
                    col = lerp(col, srgb(0x4a2a20), 0.72f * in * msmooth(0.0013f, -0.0004f, e) * (q.y > (up + lo) * 0.5f ? 1.0f : 0.45f)); if (dx < -0.0118f) col = lerp(col, srgb(0xb86a5c), 0.7f * msmooth(0.0010f, -0.0010f, e));
                }
                f32 lm = F.lipMask(q); f32 g = gaussf(q.y - F.mouthY(a), 0.0008f) * msmooth(0.0265f, 0.0215f, a) * fr; col = lerp(col, lips * (1 + 0.10f * gnoise(Vec3(q.x * 900, q.y * 160, 0), 4)), 0.80f * lm); col = lerp(col, srgb(0x6a302a), 0.55f * g); oil = mmax(oil, 0.85f * lm);
                f32 nd = len(Vec3(a - 0.0060f, q.y + 0.0440f, q.z - 0.0985f)); col = lerp(col, srgb(0x4a231c), 0.85f * msmooth(0.0058f, 0.0036f, nd));
                f32 az = atan2f(a, q.z), hl = q.y - F.hairline(az); col = lerp(col, scalpC, 0.88f * msmooth(-0.004f, 0.010f, hl));
            }
            Vec3 h = p; f32 hx = M.skel.b[HB_HANDR].at.x; f32 kn = fabsf(h.x) > hx + 0.06f ? 1.0f : 0.0f; col = lerp(col, blush, 0.22f * kn);
            m.c[i] = packRgba(col); m.aux[i] = packAux(skin, msat(oil)); m.uv[i] = {p.x, p.y};
        }, 256);
    };
    auto add = [&](Mesh& m, int sm) { if (general) m.removeTris([&](Vec3 p, Vec3) { return p.y < F.O.y - 0.10f && wearCovers(B, p); }); if (m.idx.empty()) return; setWeights(m, nb, [&](Vec3 p, f32* w) { S.weights(p, w); }); if (sm) smoothWeights(m, sm); paint(m); M.mesh.append(m); };
    const bool dressed = !general, shawl = j.boolean("shawl", true) && dressed; f32 dt = j.f("detail", 1.0f), yc = M.skel.b[HB_NECK1].at.y + 0.055f;
    SdfOpt o; o.lip = 1.5f;
    { Box3 b; b.add(F.toP(Vec3(-0.095f, -0.18f, -0.115f))); b.add(F.toP(Vec3(0.095f, 0.125f, 0.130f))); o.h = 0.0022f * dt;
      // 臉的中央（眼睛、鼻子、嘴）用三倍細的網格，和外圍重疊兩公釐
      auto in = [&](Vec3 p, f32 g) { Vec3 q = F.toQ(p); return q.z > 0.052f - g && fabsf(q.x) < 0.053f + g && q.y > -0.088f - g && q.y < 0.027f + g; };
      Mesh m = meshSdf([&](Vec3 p) { return mmax(S.all(p), yc - 0.014f - p.y); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return (p.y < yc - 0.011f && n.y < -0.5f) || in(p, -0.0022f); }); add(m, 1);
      Box3 e; e.add(F.toP(Vec3(-0.056f, -0.091f, 0.048f))); e.add(F.toP(Vec3(0.056f, 0.030f, 0.125f))); SdfOpt oe = o; oe.h = 0.00078f * dt; Mesh f = meshSdf([&](Vec3 p) { return S.all(p); }, e, oe); f.removeTris([&](Vec3 p, Vec3) { return !in(p, 0.0f); }); add(f, 1); }
    if (general) {                                                            // 整個軀幹、上臂、大腿：露出來的才留著
        Box3 b; b.add(Vec3(-0.44f, 0.30f, -0.19f)); b.add(Vec3(0.44f, yc + 0.02f, 0.19f)); o.h = 0.0050f * dt; Mesh m = meshSdf([&](Vec3 p) { return mmax(mmax(S.all(p), p.y - yc), mmax(0.322f - p.y, fabsf(p.x) - 0.428f)); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return (p.y > yc - 0.006f && n.y > 0.5f) || (p.y < 0.326f && n.y < -0.8f) || (fabsf(p.x) > 0.424f && fabsf(n.x) > 0.8f); }); add(m, 2);
    } else { Box3 b; b.add(Vec3(-0.20f, 1.32f, -0.15f)); b.add(Vec3(0.20f, 1.56f, 0.13f)); o.h = 0.0050f * dt; Mesh m = meshSdf([&](Vec3 p) { return mmax(mmax(S.all(p), p.y - yc), 1.335f - p.y); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return (p.y > yc - 0.006f && n.y > 0.5f) || (p.y < 1.341f && n.y < -0.5f) || fabsf(p.x) > (shawl ? 0.104f : 0.150f) || (dressed && (p.z < 0.02f ? p.y - HUMAN_SOLE < 1.462f && fabsf(p.x) > lut(wrapEdge(), p.y - HUMAN_SOLE) + 0.015f : p.y - HUMAN_SOLE < 1.412f)); }); /* 披肩和洋裝蓋住的皮膚不做，免得從衣服裡冒出來 */ add(m, 2); }
    for (int s = 0; s < 2; s++) {                                             // 前臂＋手、小腿＋腳
        f32 g = s ? -1.0f : 1.0f, hx = M.skel.b[HB_HANDR].at.x; { Box3 b; b.add(Vec3(g * (hx - 0.030f), 1.33f, -0.10f)); b.add(Vec3(g * (hx + (S.fist[s] ? 0.17f : 0.215f)), 1.50f, 0.08f)); o.h = 0.0021f * dt; f32 cx = hx - 0.022f; Mesh m = meshSdf([&](Vec3 p) { return mmax(S.all(p), cx - g * p.x); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return g * p.x < cx + 0.002f && g * n.x < -0.8f; }); add(m, 1); }
        { Box3 b; b.add(Vec3(g * 0.40f, 1.38f, -0.07f)); b.add(Vec3(g * (hx - 0.01f), 1.52f, 0.09f)); o.h = 0.0050f * dt; f32 c0 = 0.42f, c1 = hx - 0.018f; Mesh m = meshSdf([&](Vec3 p) { return mmax(S.all(p), mmax(g * p.x - c1, c0 - g * p.x)); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return (g * p.x > c1 - 0.003f && g * n.x > 0.8f) || (g * p.x < c0 + 0.003f && g * n.x < -0.8f); }); add(m, 1); }
        f32 X = g * M.skel.b[HB_FOOTR].at.x; { Box3 b; b.add(Vec3(X - 0.07f, HUMAN_SOLE - 0.004f, -0.20f)); b.add(Vec3(X + 0.07f, 0.36f, 0.10f)); o.h = 0.0036f * dt; Mesh m = meshSdf([&](Vec3 p) { return mmax(mmax(S.all(p), p.y - 0.33f), mmax(HUMAN_SOLE + 0.0005f - p.y, -g * p.x)); }, b, o); m.removeTris([&](Vec3 p, Vec3 n) { return p.y > 0.325f && n.y > 0.8f; }); add(m, 1); }
    }
    for (int s = 0; s < 2; s++) {                                             // 眼球：扁一點的橢球，剛好填滿眼裂；視線靠改寫 uv
        f32 g = s ? 1.0f : -1.0f; size_t v0 = M.mesh.p.size(); Mesh e = mkEllipsoid(F.eyeR, 48, 32); Quat r = qy(-g * F.eyeYaw) * qx(-PI * 0.5f); Vec3 at = F.toP(Vec3(g * F.eye.x, F.eye.y, F.eye.z)); (void)r;
        for (size_t i = 0; i < e.p.size(); i++) { Vec3 v = rot(qy(-g * F.eyeYaw), e.p[i]); e.uv[i] = {acosf(mclamp(dot(norm(v), Vec3(0, 0, -1)), -1.0f, 1.0f)), atan2f(v.y, v.x) / TAU + 0.5f}; e.n[i] = rot(qy(-g * F.eyeYaw), e.n[i]); e.p[i] = at + v; { f32 k = msmooth(0.0085f, 0.0145f, fabsf(v.x)); e.c[i] = packRgba(lerp(Vec3(0.86f), Vec3(0.62f, 0.38f, 0.33f), k * 0.8f)); } e.aux[i] = packAux(eyeM); }
        e.removeTris([&](Vec3 p, Vec3) { return p.z > at.z - 0.001f; }); Skin4 k; k.j[0] = k.j[1] = k.j[2] = k.j[3] = HB_HEAD; e.skin.assign(e.p.size(), k); M.mesh.append(e); B.eyeV.push_back({v0, M.mesh.p.size()}); M.marks[s ? "eye.R" : "eye.L"] = {HB_HEAD, at + Vec3(0, 0, -0.012f)};
    }
    auto mk = [&](const char* n, int b, Vec3 p) { M.marks[n] = {b, p}; }; mk("head", HB_HEAD, F.toP(Vec3(0, 0, 0.04f))); mk("face", HB_HEAD, F.toP(Vec3(0, -0.02f, 0.09f))); mk("neck", HB_NECK1, M.skel.b[HB_NECK1].at); mk("chest", HB_CHEST, Vec3(0, 1.33f, -0.10f)); mk("waist", HB_SPINE1, Vec3(0, 1.10f, 0)); mk("hips", HB_HIPS, Vec3(0, 0.95f, 0));
    for (int s = 0; s < 2; s++) { f32 g = s ? -1.0f : 1.0f; Vec3 W = M.skel.b[HB_HANDR].at; W.x *= g; mk(s ? "hand.L" : "hand.R", s ? HB_HANDL : HB_HANDR, W + Vec3(g * 0.088f, -0.030f, 0.002f)); mk(s ? "thumb.L" : "thumb.R", s ? HB_HANDL : HB_HANDR, W + Vec3(g * 0.088f, -0.030f, -0.040f)); mk(s ? "pinky.L" : "pinky.R", s ? HB_HANDL : HB_HANDR, W + Vec3(g * 0.088f, -0.030f, 0.046f));      // 拳頭的中心與兩端（握的東西從這裡穿過）
        Vec3 A = M.skel.b[HB_FOOTR].at; mk(s ? "foot.L" : "foot.R", s ? HB_FOOTL : HB_FOOTR, Vec3(g * A.x, 0.04f, A.z - 0.06f)); }
    // 涼鞋
    if (general) buildWear(c, j, B, where);
    if (j.boolean("sandals", !general)) {
        u32 lea = c.slot(M, j.str("sandalMat", "leather"), where);
        for (int s = 0; s < 2; s++) {
            f32 g = s ? -1.0f : 1.0f, X = M.skel.b[HB_FOOTR].at.x; auto P = [&](f32 x, f32 y, f32 f) { return Vec3(g * (X + x), y, -f); };
            auto sole = [&](Vec3 p) { Vec2 q(g * p.x - X, -p.z); auto cap = [&](Vec2 a, Vec2 b, f32 ra, f32 rb) { Vec2 d = b - a; f32 t = msat(dot(q - a, d) / dot(d, d)); return len(q - a - d * t) - mlerp(ra, rb, t); }; f32 d = sd::smin(cap({0.000f, -0.040f}, {0.004f, 0.050f}, 0.0335f, 0.0330f), cap({0.003f, 0.080f}, {-0.004f, 0.140f}, 0.0465f, 0.0385f), 0.05f); d = sd::smax(d, fabsf(p.y - 0.0062f) - 0.0062f, 0.003f); return d; };
            Box3 b; b.add(P(-0.07f, -0.002f, -0.09f)); b.add(P(0.07f, 0.016f, 0.20f)); SdfOpt so; so.h = 0.0030f; so.lip = 1.3f; Mesh m = meshSdf(sole, b, so); m.setMat(lea); m.setColor(Vec3(0.95f, 0.85f, 0.75f)); setWeights(m, nb, [&](Vec3 p, f32* w) { f32 k = msmooth(0.085f, 0.125f, -p.z); w[s ? HB_FOOTL : HB_FOOTR] = 1 - k; w[s ? HB_TOEL : HB_TOER] = k; }); M.mesh.append(m);
            SdfFn fs = [&](Vec3 p) { return S.body.eval(p); }; StrapOpt z; z.width = 0.0125f; z.thick = 0.0026f; z.off = 0.0008f; z.mat = lea; z.step = 0.006f; z.color = Vec3(1.25f, 1.1f, 1.0f);
            auto add2 = [&](std::vector<Vec3> p, f32 w, bool cl = false) { z.width = w; z.closed = cl; Mesh q = strap(fs, p, z); setWeights(q, nb, [&](Vec3 x, f32* ww) { S.body.weights(toSurface(fs, x, 0, 3), ww); }); M.mesh.append(q); };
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
    HumanBuild b; if (!buildHuman(c, j, b, where)) return; if (b.wear.empty()) buildDress(c, j, b, where);
    if (j.boolean("hairdo", true)) { buildHairdo(c, j, b, where); if (!b.hair.strands.empty()) { Mesh h = hairMesh(b.hair); Pose p; for (auto& q : b.m.skel.b) p.w.push_back(Xf(q.at)); std::vector<Renderer::DynMap::A> a(h.p.size()); std::vector<Vec3> P(h.p.size()); writeHair(b.hair, b.hair.rest, b.m.skel, p, {P.data(), a.data()}); auto sn = [](u32 v) { return octDec(Vec2((i16)(v & 65535) / 32767.0f, (i16)(v >> 16) / 32767.0f)); }; h.p = P; for (size_t i = 0; i < a.size(); i++) h.n[i] = sn(a[i].n); for (size_t i = 0; i < a.size(); i++) { size_t k = i & ~(size_t)1, V = (size_t)(b.hair.segs + 1) * 2, s0 = i / V * V, u = mmin(k + 2, s0 + V - 2), l = k >= s0 + 2 ? k - 2 : s0; h.uv[i] = octEnc(norm(P[u] - P[l])); } b.m.mesh.append(h); } }
    out = std::move(b.m); out.mesh.skin.clear();
}
GenReg r1("humanStatic", genHumanStatic, "T 字姿勢的人（檢查造形用；會走的在 actors 裡寫 make: human）");
}
}  // namespace i2m
