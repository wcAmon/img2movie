#include <array>
#include "take.h"

namespace i2m {
namespace {
struct Raw { std::vector<Vec3> root; std::vector<Quat> q; int n = 0; };                          // 面向 -Z
bool readRaw(const std::string& dir, Raw& o, std::string* err) {
    std::string a, b; if (!readFile(joinPath(dir, "local_rotations_xyzw.f32"), a) || !readFile(joinPath(dir, "root_positions.f32"), b)) { *err = "讀不到 " + dir + " 裡的 local_rotations_xyzw.f32 和 root_positions.f32（kimodo 的輸出）"; return false; }
    o.n = (int)(b.size() / 12); if (o.n < 2 || a.size() != (size_t)o.n * 30 * 16) { *err = dir + "：格數太少或大小不對"; return false; }
    const f32 *R = (const f32*)a.data(), *P = (const f32*)b.data(); o.root.resize((size_t)o.n); o.q.resize((size_t)o.n * 30);
    for (int t = 0; t < o.n; t++) { o.root[(size_t)t] = {-P[t * 3], P[t * 3 + 1], -P[t * 3 + 2]}; for (int j = 0; j < 30; j++) { const f32* s = R + (t * 30 + j) * 4; Quat q(-s[0], s[1], -s[2], s[3]); if (t && dot(q, o.q[(size_t)((t - 1) * 30 + j)]) < 0) q = {-q.x, -q.y, -q.z, -q.w}; o.q[(size_t)(t * 30 + j)] = q; } }
    return true;
}
f32 yawOf(Quat q) { Vec3 f = rot(q, Vec3(0, 0, -1)); if (len(xz(f)) < 0.25f) f = rot(q, Vec3(0, 1, 0)) * (f.y > 0 ? -1.0f : 1.0f); return atan2f(-f.x, -f.z); }      // 躺著的時候看頭頂的方向
void fk(const Skeleton& sk, Vec3 hip, const Quat* q, Xf* w) { for (int j = 0; j < 30; j++) { int p = sk.b[(size_t)j].parent; if (p < 0) w[0] = Xf(hip, q[0]); else w[j] = Xf(w[p].pt(sk.b[(size_t)j].at - sk.b[(size_t)p].at), norm(w[p].q * q[j])); } }
Quat euler(Vec3 d) { return qy(d.y * DEG) * qx(d.x * DEG) * qz(d.z * DEG); }
// kimodo 的動作，頭常常整段仰著（揮手平均仰 21 度）或低著：把平均的俯仰拉回接近水平，頭自己的擺動不變。彎腰、撿東西這種頭本來就大幅上下的，只收掉往上仰的部分
void level(const Skeleton& sk, Raw& r, int i0, int i1) {
    std::vector<f32> v; std::vector<Xf> w((size_t)r.n * 30); for (int t = 0; t < r.n; t++) { Xf* a = &w[(size_t)t * 30]; fk(sk, r.root[(size_t)t], &r.q[(size_t)t * 30], a); if (t >= i0 && t <= i1) v.push_back(asinf(mclamp(rot(a[HB_HEAD].q, Vec3(0, 0, -1)).y, -1.0f, 1.0f)) / DEG); }
    std::sort(v.begin(), v.end()); const f32 m = v[v.size() / 2], swing = v[v.size() * 9 / 10] - v[v.size() / 10], want = m > 3 ? 3 : m < -6 && swing < 8 ? -6 : m, d = (want - m) * DEG; if (fabsf(d) < 0.01f) return;
    for (int t = 0; t < r.n; t++) { const Xf* a = &w[(size_t)t * 30]; const Vec3 ax = rot(qy(yawOf(a[HB_CHEST].q)), Vec3(1, 0, 0)); Quat up = a[sk.b[HB_NECK1].parent].q; for (auto& e : {std::pair<int, f32>{HB_NECK1, 0.25f}, {HB_NECK2, 0.60f}, {HB_HEAD, 1.0f}}) { const Quat q = norm(qaxis(ax, d * e.second) * a[e.first].q); Quat& o = r.q[(size_t)(t * 30 + e.first)]; const Quat l = norm(conj(up) * q); o = dot(l, o) < 0 ? Quat(-l.x, -l.y, -l.z, -l.w) : l; up = q; } }
}
struct Seg { Raw raw; f32 t = 0, from = 0, to = 0, speed = 1, blend = 0.35f; bool loop = false, placed = false, turned = false, arrive = false; Vec3 at; f32 turn = 0; Xf al; Vec3 o; f32 y0 = 0, lift = 0; };
}  // namespace

std::string motionDir(const std::string& dir, const std::string& name) { std::string a = joinPath(dir, name); if (fileExists(joinPath(a, "root_positions.f32"))) return a; std::string b = joinPath(joinPath(I2M_ROOT, "assets/motion"), name); return fileExists(joinPath(b, "root_positions.f32")) ? b : a; }

bool presetPose(const std::string& n, Quat* q, f32* hipY) {
    for (int i = 0; i < 30; i++) q[i] = Quat(); *hipY = 1.010f; auto both = [&](int l, int r, Vec3 e) { q[r] = euler(e); q[l] = euler(Vec3(e.x, -e.y, -e.z)); };       // 寫右邊的，左邊鏡射
    if (n == "tpose") return true;
    if (n == "stand") { *hipY = 1.006f; both(HB_ARML, HB_ARMR, {0, 6, -77}); both(HB_FOREARML, HB_FOREARMR, {0, 15, 0}); both(HB_HANDL, HB_HANDR, {0, 6, -4}); both(HB_SHOULDERL, HB_SHOULDERR, {0, 0, -4}); both(HB_LEGL, HB_LEGR, {1, -5, 0}); both(HB_SHINL, HB_SHINR, {-2, 0, 0}); both(HB_FOOTL, HB_FOOTR, {1, -3, 0}); return true; }
    if (n == "sit") { *hipY = 0.545f; both(HB_ARML, HB_ARMR, {0, 24, -66}); both(HB_FOREARML, HB_FOREARMR, {0, 58, 0}); both(HB_HANDL, HB_HANDR, {0, 4, 6}); both(HB_LEGL, HB_LEGR, {84, -7, 0}); both(HB_SHINL, HB_SHINR, {-82, 0, 0}); both(HB_FOOTL, HB_FOOTR, {-2, -4, 0}); q[HB_SPINE1] = euler({4, 0, 0}); q[HB_SPINE2] = euler({-6, 0, 0}); q[HB_CHEST] = euler({-3, 0, 0}); q[HB_NECK1] = euler({5, 0, 0}); return true; }
    return false;
}

// 鎖骨跟著手臂走：手臂垂下時往下、舉高時往上。真人站著的時候鎖骨比水平低 10–20 度；不跟著動，肩膀看起來就像聳著。手臂本身的方向不變
static void easeShoulder(Quat* q, int sh, f32 side) {
    const Quat A = norm(q[sh] * q[sh + 1]); const f32 e = asinf(mclamp(rot(A, Vec3(side, 0, 0)).y, -1.0f, 1.0f)) / DEG, z = e * 0.18f; q[sh] = euler({0, 0, z * side}); q[sh + 1] = norm(conj(q[sh]) * A);
}

bool Take::load(GenCtx& c, const Json& j, const World& w, const Skeleton& sk, const std::string& where, f32 sc) {
    const f32 G = HUMAN_SOLE, TOE = sk.b[HB_TOEL].at.y, LR = (sk.b[0].at.y - G) / 1.010f;      // LR：這個人的腿是標準骨架的幾倍長；骨盆的高度和步幅一起縮放
    const int N = (int)ceilf((w.duration + 1 - t0) * fps) + 2; f.assign((size_t)N, Frame()); size_t bad = c.errors.size(); struct Step { int m, n0, n1; }; std::vector<Step> steps;
    if (j.has("motion")) {
        std::vector<Seg> S; auto one = [&](const Json& m, const std::string& at) {
            Seg s; std::string name = m.isStr() ? m.str() : m.str("clip", ""), err; if (!readRaw(motionDir(w.dir, name), s.raw, &err)) { c.error(at, err); return; } f32 L = (s.raw.n - 1) / 30.0f; s.to = L;
            if (m.isObj()) { s.t = m.f("t", 0); s.from = mclamp(m.f("from", 0), 0.0f, L); s.to = mclamp(m.f("to", L), s.from + 0.02f, L); s.speed = mmax(0.01f, m.f("speed", 1)); s.blend = mmax(0.0f, m.f("blend", 0.35f)); s.loop = m.boolean("loop", false); s.lift = m.f("lift", 0) / sc; s.arrive = m.boolean("arrive", false); s.turned = m.has("turn"); if (s.arrive && !S.empty() && !m.has("at")) c.error(at + ".arrive", "第二段以後要一起寫 at：走到哪裡停");
                if (m.has("at") || s.turned) { s.placed = m.has("at"); Vec3 v = m["at"].size() == 2 ? Vec3(m["at"][0].f(), 0, m["at"][1].f()) : m["at"].vec3(Vec3()); s.at = Vec3(v.x, v.y, -v.z) * (1 / sc); s.turn = m.f("turn", 0) * DEG; } m.str("note", ""); }
            int i0 = mclamp((int)(s.from * 30), 0, s.raw.n - 1); level(sk, s.raw, i0, mclamp((int)(s.to * 30), i0, s.raw.n - 1)); s.o = xz(s.raw.root[(size_t)i0]) * LR; s.y0 = yawOf(s.raw.q[(size_t)i0 * 30]);
            {   // 走路的片段本來就有一點歪（走 8 公尺偏 40 公分）：照「起點到停下的地方」擺正，停的地方才會在正前方。本來就要轉彎的不動
                // 走路時骨盆左右扭十幾度：和「整段平均面向哪裡」比，不是和開始的那一格比
                const int i1 = mclamp((int)(s.to * 30), i0, s.raw.n - 1); const Vec3 v = xz(s.raw.root[(size_t)i1] - s.raw.root[(size_t)i0]); const f32 dir = atan2f(-v.x, -v.z); f32 m = 0; for (int i = i0; i <= i1; i++) { const f32 e = yawOf(s.raw.q[(size_t)i * 30]) - dir; m += e - TAU * roundf(e / TAU); } if (len(v) > 0.4f && fabsf(m / (f32)(i1 - i0 + 1)) < 15 * DEG) s.y0 = dir;
            }
            // 地面：腳趾慢下來的時候應該剛好踩在地上
            for (auto& r : s.raw.root) r = r * LR; std::vector<f32> hs; Xf a[30], b[30]; for (int t = 1; t < s.raw.n; t++) { fk(sk, s.raw.root[(size_t)t - 1], &s.raw.q[(size_t)(t - 1) * 30], a); fk(sk, s.raw.root[(size_t)t], &s.raw.q[(size_t)t * 30], b); for (int z : {HB_TOEL, HB_TOER}) if (dist(a[z].p, b[z].p) * 30 < 0.25f) hs.push_back(b[z].p.y); }
            f32 up = G; if (hs.size() > 8) { std::nth_element(hs.begin(), hs.begin() + (long)(hs.size() / 8), hs.end()); up = mclamp(TOE - hs[hs.size() / 8], -0.15f, 0.15f); } for (auto& r : s.raw.root) r.y += up + s.lift;
            if (s.arrive) s.at -= rot(qy(s.turn - s.y0), xz(s.raw.root[(size_t)mclamp((int)(s.to * 30), i0, s.raw.n - 1)]) - s.o);      // at 是走完停下來的地方：往回推出發點
            S.push_back(std::move(s));
        };
        if (j["motion"].isArr()) for (size_t i = 0; i < j["motion"].size(); i++) one(j["motion"][i], where + strf(".motion[%zu]", i)); else one(j["motion"], where + ".motion"); if (c.errors.size() != bad) return false; if (S.empty()) { c.error(where + ".motion", "沒有任何片段"); return false; }
        std::stable_sort(S.begin(), S.end(), [](const Seg& a, const Seg& b) { return a.t < b.t; });
        auto sample = [&](const Seg& s, f32 t, Vec3& hip, Quat* q) {
            f32 x = mmax(0.0f, t - s.t) * s.speed, L = s.to - s.from; if (s.loop) { x = fmodf(x, 2 * L); if (x > L) x = 2 * L - x; } else x = mmin(x, L); x = (s.from + x) * 30; int i = mclamp((int)x, 0, s.raw.n - 2); f32 u = msat(x - i);
            Vec3 p = lerp(s.raw.root[(size_t)i], s.raw.root[(size_t)i + 1], u); Quat un = qy(-s.y0); p = rot(un, p - s.o); hip = s.al.pt(p); for (int k = 0; k < 30; k++) q[k] = nlerp(s.raw.q[(size_t)(i * 30 + k)], s.raw.q[(size_t)((i + 1) * 30 + k)], u); q[0] = norm(s.al.q * un * q[0]);
        };
        S[0].al = Xf(S[0].at, qy(S[0].turn));
        // 兩隻腳的腳趾在哪裡；回傳哪一隻踩穩了（1：左、2：右；沒踩穩＝還在走、在空中）
        auto feet = [&](const Seg& s, f32 t, Vec3* o) { Vec3 h; Quat q[30]; Xf a[30], b[30]; sample(s, t, h, q); fk(sk, h, q, a); sample(s, t + 0.1f, h, q); fk(sk, h, q, b); int on = 0; for (int m = 0; m < 2; m++) { const int z = m ? HB_TOER : HB_TOEL; o[m] = a[z].p; if (a[z].p.y < s.al.p.y + TOE + 0.06f && dist(a[z].p, b[z].p) < 0.03f) on |= 1 << m; } return on; };
        for (size_t i = 1; i < S.size(); i++) {
            Seg &s = S[i], &p = S[i - 1]; if (s.placed) { s.al = Xf(s.at, qy(s.turn)); continue; } Vec3 h; Quat q[30]; sample(p, s.t, h, q); const f32 was0 = yawOf(q[0]); f32 dy = s.turn - was0; dy -= TAU * roundf(dy / TAU); s.al = Xf(xz(h) + Vec3(0, p.al.p.y, 0), qy(s.turned ? s.turn : was0));      // 接著上一段結束的地方與方向繼續；只寫 turn 就在原地轉過去
            if (s.turned && s.blend == 0.35f) s.blend = mclamp(0.35f + fabsf(dy) * 0.32f, 0.35f, 1.2f);
            // 兩段的腳常常站在不一樣的地方（走路停下來是一前一後，發呆是併著的）。直接混合，腳會貼著地滑過去。
            // 真人是一隻腳不動，另一隻抬起來跨過去：位置差比較少的那隻對齊（整個人跟著挪幾公分），另一隻在混合的時候跨一小步
            // 下一段馬上要走的話，只有踩著的那隻要對齊，另一隻本來就會抬起來
            if (s.blend < 0.05f) continue; Vec3 A[2], B[2]; const int was = feet(p, s.t, A), on = was & feet(s, s.t + s.blend, B); if (!on) continue; const Vec3 D[2] = {xz(A[0] - B[0]), xz(A[1] - B[1])}; const int m = on == 1 ? 0 : on == 2 ? 1 : len(D[0]) < len(D[1]) ? 0 : 1; const f32 L = len(D[m ^ 1] - D[m]); if (len(D[m]) > 0.4f || L > 0.7f || (on == 3 && L < 0.04f)) continue;
            s.al.p += D[m]; if (was != 3 || L < 0.04f) continue; if (on == 3 && s.blend == 0.35f) s.blend = mclamp(0.3f + L * 1.2f, 0.35f, 0.7f); steps.push_back({m ^ 1, (int)lroundf((s.t - t0) * fps), (int)lroundf((s.t + s.blend - t0) * fps)});
        }
        for (int n = 0; n < N; n++) { f32 t = t0 + n / fps; Frame& o = f[(size_t)n]; size_t i = 0; while (i + 1 < S.size() && S[i + 1].t <= t) i++; sample(S[i], t, o.hip, o.q); if (i && t < S[i].t + S[i].blend) { Vec3 h; Quat q[30]; sample(S[i - 1], t, h, q); f32 k = ease((t - S[i].t) / S[i].blend); o.hip = lerp(h, o.hip, k); for (int z = 0; z < 30; z++) o.q[z] = nlerp(q[z], o.q[z], k); } }
    } else {                                                                  // 姿勢關鍵格
        struct K { f32 t; Vec3 hip; Quat q[30]; bool flow = false; }; std::vector<K> ks; auto one = [&](const Json& p, const std::string& at) {
            K k; std::string b = p.isStr() ? p.str() : p.str("base", "stand"); f32 hy; k.t = p.isObj() ? p.f("t", 0) : 0; k.flow = p.isObj() && p.boolean("flow", false); if (!presetPose(b, k.q, &hy)) { c.error(at, "沒有「" + b + "」這個姿勢（stand、sit、tpose）"); return; } k.hip = Vec3(0, hy * LR, 0);
            if (p.isObj()) { Vec3 m = p.vec3("move", Vec3()); k.hip += Vec3(m.x, m.y, -m.z) * (1 / sc); for (size_t e = 0; e < p.k.size(); e++) { int z = sk.find(p.k[e]); if (z >= 0 && z < 30) { Vec3 d = p.a[e].vec3(); p.a[e].markAll(); p[p.k[e].c_str()]; k.q[z] = euler(d); } } p.str("note", ""); }
            for (int m = 0; m < 2; m++) if (!p.isObj() || !p.has(m ? "RightShoulder" : "LeftShoulder")) easeShoulder(k.q, m ? HB_SHOULDERR : HB_SHOULDERL, m ? 1.0f : -1.0f);      // 自己寫了肩膀的就照寫的
            if (b == "sit" && j.has("seat")) {                                 // 椅面高度：臀部放到椅面上，腳還踩在原來的地方；太高（吧檯椅、車斗邊）就讓腳垂著
                f32 dy = sc != 1 ? j.f("seat", 0.455f * sc) / sc - (0.455f + 0.545f * (LR - 1)) : j.f("seat", 0.455f) - 0.455f; Xf x[30]; fk(sk, k.hip, k.q, x); k.hip.y += dy; if (fabsf(dy) < 0.16f) for (int m = 0; m < 2; m++) { int lg = m ? HB_LEGR : HB_LEGL; Vec3 H = x[lg].p + Vec3(0, dy, 0), A = x[lg + 2].p, v = A - H; f32 a = dist(x[lg].p, x[lg + 1].p), e = dist(x[lg + 1].p, x[lg + 2].p), L = mclamp(len(v), 0.05f, (a + e) * 0.998f); v = norm(v); A = H + v * L; Vec3 pk = x[lg + 1].p - x[lg].p; pk = norm(pk - v * dot(pk, v)); f32 cs = mclamp((a * a + L * L - e * e) / (2 * a * L), -1.0f, 1.0f); Vec3 K = H + v * (a * cs) + pk * (a * sqrtf(mmax(0.0f, 1 - cs * cs)));
                    Quat r1 = qbetween(norm(x[lg + 1].p - x[lg].p), norm(K - H)) * x[lg].q, r2 = qbetween(norm(x[lg + 2].p - x[lg + 1].p), norm(A - K)) * x[lg + 1].q; k.q[lg] = conj(x[HB_HIPS].q) * r1; k.q[lg + 1] = conj(r1) * r2; k.q[lg + 2] = conj(r2) * x[lg + 2].q; }
            } ks.push_back(k); };
        const Json& P = j["pose"]; if (P.isArr()) { for (size_t i = 0; i < P.size(); i++) { one(P[i], where + strf(".pose[%zu]", i)); if (ks.size() > 1 && ks.back().t < ks[ks.size() - 2].t) c.error(where + strf(".pose[%zu].t", i), "時間要由小到大"); } if (ks.empty() && c.errors.size() == bad) c.error(where + ".pose", "是空的；至少寫一個姿勢，例如 \"stand\""); } else if (!P.isNull()) one(P, where + ".pose"); else one(Json("stand"), where); if (c.errors.size() != bad) return false;
        // flow 的格子不停下來：照前後兩格的平均速度走過去。沒寫的速度是 0，也就是慢進慢出
        std::vector<std::array<f32, 123>> V(ks.size()); for (size_t i = 0; i < ks.size(); i++) { for (int c = 0; c < 3; c++) V[i][(size_t)c] = ks[i].hip[c]; for (size_t z = 0; z < 30; z++) { Quat q = ks[i].q[z]; const f32 m = i && q.x * V[i - 1][3 + z * 4] + q.y * V[i - 1][4 + z * 4] + q.z * V[i - 1][5 + z * 4] + q.w * V[i - 1][6 + z * 4] < 0 ? -1.0f : 1.0f; const f32 e[4] = {q.x * m, q.y * m, q.z * m, q.w * m}; for (size_t c = 0; c < 4; c++) V[i][3 + z * 4 + c] = e[c]; } }
        auto glide = [&](size_t i, f32 u, f32 dt, Frame& o) {
            const f32 u2 = u * u, u3 = u2 * u; auto v = [&](size_t k, size_t c) { return ks[k].flow && k > 0 && k + 1 < ks.size() && ks[k + 1].t > ks[k - 1].t ? (V[k + 1][c] - V[k - 1][c]) / (ks[k + 1].t - ks[k - 1].t) : 0.0f; };
            auto at = [&](size_t c) { return V[i][c] * (2 * u3 - 3 * u2 + 1) + V[i + 1][c] * (3 * u2 - 2 * u3) + (v(i, c) * (u3 - 2 * u2 + u) + v(i + 1, c) * (u3 - u2)) * dt; };
            o.hip = Vec3(at(0), at(1) + G, at(2)); for (size_t z = 0; z < 30; z++) o.q[z] = norm(Quat(at(3 + z * 4), at(4 + z * 4), at(5 + z * 4), at(6 + z * 4)));
        };
        for (int n = 0; n < N; n++) {
            f32 t = t0 + n / fps; Frame& o = f[(size_t)n]; size_t i = 0; while (i + 1 < ks.size() && ks[i + 1].t <= t) i++; const K &a = ks[i], &b = ks[mmin(i + 1, ks.size() - 1)]; f32 u = b.t > a.t ? ease((t - a.t) / (b.t - a.t)) : 0; o.hip = lerp(a.hip, b.hip, u) + Vec3(0, G, 0); for (int z = 0; z < 30; z++) o.q[z] = nlerp(a.q[z], b.q[z], u);
            if ((a.flow || b.flow) && b.t > a.t && t > a.t) glide(i, (t - a.t) / (b.t - a.t), b.t - a.t, o);
            // 活著的樣子：呼吸、重心慢慢晃
            f32 br = sinf(t * TAU / 3.9f); o.q[HB_SPINE2] = o.q[HB_SPINE2] * qx(0.007f * br); o.q[HB_CHEST] = o.q[HB_CHEST] * qx(0.010f * br); o.q[HB_SPINE1] = o.q[HB_SPINE1] * euler(Vec3(0.6f * noise1(t * 0.31f, 11), 1.2f * noise1(t * 0.27f, 12), 0.9f * noise1(t * 0.23f, 13))); o.q[HB_NECK2] = o.q[HB_NECK2] * euler(Vec3(1.2f * noise1(t * 0.41f, 14), 3.0f * noise1(t * 0.33f, 15), 0)); for (int z : {HB_ARML, HB_ARMR}) o.q[z] = o.q[z] * euler(Vec3(0, 1.2f * noise1(t * 0.37f, 20 + (u32)z), 0.8f * br * (z == HB_ARMR ? 1.0f : -1.0f)));
        }
    }
    // 踩住的腳釘在同一點（離地前後幾格淡入淡出）
    std::vector<Vec3> toe[2]; for (int m = 0; m < 2; m++) toe[m].resize((size_t)N); for (int n = 0; n < N; n++) { Xf x[30]; fk(sk, f[(size_t)n].hip, f[(size_t)n].q, x); toe[0][(size_t)n] = x[HB_TOEL].p; toe[1][(size_t)n] = x[HB_TOER].p; }
    for (int m = 0; m < 2; m++) {
        std::vector<u8> on((size_t)N, 0); for (int n = 1; n + 1 < N; n++) on[(size_t)n] = dist(toe[m][(size_t)n + 1], toe[m][(size_t)n - 1]) * fps * 0.5f < 0.28f && toe[m][(size_t)n].y < TOE + 0.045f; on[0] = on[1]; on[(size_t)N - 1] = on[(size_t)N - 2]; std::vector<Vec3> fx((size_t)N); for (auto& s : steps) if (s.m == m) for (int n = s.n0 + 1; n < s.n1 && n < N; n++) if (n >= 0) on[(size_t)n] = 0;
        for (int n = 0; n < N;) { if (!on[(size_t)n]) { n++; continue; } int e = n; Vec3 s; while (e < N && on[(size_t)e]) { s += toe[m][(size_t)e]; e++; } if (e - n < 4) { for (int z = n; z < e; z++) on[(size_t)z] = 0; n = e; continue; }
            s = s / (f32)(e - n); f32 far_ = 0; for (int z = n; z < e; z++) far_ = mmax(far_, dist(toe[m][(size_t)z], s)); if (far_ > 0.10f) { for (int z = n; z < e; z++) { Vec3 a; f32 k = 0; for (int y = -7; y <= 7; y++) if (z + y >= n && z + y < e) { a += toe[m][(size_t)(z + y)]; k++; } fx[(size_t)z] = a / k - toe[m][(size_t)z]; } } else for (int z = n; z < e; z++) fx[(size_t)z] = s - toe[m][(size_t)z];       // 慢慢挪的腳（重心轉移）只抹平抖動
            for (int z = n; z < e; z++) fx[(size_t)z].y = TOE - toe[m][(size_t)z].y; n = e; }
        for (int n = 0; n < N; n++) { if (on[(size_t)n]) { f[(size_t)n].fix[m] = fx[(size_t)n]; continue; } for (int k = 1; k <= 6; k++) { if (n + k < N && on[(size_t)(n + k)]) { f[(size_t)n].fix[m] = fx[(size_t)(n + k)] * (1 - ease(k / 7.0f)); break; } if (n - k >= 0 && on[(size_t)(n - k)]) { f[(size_t)n].fix[m] = fx[(size_t)(n - k)] * (1 - ease(k / 7.0f)); break; } } }
        for (auto& s : steps) if (s.m == m && s.n0 >= 0 && s.n1 < N && s.n1 > s.n0 + 1) {      // 跨過去的那一步：先抬起來再往前，落地前停住
            const Vec3 a = toe[m][(size_t)s.n0] + f[(size_t)s.n0].fix[m], b = toe[m][(size_t)s.n1] + f[(size_t)s.n1].fix[m]; const f32 up = mclamp(dist(a, b) * 0.35f, 0.03f, 0.07f);
            for (int n = s.n0 + 1; n < s.n1; n++) { const f32 u = (f32)(n - s.n0) / (f32)(s.n1 - s.n0); f[(size_t)n].fix[m] = lerp(a, b, ease(msat((u - 0.12f) / 0.76f))) + Vec3(0, up * sinf(PI * u), 0) - toe[m][(size_t)n]; }
        }
    }
    // 給鏡頭跟拍的平滑位置與朝向
    std::vector<f32> yw((size_t)N); for (int n = 0; n < N; n++) { yw[(size_t)n] = yawOf(f[(size_t)n].q[0]); if (n) { f32 d = yw[(size_t)n] - yw[(size_t)n - 1]; yw[(size_t)n] -= TAU * roundf(d / TAU); } }
    const int H = (int)(fps * 0.6f); for (int n = 0; n < N; n++) { Vec3 p; f32 y = 0, k = 0; for (int e = -H; e <= H; e++) { int q = mclamp(n + e, 0, N - 1); f32 g = 1 - sq((f32)e / (H + 1)); p += f[(size_t)q].hip * g; y += yw[(size_t)q] * g; k += g; } f[(size_t)n].mid = xz(p / k); f[(size_t)n].yaw = y / k; }
    return true;
}
void Take::at(f32 t, Frame& o) const {
    f32 x = mclamp((t - t0) * fps, 0.0f, (f32)f.size() - 1.001f); int i = (int)x; f32 u = x - i; const Frame &a = f[(size_t)i], &b = f[(size_t)i + 1]; o.hip = lerp(a.hip, b.hip, u); for (int k = 0; k < 30; k++) o.q[k] = nlerp(a.q[k], b.q[k], u); for (int m = 0; m < 2; m++) o.fix[m] = lerp(a.fix[m], b.fix[m], u); o.yaw = mlerp(a.yaw, b.yaw, u); o.mid = lerp(a.mid, b.mid, u);
}
}  // namespace i2m
