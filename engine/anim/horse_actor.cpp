// 走路的馬：腳印由走過的距離決定（釘在地上，不會滑），身體再去配合腳。
#include "rig.h"

namespace i2m {
namespace {

struct HorseActor : Actor {
    HorseBuild B; const World* W = nullptr; Follow path; Rig rig; Pose cur; std::vector<Vec3> gm, gt; Mesh mm, tm; HairDesc md, td; PointCache cm, ct; std::string key;
    f32 stride = 1.62f, duty = 0.62f, lift = 1, headDown = 0, headTurn = 0; f32 evT = -1e9f;
    int bRoot, bSp, bCh, bN[3], bHd, bEar[2], bSc[2], bHu[2], bRa[2], bCa[2], bPa[2], bHo[2], bFe[2], bTi[2], bCh2[2], bPh[2], bHh[2], bTl[3], bSt[2];
    int order() const override { return 0; }
    bool init(GenCtx& c, const Json& j, World& w, const std::string& where) override {
        W = &w; if (!buildHorse(c, j, B, where)) return false; mats = B.m.mats; rig.init(B.m.skel);
        auto it = w.paths.find(j.str("path", "")); if (it == w.paths.end()) { c.error(where + ".path", "要寫走哪條路線（paths 裡的名字）"); return false; } path.line = &it->second; path.start = j.f("start", 0); path.side = j.f("side", 0); if (j.has("speed")) path.speed = j["speed"].isNum() ? std::vector<Vec2>{{0, j.f("speed", 1.1f)}} : j["speed"].curve();
        stride = j.f("stride", 1.62f); lift = j.f("lift", 1); headDown = j.f("headDown", 0) * DEG; headTurn = j.f("headTurn", 0) * DEG; key = j.dump();
        auto f = [&](const std::string& n) { return B.m.skel.find(n); }; const char* S[2] = {".R", ".L"};      // 0：+X，右邊
        bRoot = f("root"); bSp = f("spine"); bCh = f("chest"); bN[0] = f("neck1"); bN[1] = f("neck2"); bN[2] = f("neck3"); bHd = f("head"); bTl[0] = f("tail1"); bTl[1] = f("tail2"); bTl[2] = f("tail3");
        for (int i = 0; i < 2; i++) { std::string s = S[i]; bEar[i] = f("ear" + s); bSc[i] = f("scapula" + s); bHu[i] = f("humerus" + s); bRa[i] = f("forearm" + s); bCa[i] = f("cannon" + s); bPa[i] = f("pastern" + s); bHo[i] = f("hoof" + s); bFe[i] = f("femur" + s); bTi[i] = f("tibia" + s); bCh2[i] = f("cannonH" + s); bPh[i] = f("pasternH" + s); bHh[i] = f("hoofH" + s); bSt[i] = f("stirrup" + s); }
        mm = hairMesh(B.mane); md = hairDesc(B.mane); tm = hairMesh(B.tail); td = hairDesc(B.tail); return true;
    }
    Vec3 at(int b) const { return B.m.skel.b[(size_t)b].at; }
    // 腳：phase 0–duty 著地、之後在空中。回傳蹄關節位置、蹄的俯仰（正＝蹄尖朝下）、抬腳進度
    struct Foot { Vec3 p; f32 pitch, yaw, sw; };
    Foot foot(f32 d, int leg, bool hind) const {
        static const f32 PH[4] = {0.75f, 0.25f, 0.0f, 0.5f};                  // 右前、左前、右後、左後：後、同側前、對側後、對側前
        int id = (hind ? 2 : 0) + leg; f32 c = d / stride + PH[id], k = floorf(c), ph = c - k; Vec3 rest = at(hind ? bHh[leg] : bHo[leg]); f32 toe = 0.055f, hy = rest.y;
        auto plant = [&](f32 kk) { f32 dm = (kk + duty * 0.5f - PH[id]) * stride; Xf x = path.at(*W, dm, 0.05f); Vec3 q = x.pt(Vec3(rest.x * 0.86f + 0.012f * (hashf(hash2((u32)(i32)kk, (u32)id + 77)) - 0.5f), 0, rest.z - (hind ? 0.045f : 0.0f))); q.y = W->floor(q.x, q.z, x.p.y); return Xf(q, x.q); };
        Foot f{}; Xf a = plant(k); Vec3 fw = a.dir(Vec3(0, 0, -1));
        if (ph < duty) {
            f32 u = ph / duty, r = 0.62f * ease((u - 0.80f) / 0.20f); f.pitch = r - 0.10f * (1 - ease(u / 0.07f)); f.sw = 0; Vec3 t = a.p + fw * toe; f.p = t - fw * (toe * cosf(r) - hy * sinf(r) * 0.4f) + Vec3(0, hy * cosf(r) + toe * sinf(r) * 1.1f, 0); f.yaw = 0;
        } else {
            Xf b = plant(k + 1); f32 u = (ph - duty) / (1 - duty); f.sw = u; Vec3 p0 = a.p + Vec3(0, hy * 0.82f + toe * 0.62f, 0) + fw * 0.02f, p1 = b.p + Vec3(0, hy, 0); f32 s = u - sinf(TAU * u) / TAU * 0.55f; Vec3 q = lerp(p0, p1, s); f32 up = (hind ? 0.075f : 0.095f) * lift; q.y = mlerp(p0.y, p1.y, s) + up * powf(sinf(PI * powf(u, 0.82f)), 1.35f); f.p = q;
            f.pitch = u < 0.30f ? mlerp(0.62f, hind ? 0.85f : 1.05f, ease(u / 0.30f)) : mlerp(hind ? 0.85f : 1.05f, -0.10f, ease((u - 0.30f) / 0.58f));
        }
        return f;
    }
    static f32 ang(Vec3 v) { return atan2f(-v.z, -v.y); }                     // 從「正下方」往前擺的角度
    void pose(f32 t, Pose& P) const {
        Rig g = rig; g.reset(); f32 d = path.dist(t), c = d / stride; g.root = path.at(*W, d, 0.85f);
        // 地面的坡度：前後腳的高差
        { Vec3 a = path.at(*W, d + 0.55f, 0.30f).p, b = path.at(*W, d - 0.58f, 0.30f).p; g.r[(size_t)bRoot] = qx(mclamp(atan2f(a.y - b.y, 1.13f), -0.3f, 0.3f)); }
        f32 w = TAU * c, w2 = 2 * w; auto S = [&](int b) -> Quat& { return g.r[(size_t)b]; };
        g.off[(size_t)bRoot] = Vec3(0.012f * sinf(w + 0.6f), -0.022f + 0.011f * cosf(w2 + 0.5f), 0);
        S(bRoot) = S(bRoot) * qy(0.030f * sinf(w + 0.2f)) * qz(0.028f * sinf(w + 1.0f)) * qx(0.010f * cosf(w2)); S(bSp) = qy(-0.022f * sinf(w + 0.2f)) * qz(-0.018f * sinf(w + 1.0f)) * qx(-0.008f * cosf(w2 + 0.8f)); S(bCh) = qy(-0.020f * sinf(w + 0.5f)) * qz(-0.022f * sinf(w - 0.7f)) * qx(-0.012f * cosf(w2 + 1.8f));
        // 點頭：每一步兩次；再加上慢慢的張望
        f32 nod = 0.040f * cosf(w2 + 2.3f), lk = headTurn + 0.05f * noise1(t * 0.23f, 41), dn = headDown + 0.035f * noise1(t * 0.31f, 42);
        S(bN[0]) = qy(lk * 0.35f - 0.012f * sinf(w)) * qx(-nod * 0.55f - dn * 0.5f); S(bN[1]) = qy(lk * 0.30f) * qx(-nod * 0.25f - dn * 0.3f); S(bN[2]) = qy(lk * 0.25f) * qx(nod * 0.15f - dn * 0.1f); S(bHd) = qy(lk * 0.25f) * qz(0.02f * sinf(w + 0.4f)) * qx(nod * 0.55f + dn * 0.25f);
        for (int i = 0; i < 2; i++) { f32 m = i ? -1.0f : 1.0f, f1 = mmax(0.0f, noise1(t * 0.9f + i * 13, 51)); f32 tw = 0.5f * powf(mmax(0.0f, sinf(t * 0.83f + i * 2.1f)), 24.0f) * sinf(t * 23); S(bEar[i]) = qy(m * (0.10f - 0.55f * f1) + tw * 0.4f) * qx(-0.10f + 0.16f * noise1(t * 0.7f + i * 7, 52)); }
        for (int i = 0; i < 3; i++) S(bTl[i]) = qz(0.05f * sinf(w - 0.7f * i) + 0.06f * noise1(t * 0.6f - i * 0.4f, 61)) * qx(0.03f * cosf(w2 - i));
        for (int i = 0; i < 2; i++) S(bSt[i]) = qx(0.10f * sinf(w2 + 0.4f + i * PI)) * qz((i ? -1.0f : 1.0f) * 0.02f);
        g.solve(P);
        Quat hd = g.root.q;
        for (int i = 0; i < 2; i++) {                                         // 前腿
            Foot f = foot(d, i, false); const Xf& ch = P.w[(size_t)bCh]; Quat hq = hd * qx(-f.pitch); Vec3 pas = at(bPa[i]) - at(bHo[i]);
            f32 load = f.sw > 0 ? 0 : sinf(PI * msat(foot0(d, i, false))); Quat pq = hd * qx(-f.pitch * 0.62f + 0.14f * load - (f.sw > 0 ? 0.35f * sinf(PI * f.sw) : 0)); Vec3 fet = f.p + rot(pq, pas);
            Vec3 T = ch.inv(fet) + at(bCh);                                   // 轉到「胸部靜止」的座標裡解
            Vec3 pv = at(bSc[i]), r0 = at(bPa[i]) - pv; f32 gm_ = ang(T - pv) - ang(r0), as = 0.46f * gm_; Quat qs = qx(as); Vec3 sh = pv + rot(qs, at(bHu[i]) - pv); Vec3 h0 = at(bRa[i]) - at(bHu[i]), f0 = at(bCa[i]) - at(bRa[i]), c0 = at(bPa[i]) - at(bCa[i]);
            f32 kap = f.sw > 0 ? 1.02f * lift * powf(sinf(PI * powf(f.sw, 0.80f)), 1.25f) : 0.0f; Vec3 tg = T - sh; f32 D = len(Vec3(0, tg.y, tg.z)), lo = -0.75f, hi = 1.7f;
            for (int k = 0; k < 22; k++) { f32 E = (lo + hi) * 0.5f; Vec3 v = h0 + rot(qx(E), f0) + rot(qx(E - kap), c0); (len(Vec3(0, v.y, v.z)) > D ? lo : hi) = E; } f32 E = (lo + hi) * 0.5f; Vec3 v = h0 + rot(qx(E), f0) + rot(qx(E - kap), c0); f32 A = ang(tg) - ang(v); f32 ab = mclamp(atan2f(tg.x - v.x, D), -0.25f, 0.25f);
            S(bSc[i]) = qs; S(bHu[i]) = conj(qs) * qz(ab) * qx(A); S(bRa[i]) = qx(E); S(bCa[i]) = qx(-kap);
            g.solve(P, (size_t)bSc[i]); S(bPa[i]) = conj(P.w[(size_t)bCa[i]].q) * pq; S(bHo[i]) = conj(pq) * hq;
        }
        for (int i = 0; i < 2; i++) {                                         // 後腿：膝與飛節連動
            Foot f = foot(d, i, true); const Xf& rt = P.w[(size_t)bRoot]; Quat hq = hd * qx(-f.pitch); Vec3 pas = at(bPh[i]) - at(bHh[i]); f32 load = f.sw > 0 ? 0 : sinf(PI * msat(foot0(d, i, true))); Quat pq = hd * qx(-f.pitch * 0.62f + 0.14f * load - (f.sw > 0 ? 0.30f * sinf(PI * f.sw) : 0)); Vec3 fet = f.p + rot(pq, pas);
            Vec3 T = rt.inv(fet) + at(bRoot), hp = at(bFe[i]), t0 = at(bTi[i]) - hp, s0 = at(bCh2[i]) - at(bTi[i]), c0 = at(bPh[i]) - at(bCh2[i]), tg = T - hp; f32 D = len(Vec3(0, tg.y, tg.z)), lo = -0.55f, hi = 1.6f;
            auto ch = [&](f32 q) { return t0 + rot(qx(-q), s0) + rot(qx(0.06f * q), c0); }; for (int k = 0; k < 22; k++) { f32 q = (lo + hi) * 0.5f; Vec3 v = ch(q); (len(Vec3(0, v.y, v.z)) > D ? lo : hi) = q; } f32 q = (lo + hi) * 0.5f; Vec3 v = ch(q); f32 A = ang(tg) - ang(v), ab = mclamp(atan2f(tg.x - v.x, D), -0.25f, 0.25f);
            S(bFe[i]) = qz(ab) * qx(A); S(bTi[i]) = qx(-q); S(bCh2[i]) = qx(1.06f * q);
            g.solve(P, (size_t)bFe[i]); S(bPh[i]) = conj(P.w[(size_t)bCh2[i]].q) * pq; S(bHh[i]) = conj(pq) * hq;
        }
        g.solve(P);
    }
    f32 foot0(f32 d, int leg, bool hind) const { static const f32 PH[4] = {0.75f, 0.25f, 0.0f, 0.5f}; f32 c = d / stride + PH[(hind ? 2 : 0) + leg]; return (c - floorf(c)) / duty; }
    void prepare(World& w, const std::vector<std::unique_ptr<Actor>>&) override {
        std::string dep = key + strf("|%g|%g|%g|%g|%g|%g|%g", w.duration, w.fps, w.wind.strength, w.wind.gust, w.wind.speed, w.wind.dir.x, w.wind.dir.z) + motionKey(w, 1.2f, [&](f32 t, Pose& p) { pose(t, p); });
        std::string a = cacheKey(w, "mane", dep), b = cacheKey(w, "tail", dep); size_t na = B.mane.guides.size() * (size_t)B.mane.pts, nb = B.tail.guides.size() * (size_t)B.tail.pts;
        auto pf = [&](f32 t, Pose& p) { pose(t, p); };
        // 碰撞：把點轉回骨頭的靜止座標，用脖子的膠囊近似
        struct Cap { int bone; Vec3 a, b; f32 ra, rb; }; std::vector<Cap> caps = {{bCh, Vec3(0, 1.17f, -0.55f), Vec3(0, 1.31f, -0.72f), 0.150f, 0.125f}, {bN[0], Vec3(0, 1.31f, -0.70f), Vec3(0, 1.425f, -0.86f), 0.128f, 0.108f}, {bN[1], Vec3(0, 1.42f, -0.855f), Vec3(0, 1.545f, -0.97f), 0.108f, 0.092f}, {bN[2], Vec3(0, 1.54f, -0.965f), Vec3(0, 1.60f, -1.03f), 0.092f, 0.080f}, {bHd, Vec3(0, 1.60f, -1.05f), Vec3(0, 1.46f, -1.22f), 0.088f, 0.088f}, {bHd, Vec3(0, 1.46f, -1.22f), Vec3(0, 1.20f, -1.37f), 0.085f, 0.055f}};
        std::vector<Cap> bc = {{bRoot, Vec3(0.10f, 1.22f, 0.62f), Vec3(0.13f, 0.90f, 0.56f), 0.115f, 0.080f}, {bRoot, Vec3(-0.10f, 1.22f, 0.62f), Vec3(-0.13f, 0.90f, 0.56f), 0.115f, 0.080f}, {bRoot, Vec3(0, 1.28f, 0.45f), Vec3(0, 1.28f, 0.62f), 0.20f, 0.17f}, {bTl[0], Vec3(0, 1.375f, 0.715f), Vec3(0, 1.300f, 0.835f), 0.040f, 0.030f}, {bTl[1], Vec3(0, 1.300f, 0.835f), Vec3(0, 1.150f, 0.885f), 0.030f, 0.014f}, {bTi[0], Vec3(0.17f, 0.90f, 0.42f), Vec3(0.155f, 0.62f, 0.70f), 0.085f, 0.045f}, {bTi[1], Vec3(-0.17f, 0.90f, 0.42f), Vec3(-0.155f, 0.62f, 0.70f), 0.085f, 0.045f}};
        auto col = [&](const std::vector<Cap>& C) { return [&, C](const Pose& P, Vec3& x) { for (auto& k : C) { const Xf& q = P.w[(size_t)k.bone]; Vec3 o = B.m.skel.b[(size_t)k.bone].at, A = q.pt(k.a - o), E = q.pt(k.b - o), ab = E - A; f32 u = msat(dot(x - A, ab) / len2(ab)), r = mlerp(k.ra, k.rb, u); Vec3 v = x - A - ab * u; f32 l = len(v); if (l < r && l > 1e-5f) x += v * ((r - l) / l); } }; };
        // 脖子與肩膀比膠囊寬、也不圓：從靜止網格量「沿軸 × 繞軸」的半徑表，鬃毛貼著真正的表面，不會有一段陷進皮膚下
        struct Tube { int bone; Vec3 a, ax, X, Y; f32 L; std::vector<f32> R; }; const int NU = 16, NA = 40; std::vector<Tube> tubes;
        auto buildTubes = [&] {
            const u32 coat = B.m.mesh.aux.empty() ? 0 : B.m.mesh.aux[0] & 255;
            for (auto& s : std::vector<Cap>{{bCh, Vec3(0, 1.02f, -0.42f), Vec3(0, 1.31f, -0.72f), 0.40f, 0}, {bN[0], Vec3(0, 1.30f, -0.69f), Vec3(0, 1.425f, -0.86f), 0.26f, 0}, {bN[1], Vec3(0, 1.42f, -0.855f), Vec3(0, 1.545f, -0.97f), 0.20f, 0}}) {
                Tube k; k.bone = s.bone; k.a = s.a; k.L = len(s.b - s.a); k.ax = norm(s.b - s.a); k.X = Vec3(1, 0, 0); k.Y = norm(cross(k.ax, k.X)); k.R.assign((size_t)(NU * NA), 0);
                for (size_t i = 0; i < B.m.mesh.p.size(); i++) { if ((B.m.mesh.aux[i] & 255) != coat) continue; Vec3 d = B.m.mesh.p[i] - k.a; f32 h = dot(d, k.ax); if (h < 0 || h >= k.L) continue; Vec3 v = d - k.ax * h; f32 r = len(v); if (r > s.ra) continue; int u = mmin((int)(h / k.L * NU), NU - 1), an = mmin((int)((atan2f(dot(v, k.Y), dot(v, k.X)) / TAU + 0.5f) * NA), NA - 1); f32& c = k.R[(size_t)(u * NA + an)]; c = mmax(c, r); }
                for (int u = 0; u < NU; u++) for (int pass = 0; pass < NA; pass++) { bool any = false; for (int q = 0; q < NA; q++) { f32& c = k.R[(size_t)(u * NA + q)]; if (c <= 0) { c = k.R[(size_t)(u * NA + (q + NA - 1) % NA)]; any |= c <= 0; } } if (!any) break; }
                tubes.push_back(k);
            }
        };
        auto neck = [&](const Pose& P, Vec3& x) {
            for (auto& k : tubes) {
                const Xf& q = P.w[(size_t)k.bone]; const Vec3 o = B.m.skel.b[(size_t)k.bone].at; Vec3 d = q.inv(x) + o - k.a; f32 h = dot(d, k.ax); if (h < 0 || h >= k.L) continue; Vec3 v = d - k.ax * h; f32 l = len(v); if (l < 1e-4f || l > 0.42f) continue;
                f32 fu = mclamp(h / k.L * NU - 0.5f, 0.0f, NU - 1.001f), fa = (atan2f(dot(v, k.Y), dot(v, k.X)) / TAU + 0.5f) * NA - 0.5f; if (fa < 0) fa += NA; int u = (int)fu, an = (int)fa % NA; f32 a0 = fu - u, a1 = fa - floorf(fa); auto T = [&](int uu, int aa) { return k.R[(size_t)(uu * NA + aa % NA)]; };
                f32 r = mlerp(mlerp(T(u, an), T(u, an + 1), a1), mlerp(T(u + 1, an), T(u + 1, an + 1), a1), a0) + 0.004f; if (l < r) x += q.dir(v * ((r - l) / l));
            }
        };
        HairSimOpt o; o.damp = 3.0f; o.wind = 0.55f; if (!(w.useCache && cm.load(a, na, w))) { buildTubes(); auto cc = col(caps); simHair(B.mane, B.m.skel, w, pf, [&](const Pose& P, const HairRoot&, Vec3& x) { cc(P, x); neck(P, x); }, o, cm); if (w.useCache) cm.save(a); }
        HairSimOpt p; p.damp = 2.2f; p.wind = 0.8f; p.sub = 7; if (!(w.useCache && ct.load(b, nb, w))) { { auto cc = col(bc); simHair(B.tail, B.m.skel, w, pf, [&](const Pose& P, const HairRoot&, Vec3& x) { cc(P, x); }, p, ct); } if (w.useCache) ct.save(b); }
    }
    std::vector<DynPart> parts() const override { return {{B.m.mesh.p.size(), &B.m.mesh}, {mm.p.size(), &mm, &md}, {tm.p.size(), &tm, &td}}; }
    void writeGuides(int part, HairMap o) override { if (part == 1) hairGuides(B.mane, gm, cur, o); else hairGuides(B.tail, gt, cur, o); }
    void skinBones(std::vector<Mat34>& M) const override { M = boneMats(B.m, cur); }
    void eval(f32 t) override { if (t == evT) return; evT = t; pose(t, cur); cm.sample(t, gm); ct.sample(t, gt); }
    void write(int part, SkinOut o) override { if (part == 0) skinMesh(B.m, cur, o); else if (part == 1) writeHair(B.mane, gm, B.m.skel, cur, o); else writeHair(B.tail, gt, B.m.skel, cur, o); }
    bool mark(const std::string& n, Vec3* p) const override { auto it = B.m.marks.find(n); if (it != B.m.marks.end()) { *p = cur.w[(size_t)it->second.bone].pt(it->second.p - at(it->second.bone)); return true; } int b = B.m.skel.find(n); if (b < 0) return false; *p = cur.w[(size_t)b].p; return true; }
    bool frame(const std::string& n, Xf* x) const override { auto it = B.m.marks.find(n); int b = it != B.m.marks.end() ? it->second.bone : B.m.skel.find(n); if (b < 0 || !mark(n, &x->p)) return false; x->q = cur.w[(size_t)b].q; return true; }
    bool where(const std::string& n0, f32 t, Xf* x) const override { const std::string n = n0.empty() ? "head" : n0; auto it = B.m.marks.find(n); const int b = it != B.m.marks.end() ? it->second.bone : B.m.skel.find(n); if (b < 0) return false; Pose P; pose(t, P); const Xf& w = P.w[(size_t)b]; *x = Xf(it != B.m.marks.end() ? w.pt(it->second.p - at(b)) : w.p, w.q); return true; }
    Xf root(f32 t) const override { return path.at(*W, path.dist(t), 1.2f); }
};
ActorReg r1("horse", []() -> std::unique_ptr<Actor> { return std::make_unique<HorseActor>(); }, "會走路的馬：path、start（起點走了幾公尺）、side（離路線中心往右幾公尺）、speed、stride、color、saddle、bridle");
}  // namespace
}  // namespace i2m
