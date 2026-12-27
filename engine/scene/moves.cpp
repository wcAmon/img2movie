#include "moves.h"

#include <algorithm>

namespace i2m {
namespace {
enum { HIPS, CHEST, HEAD, ELBOWL, ELBOWR, HANDL, HANDR, KNEEL, KNEER, ANKLEL, ANKLER, TOEL, TOER, NPT };
const char* const PT[NPT][2] = {{"Hips", "身體"}, {"Chest", "胸口"}, {"head", "頭"}, {"LeftForeArm", "左手肘"}, {"RightForeArm", "右手肘"}, {"hand.L", "左手"}, {"hand.R", "右手"}, {"LeftShin", "左膝"}, {"RightShin", "右膝"}, {"LeftFoot", "左腳"}, {"RightFoot", "右腳"}, {"LeftToeBase", "左腳"}, {"RightToeBase", "右腳"}};
const f32 FPS = 24;
struct Track {
    const Actor* a = nullptr; int n = 0; bool rides = false; std::vector<Xf> x;      // rides：坐在、站在別的角色上
    const Xf& at(int i, int k) const { return x[(size_t)(mclamp(i, 0, n - 1) * NPT + k)]; }
    Vec3 p(int i, int k) const { return at(i, k).p; }
};
std::string cm(f32 m) { return strf("%.0f 公分", m * 100); }
std::string sec(int i) { return strf("第 %.1f 秒", i / FPS); }
bool isPerson(const Actor& a) { Xf q, h; return a.where("LeftToeBase", 0, &q) && a.where("head", 0, &h) && dist(q.p, h.p) > 0.1f; }      // 沒有腳的角色，問哪一點都回同一個地方
int facing(const Xf& x) { const Vec3 f = x.dir(Vec3(0, 0, -1)); return (int)lroundf(atan2f(-f.x, -f.z) / DEG); }      // 和檔案裡的 turn 一樣算
// 身體當成幾節兩頭圓的橢圓柱：p 到 q 是中軸，a、b、c 是往右、往前、沿著軸各圓出去多少。手和小腿不算：牽手、搭肩、擁抱、扶著本來就會碰到
struct Limb { Vec3 p, q, a, b, c; };
struct Body { const Actor* who = nullptr; bool person = false; std::vector<Limb> x; const Limb* limb(int i) const { return &x[(size_t)i * 2]; } };      // 每一格兩節：人是軀幹、大腿；馬是身體、脖子
f32 overlap(const Limb& A, const Limb& B) {      // 最少要推開多遠才分得開；負的是還隔著。兩節在每一個方向上都疊到，才是真的疊到
    static const std::vector<Vec3> dirs = [] { std::vector<Vec3> d; for (int i = 0; i < 240; i++) { const f32 y = 1 - (i + 0.5f) / 120, r = sqrtf(1 - y * y), a = (f32)i * 2.39996f; d.push_back(Vec3(r * cosf(a), y, r * sinf(a))); } return d; }();
    auto far = [](const Limb& l, Vec3 n) { return mmax(dot(l.p, n), dot(l.q, n)) + sqrtf(sq(dot(l.a, n)) + sq(dot(l.b, n)) + sq(dot(l.c, n))); };
    f32 d = 1e9f; for (Vec3 n : dirs) if ((d = mmin(d, far(A, n) + far(B, n * -1.0f))) < 0) break; return d;
}
f32 overlap(const Limb* A, const Limb* B) { return len2(A[0].p - B[0].p) > 9 ? -1 : mmax(overlap(A[0], B[0]), mmax(overlap(A[0], B[1]), overlap(A[1], B[0]))); }
f32 apart(const Limb* A, const Limb* B) {      // 兩條中軸最近的地方離多遠
    f32 d = 1e9f; for (int k = 0; k < 3; k++) { const Limb &l = A[k == 2], &m = B[k == 1]; const Vec3 e = m.q - m.p; for (int i = 0; i <= 16; i++) { const Vec3 x = lerp(l.p, l.q, (f32)i / 16); d = mmin(d, dist(x, m.p + e * msat(dot(x - m.p, e) / mmax(1e-6f, len2(e))))); } } return d;
}
Body personBody(const Track& t) {
    Body b; b.who = t.a; b.person = true; b.x.resize((size_t)t.n * 2); const f32 s = dist(t.p(0, HIPS), t.p(0, HEAD)) / 0.62f; const Vec3 X(1, 0, 0), Z(0, 0, -1);
    for (int i = 0; i < t.n; i++) {
        const Xf &H = t.at(i, HIPS), &C = t.at(i, CHEST); const Vec3 r = norm(H.dir(X) + C.dir(X)), f = norm(H.dir(Z) + C.dir(Z)), knee = (t.p(i, KNEEL) + t.p(i, KNEER)) * 0.5f, w = H.dir(X);
        b.x[(size_t)i * 2] = {H.p, lerp(C.p, t.p(i, HEAD), 0.35f), r * (0.15f * s), f * (0.14f * s), norm(C.p - H.p) * (0.08f * s)};
        b.x[(size_t)i * 2 + 1] = {H.p, knee, w * (0.13f * s), norm(cross(w, norm(knee - H.p))) * (0.08f * s), Vec3()};
    }
    return b;
}
// 面對面貼著：擁抱的時候胸口會擠扁、上身會往前靠，多讓 5 公分才不會亂報
bool facingEach(const Body& a, const Body& b, int i) { const Limb &x = *a.limb(i), &y = *b.limb(i); return a.person && b.person && dot(norm(x.b), norm(y.b)) < -0.5f && dot(norm(xz(y.p - x.p)), norm(x.b)) > 0.5f; }
bool isHorse(const Actor& a) { Xf q, h; return a.where("withers", 0, &q) && a.where("hoof.FR", 0, &h) && dist(q.p, h.p) > 0.5f; }
Body horseBody(const Actor& a, int n) {
    Body b; b.who = &a; b.x.resize((size_t)n * 2);
    parallelFor((size_t)n, [&](size_t i) {
        Xf r, k, h; const f32 t = (f32)i / FPS; a.where("root", t, &r); a.where("neck1", t, &k); a.where("poll", t, &h); const Vec3 R = r.dir(Vec3(1, 0, 0)), U = r.dir(Vec3(0, 1, 0)), ax = norm(k.p - r.p), nk = norm(h.p - k.p);
        b.x[i * 2] = {r.p - U * 0.17f, lerp(r.p, k.p, 0.7f) - U * 0.17f, R * 0.27f, U * 0.30f, ax * 0.33f}; b.x[i * 2 + 1] = {k.p, h.p, R * 0.09f, norm(cross(R, nk)) * 0.13f, Vec3()};
    }, 8);
    return b;
}
bool leansOn(const Actor* a, const Actor* b) { std::vector<const Actor*> go{a}; for (size_t i = 0; i < go.size() && i < 32; i++) go[i]->leans(go); return std::find(go.begin() + 1, go.end(), b) != go.end(); }      // 隔著一層也算（坐在騎馬的人身上）
}  // namespace

std::vector<std::string> walksOf(const Film& F) {
    std::vector<std::string> out; const int N = mmax(2, (int)(F.duration * FPS) + 1);
    for (auto& a : F.actors) if (isPerson(*a)) {
        std::vector<Xf> x((size_t)N); for (int i = 0; i < N; i++) x[(size_t)i] = a->root((f32)i / FPS); auto fast = [&](int i) { return i > 0 && i < N && dist(xz(x[(size_t)i].p), xz(x[(size_t)i - 1].p)) * FPS > 0.15f; };
        for (int i = 1; i < N; i++) if (fast(i)) { int e = i; f32 L = 0; for (int gap = 0; e < N && gap < 8; e++) { gap = fast(e) ? 0 : gap + 1; L += dist(xz(x[(size_t)e].p), xz(x[(size_t)e - 1].p)); } const int z = mmin(e, N) - 1; const Vec3 p = x[(size_t)i - 1].p, q = x[(size_t)z].p; if (L > 0.4f) out.push_back(a->id + strf("：%.1f–%.1f 秒走了 %.1f 公尺，從 [%.2f, %.2f] 到 [%.2f, %.2f]，面向 %d 度", (i - 1) / FPS, z / FPS, L, p.x, p.z, q.x, q.z, facing(x[(size_t)z]))); i = e; }
    }
    return out;
}
std::vector<std::string> whereAt(const Film& F, f32 t) {
    std::vector<std::string> out; auto z = [](f32 a) { return fabsf(a) < 0.005f ? 0.0f : a; }; auto v = [&](Vec3 p) { return strf("[%.2f, %.2f, %.2f]", z(p.x), z(p.y), z(p.z)); };
    for (auto& a : F.actors) {
        const Xf r = a->root(t); std::string s = a->id + "：" + (isPerson(*a) ? strf("站在 [%.2f, %.2f]", z(r.p.x), z(r.p.z)) : "在 " + v(r.p)) + strf("、面向 %d 度", facing(r)); Xf q;
        if (isPerson(*a)) for (auto& n : {std::pair<const char*, const char*>{"head", "頭"}, {"hand.R", "右手"}, {"hand.L", "左手"}, {"RightToeBase", "右腳尖"}, {"LeftToeBase", "左腳尖"}}) if (a->where(n.first, t, &q)) s += std::string("；") + n.second + " " + v(q.p);
        out.push_back(s);
    }
    return out;
}

std::vector<std::string> checkMoves(const Film& F, int* people) {
    std::vector<std::string> out; std::vector<Track> T; const int N = mmax(2, (int)(F.duration * FPS) + 1);
    for (auto& a : F.actors) {
        if (!isPerson(*a)) continue;
        Track t; t.a = a.get(); t.n = N; t.x.resize((size_t)N * NPT); std::vector<const Actor*> on; a->leans(on); t.rides = !on.empty();
        parallelFor((size_t)N, [&](size_t i) { for (int k = 0; k < NPT; k++) a->where(PT[k][0], (f32)i / FPS, &t.x[i * NPT + (size_t)k]); }, 8); T.push_back(std::move(t));
    }
    if (people) *people = (int)T.size();
    std::vector<bool> cut((size_t)N + 1, false); for (auto& s : F.shots) for (int d = -1; d <= 1; d++) { const int i = (int)lroundf(s.from * FPS) + d; if (i >= 0 && i <= N) cut[(size_t)i] = true; }      // 換鏡頭的那一格怎麼跳都看不見
    for (auto& t : T) {
        const std::string who = t.a->id + "："; auto step = [&](int i, int k) { const Vec3 h = t.p(i, HIPS) - t.p(i - 1, HIPS); return k == HIPS ? len(h) : len(t.p(i, k) - t.p(i - 1, k) - h); };
        // 突然跳一下：這一格動的距離，比前後各隔一格的時候大得多（拍手、揮手再快，前後幾格也是快的）
        for (int i = 3, last = -99; i < N - 3; i++) {
            if (i - last < 12 || cut[(size_t)i]) continue; f32 b = 0; int bk = 0;
            for (int k = 0; k < NPT; k++) { const f32 v = step(i, k); if (v < 0.04f) continue; const f32 s = v - 3 * mmax(mmax(step(i - 2, k), step(i - 3, k)), mmax(step(i + 2, k), step(i + 3, k))); if (s > b) b = s, bk = k; }
            if (b > 0.04f) { out.push_back(who + sec(i) + PT[bk][1] + "突然跳了 " + cm(step(i, bk)) + "。兩段動作差太多、混合太短：blend 寫 0.35 以上，或中間夾一段 idle"); last = i; }
        }
        for (int i = 1, on = 0; i < N; i++) { const bool fast = !t.rides && len(t.p(i, HIPS) - t.p(i - 1, HIPS)) * FPS > 4.5f && !cut[(size_t)i]; if (fast && !on) out.push_back(who + sec(i) + strf("整個人用每秒 %.0f 公尺移動", len(t.p(i, HIPS) - t.p(i - 1, HIPS)) * FPS) + "。那一段的 at 是相對於角色的 [右, 前]，要接著上一段的地方就不要寫 at；真的要瞬間換地方，在換鏡頭的同一秒換，寫 \"blend\": 0"); on = fast; }
        // 腳：貼著地卻一直在平移＝打滑；陷進地裡；兩隻腳都懸空
        if (!t.rides) {
            auto high = [&](int i, int k) { const Vec3 q = t.p(i, k); return q.y - F.world.floor(q.x, q.z, q.y); };
            for (int k : {TOEL, TOER}) {
                f32 run = 0, best = 0, deep = 0; int c = 0, at = 0, in = 0, din = 0;
                for (int i = 1; i < N; i++) {
                    const f32 h = high(i, k), v = len(xz(t.p(i, k) - t.p(i - 1, k))); if (h < 0.045f && v * FPS > 0.12f && v * FPS < 1.5f) { run += v; if (++c >= 4 && run > best) best = run, at = i - c + 1; } else run = 0, c = 0;
                    in = h < -0.03f ? in + 1 : 0; if (in >= 3 && -h > deep) deep = -h, din = i;
                }
                if (best > 0.15f) out.push_back(who + sec(at) + "起" + PT[k][1] + "貼著地滑了 " + cm(best) + "。走路要用 path，或讓片段自己走；兩段接起來的地方，前一段先停穩");
                if (deep > 0) out.push_back(who + sec(din) + PT[k][1] + "陷進地裡 " + cm(deep));
            }
            // 片段播完會停在最後一格（活著的人會呼吸，不會整個人一動也不動）：停下來的時候有一隻腳還在半空
            for (int i = 1, c = 0; i < N; i++) {
                f32 mv = 0; for (int k = 0; k < NPT; k++) mv = mmax(mv, len(t.p(i, k) - t.p(i - 1, k))); c = mv < 0.0003f ? c + 1 : 0; const f32 a = high(i, TOEL), b = high(i, TOER); const Vec3 h = t.p(i, HIPS);
                if (c == 10 && fabsf(a - b) > 0.06f && h.y - mmin(t.p(i, TOEL).y, t.p(i, TOER).y) > 1.2f * dist(h, t.p(i, HEAD))) { out.push_back(who + sec(i - 10) + "片段播完，整個人停在半路上：" + (a > b ? "左腳" : "右腳") + "還離地 " + cm(mmax(a, b)) + "。後面接一段（idle、另一個片段），或在那之前換鏡頭"); break; }
            }
            for (int i = 0, c = 0; i < N; i++) {
                const f32 a = high(i, TOEL), b = high(i, TOER), lo = mmin(a, b); const bool hang = lo > 0.12f && t.p(i, HIPS).y - mmin(t.p(i, TOEL).y, t.p(i, TOER).y) > 0.6f * dist(t.p(i, HIPS), t.p(i, HEAD)) / 0.62f; c = hang ? c + 1 : 0;
                if (c == 20) { out.push_back(who + sec(i - 19) + "起兩隻腳都懸空 " + cm(lo) + "。站在東西上面的話，那個東西的 place 要寫 \"floor\": true"); break; }
            }
        }
        // 手穿進身體：軀幹當成跟著脊椎的橢圓柱（比真的瘦一點，衣服不算），頭當成球
        const f32 s = dist(t.p(0, HIPS), t.p(0, HEAD)) / 0.62f;
        for (int k : {HANDL, HANDR}) for (int i = 0, c = 0; i < N; i++) {
            const Xf &H = t.at(i, HIPS), &C = t.at(i, CHEST); const Vec3 ax = C.p - H.p, h = t.p(i, k); const f32 u = dot(h - H.p, ax) / mmax(len2(ax), 1e-6f); f32 deep = 0.075f * s - dist(h, t.p(i, HEAD)); const char* what = "頭";
            if (u > -0.1f && u < 1.7f) { const Vec3 d = h - (H.p + ax * u), r = norm(H.dir(Vec3(1, 0, 0)) + C.dir(Vec3(1, 0, 0))), f = norm(H.dir(Vec3(0, 0, -1)) + C.dir(Vec3(0, 0, -1))); const f32 e = sqrtf(sq(dot(d, r) / (0.135f * s)) + sq((dot(d, f) - 0.035f * s) / (0.095f * s))), q = (1 - e) * 0.095f * s; if (q > deep) deep = q, what = "身體"; }
            c = deep > 0.02f ? c + 1 : 0; if (c == 4) { out.push_back(who + sec(i - 3) + PT[k][1] + "穿進" + what + "裡面 " + cm(deep) + "。hands 往外、往前移，或換一段動作"); break; }
        }
        // 走過東西裡面：腰和膝蓋這一格到下一格的線段，有沒有穿過擺在場景裡的東西（葉子、草、水不算）
        Box3 all; for (int i = 0; i < N; i++) { all.add(t.p(i, HIPS)); all.add((t.p(i, KNEEL) + t.p(i, KNEER)) * 0.5f); }
        if (!t.rides && len(xz(all.size())) > 0.3f) for (auto& it : F.items) {
            if (it.id == "ground" || !it.model || it.model->mesh.idx.empty()) continue; const Mesh& m = it.model->mesh; const Mat34 inv = inverse(it.xf); Box3 b = m.bounds(), w; for (int c = 0; c < 8; c++) w.add(it.xf.pt(Vec3(c & 1 ? b.hi.x : b.lo.x, c & 2 ? b.hi.y : b.lo.y, c & 4 ? b.hi.z : b.lo.z)));
            if (w.lo.x > all.hi.x || w.hi.x < all.lo.x || w.lo.y > all.hi.y || w.hi.y < all.lo.y || w.lo.z > all.hi.z || w.hi.z < all.lo.z) continue; Bvh bvh; bool hit = false;
            for (int i = 1; i < N && !hit; i++) for (int part = 0; part < 2 && !hit; part++) {
                auto P = [&](int f) { return part ? (t.p(f, KNEEL) + t.p(f, KNEER)) * 0.5f : t.p(f, HIPS); }; const Vec3 a = P(i - 1), e = P(i); if (dist(a, e) < 0.004f || mmax(a.x, e.x) < w.lo.x || mmin(a.x, e.x) > w.hi.x || mmax(a.z, e.z) < w.lo.z || mmin(a.z, e.z) > w.hi.z || a.y < w.lo.y || a.y > w.hi.y) continue;
                if (bvh.empty()) bvh.build(m); const Vec3 o = inv.pt(a), d = inv.pt(e) - o; const Hit g = bvh.ray(o, norm(d), len(d)); if (!g.ok()) continue;
                const u32 tri = bvh.order[g.tri], slot = m.aux.empty() ? 0 : m.aux[m.idx[tri * 3]] & 255, kind = slot < it.model->mats.size() ? it.model->mats[slot].kind : K_PLAIN; if (kind == K_LEAF || kind == K_GRASS || kind == K_PETAL || kind == K_WATER) continue;
                hit = true; out.push_back(who + sec(i) + "從「" + it.id + "」裡面穿過去");
            }
        }
    }
    // 兩個身體疊在一起：每一對、每一格都量，從疊到最深的那一段說起
    std::vector<Body> B; for (auto& t : T) B.push_back(personBody(t)); for (auto& a : F.actors) if (isHorse(*a)) B.push_back(horseBody(*a, N));
    for (size_t a = 0; a < B.size(); a++) for (size_t b = a + 1; b < B.size(); b++) {
        if (leansOn(B[a].who, B[b].who) || leansOn(B[b].who, B[a].who)) continue;      // 騎著、抱在身上的本來就貼著
        struct Run { int from, to, at; f32 deep; }; Run r{}, best{}; int runs = 0;
        for (int i = 0, c = 0; i <= N; i++) {
            const f32 d = i < N ? overlap(B[a].limb(i), B[b].limb(i)) : 0;
            if (d > (i < N && facingEach(B[a], B[b], i) ? 0.08f : 0.03f)) { if (!c++) r = {i, i, i, d}; r.to = i; if (d > r.deep) r.deep = d, r.at = i; } else { if (c >= 4) { runs++; if (r.deep > best.deep) best = r; } c = 0; }
        }
        if (runs) out.push_back(B[a].who->id + "、" + B[b].who->id + "：" + strf("第 %.1f–%.1f 秒身體疊在一起，最多 ", best.from / FPS, best.to / FPS) + cm(best.deep) + strf("（第 %.1f 秒，中心只離 ", best.at / FPS) + cm(apart(B[a].limb(best.at), B[b].limb(best.at))) + "）" + (runs > 1 ? strf("，另外還有 %d 次", runs - 1) : "") + "。把其中一個的 at 或路線移開；要坐在、抱在對方身上就寫 on");
    }
    return out;
}
}  // namespace i2m
