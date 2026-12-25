// 韁繩：從馬銜的兩個環出發，穿過一隻手、垂成弧線、穿過另一隻手，末端連成一圈。質點鏈＋距離約束，掃成扁的皮帶。
#include "rig.h"

namespace i2m {
namespace {

struct ReinsActor : Actor {
    Model M; const World* W = nullptr; std::string from[2], hold, end, body, key; f32 width = 0.017f, thick = 0.0042f, drape = 1.02f, loop = 0.58f, slack = 1.03f, sp = 0.024f; PointCache pc; std::vector<Vec3> cur, face; Vec3 fwd; Mesh mesh; int N = 0; Actor *holder = nullptr;
    struct Node { int mk = -1; f32 rest = 0; };                                // mk ≥ 0：釘在第幾個追蹤點
    std::vector<Node> nd; int R = 0; static constexpr int SUB = 3, SEC = 8;
    int order() const override { return 2; }
    bool init(GenCtx& c, const Json& j, World& w, const std::string& where) override {
        W = &w; if (j["from"].size() != 2) { c.error(where + ".from", "要寫兩個點，例如 [\"horse.bit.L\", \"horse.bit.R\"]"); return false; } for (int i = 0; i < 2; i++) from[i] = j["from"][(size_t)i].str("");
        hold = j.str("hold", ""); end = j.str("end", ""); if (hold.empty() || end.empty()) { c.error(where, "要寫 hold（先經過的手）與 end（另一隻手），例如 \"woman.R\"、\"woman.L\""); return false; }
        width = j.f("width", width); drape = j.f("drape", drape); loop = j.f("loop", loop); slack = j.f("slack", slack); key = j.dump(); c.slot(M, j.str("mat", "leather"), where); mats = M.mats; return true;
    }
    static bool split(const std::string& s, std::string& a, std::string& b) { size_t d = s.find('.'); if (d == std::string::npos) return false; a = s.substr(0, d); b = s.substr(d + 1); return true; }
    void prepare(World& w, const std::vector<std::unique_ptr<Actor>>& all) override {
        auto find = [&](const std::string& s, std::string& m) -> Actor* { std::string a; if (!split(s, a, m)) return nullptr; for (auto& x : all) if (x->id == a) return x.get(); return nullptr; };
        // 追蹤點：0、1 銜環；2–4 先經過的手（拇指端、中心、小指端）；5–7 另一隻手；8 以後是身體的碰撞膠囊端點
        struct Tr { Actor* a; std::string m; }; std::vector<Tr> tr; std::string m; for (int i = 0; i < 2; i++) { Actor* a = find(from[i], m); tr.push_back({a, m}); } Actor* h = find(hold, m); std::string hs = m; Actor* e = find(end, m); std::string es = m; holder = h; if (!tr[0].a || !tr[1].a || !h || !e) { LOG("⚠ %s：找不到要接的角色", id.c_str()); return; }
        for (const char* q : {"thumb.", "hand.", "pinky."}) tr.push_back({h, q + hs}); for (const char* q : {"thumb.", "hand.", "pinky."}) tr.push_back({e, q + es});
        struct Cap { int a, b; f32 ra, rb; }; std::vector<Cap> caps; auto cap = [&](const char* a, const char* b, f32 ra, f32 rb) { Vec3 t; h->eval(w.simT0()); if (!h->mark(a, &t) || !h->mark(b, &t)) return; caps.push_back({(int)tr.size(), (int)tr.size() + 1, ra, rb}); tr.push_back({h, a}); tr.push_back({h, b}); };
        cap("LeftLeg", "LeftShin", 0.100f, 0.080f); cap("RightLeg", "RightShin", 0.100f, 0.080f); cap("Hips", "Spine2", 0.150f, 0.145f);
        const f32 pre = 1.5f; const int F = (int)((w.simSpan() + pre) * w.fps) + 6; const size_t K = tr.size(); std::vector<Vec3> T((size_t)F * K);
        for (int f = 0; f < F; f++) { f32 t = w.simT0() - pre + (f - 1) / w.fps; tr[0].a->eval(t); if (h != tr[0].a) h->eval(t); if (e != h && e != tr[0].a) e->eval(t); for (size_t k = 0; k < K; k++) tr[k].a->mark(tr[k].m, &T[(size_t)f * K + k]); }
        auto at = [&](f32 t, size_t k) { f32 x = mclamp((mmax(t, w.simT0()) - w.simT0() + pre) * w.fps + 1, 1.0f, (f32)F - 2.001f);      // 開拍前先停在第一格的姿勢，等繩子靜下來
            int i = (int)x; const Vec3* q = &T[(size_t)i * K + k]; return catmull(q[-(i64)K], q[0], q[K], q[2 * K], x - i); };
        // 一整條的排法：環 → 手 → 弧 → 另一隻手 → 圈 → 回來
        f32 L1[2] = {0, 0}; for (int f = 0; f < F; f++) for (int i = 0; i < 2; i++) L1[i] = mmax(L1[i], dist(T[(size_t)f * K + (size_t)i], T[(size_t)f * K + 2]));
        nd.clear(); auto pinTo = [&](int k) { nd.push_back({k, sp}); }; auto free_ = [&](f32 L) { int n = mmax(2, (int)lrintf(L / sp)); for (int i = 0; i + 1 < n; i++) nd.push_back({-1, L / n}); nd.push_back({-2, L / n}); };
        auto close = [&](int k) { f32 r = nd.back().rest; nd.pop_back(); nd.push_back({k, r}); };            // free_ 的最後一段接到釘點
        pinTo(0); free_(L1[0] * slack); close(2); pinTo(3); pinTo(4); free_(drape); close(5); pinTo(6); pinTo(7); free_(loop); close(7); pinTo(6); pinTo(5); free_(drape * 1.004f); close(4); pinTo(3); pinTo(2); free_(L1[1] * slack); close(1);
        N = (int)nd.size(); int half = 0; for (int i = 0; i < N; i++) if (nd[(size_t)i].mk == 7) { half = i; break; }
        std::string dep = key + strf("|%d|%g|%g|%g|%g", N, w.duration, w.fps, w.wind.strength, w.wind.gust); for (size_t i = 0; i < T.size(); i += 7) dep += strf("%.3f,", T[i].x + T[i].y * 3 + T[i].z * 7); std::string file = cacheKey(w, id, dep);
        topo(); if (w.useCache && pc.load(file, (size_t)N, w)) return; pc.init((size_t)N, w);
        // 同一隻手裡的兩條並排，不要疊在一起
        std::vector<f32> sd((size_t)N, 0); for (int i = 0; i < N; i++) if (nd[(size_t)i].mk >= 2) sd[(size_t)i] = i <= half ? -0.0045f : 0.0045f;
        auto pinAt = [&](int i, f32 t) { int k = nd[(size_t)i].mk; Vec3 p = at(t, (size_t)k); if (k >= 2) { int b = k < 5 ? 2 : 5; Vec3 ax = norm(at(t, (size_t)b + 2) - at(t, (size_t)b)), s = norm(cross(ax, Vec3(0.2f, 1, 0.1f))); p += s * sd[(size_t)i]; } return p; };
        const int sub = 14; const f32 dt = 1 / (w.fps * sub); std::vector<Vec3> x((size_t)N), v((size_t)N), q((size_t)N), on((size_t)N), nr((size_t)N), push((size_t)N); std::vector<u8> hit((size_t)N, 0); f32 t0 = w.simT0() - pre;
        { int last = 0; x[0] = pinAt(0, t0); for (int i = 1; i < N; i++) if (nd[(size_t)i].mk >= 0) { Vec3 a = x[(size_t)last], b = pinAt(i, t0); for (int k = last + 1; k <= i; k++) { f32 u = (f32)(k - last) / (i - last); x[(size_t)k] = lerp(a, b, u) + Vec3(0, -0.5f * sinf(PI * u) * (last == half ? 0.5f : 0.35f), 0) + Vec3(0.012f, 0, 0.012f) * (last == half ? cosf(PI * u) : 0.0f); } last = i; } }
        int P = (int)lrintf(pre * w.fps);
        for (int f = -P; f < pc.frames; f++) {
            if (f >= 0) memcpy(pc.frame(f), x.data(), sizeof(Vec3) * (size_t)N);
            // 這一格每個質點面對的裙子表面（一格之內當成平面）
            if (f >= 0 || f == -P) { Vec3 a, b; h->eval(w.simT0() + (mmax(f, 0) + 0.5f) / w.fps); h->contact(x[0], 0.01f, &a, &b); /* 先算好共用的表面，後面才平行查 */ } parallelFor((size_t)N, [&](size_t k) { hit[k] = nd[k].mk < 0 && h->contact(x[k], 0.22f, &on[k], &nr[k]); }, 8);
            for (int s = 0; s < sub; s++) {
                f32 t = w.simT0() + (f + (s + 1.0f) / sub) / w.fps; Vec3 wd = w.windAt(x[(size_t)half], t) * 1.2f;
                for (int i = 0; i < N; i++) { size_t k = (size_t)i; if (nd[k].mk >= 0) { q[k] = pinAt(i, t); continue; } v[k] += (Vec3(0, -9.8f, 0) + (wd - v[k]) * 0.9f) * dt; q[k] = x[k] + v[k] * dt; }
                std::fill(push.begin(), push.end(), Vec3()); for (int it = 0; it < 14; it++) {
                    for (int e2 = 0; e2 < N - 1; e2++) { int i = it & 1 ? N - 1 - e2 : e2 + 1; size_t a = (size_t)i - 1, b = (size_t)i; f32 wa = nd[a].mk >= 0 ? 0.0f : 1.0f, wb = nd[b].mk >= 0 ? 0.0f : 1.0f; if (wa + wb == 0) continue; Vec3 d = q[b] - q[a]; f32 l = len(d); if (l < 1e-6f) continue; Vec3 c = d * ((l - nd[b].rest) / (l * (wa + wb))); q[a] += c * wa; q[b] -= c * wb; }
                    if (it < 6) for (int i = 1; i + 1 < N; i++) { size_t k = (size_t)i; if (nd[k].mk >= 0) continue; Vec3 mid = (q[k - 1] + q[k + 1]) * 0.5f; q[k] = lerp(q[k], mid, abs(i - half) < 14 ? 0.09f : 0.035f); }                                           // 皮帶有點硬
                    if (it % 3 == 2) for (size_t k = 0; k < (size_t)N; k++) if (hit[k]) { f32 d = dot(q[k] - on[k], nr[k]); if (d < 0.013f && d > -0.25f) { Vec3 c = nr[k] * (0.013f - d), h2 = xz(nr[k]); f32 l = len(h2); if (l > 0.45f) c = h2 * ((0.013f - d) / (l * l)); /* 只往外推、不往上抬：高度由繩子自己的重量決定 */ q[k] += c; push[k] += c; } }
                    if (it % 3 == 2) for (auto& c : caps) { Vec3 A = at(t, (size_t)c.a), B = at(t, (size_t)c.b), ab = B - A; for (int i = 0; i < N; i++) { size_t k = (size_t)i; if (nd[k].mk >= 0) continue; f32 u = msat(dot(q[k] - A, ab) / len2(ab)), r = mlerp(c.ra, c.rb, u); Vec3 d = q[k] - A - ab * u; f32 l = len(d); if (l < r && l > 1e-5f) { Vec3 e = d * ((r - l) / l); q[k] += e; push[k] += e; } } }
                }
                Vec3 bv = (at(t, 3) - at(t - dt, 3) + at(t, 6) - at(t - dt, 6)) * (0.5f / dt);      // 兩手的平均速度＝身體帶著走
                for (int i = 0; i < N; i++) { size_t k = (size_t)i; bool c = len2(push[k]) > 0; v[k] = (q[k] - x[k] - push[k] * 0.85f) / dt * 0.9985f; if (c) v[k] = lerp(v[k], bv, 0.10f); /* 碰撞的推力不變成彈開的速度，貼著裙子時有摩擦 */ v[k] += (bv - v[k]) * (2.4f * dt); v[k].y = mmin(v[k].y, bv.y + 0.9f); /* 皮革的內部摩擦 */ f32 l = len(v[k] - bv); if (l > 3) v[k] = bv + (v[k] - bv) * (3 / l); x[k] = q[k]; }
            }
        }
        if (w.useCache) pc.save(file);
    }
    void topo() {
        R = (N - 1) * SUB + 1; mesh = Mesh(); for (int i = 0; i < R; i++) for (int k = 0; k < SEC; k++) mesh.vert(Vec3(i * 0.008f, k * 0.004f, 0.001f * (k & 1)), Vec3(0, 1, 0), Vec2(i * sp / SUB, k * 0.004f), packRgba(Vec3(0.80f)), packAux(0, 0.12f + 0.2f * hashf(hash32((u32)i / 9)))); for (int i = 0; i + 1 < R; i++) for (int k = 0; k < SEC; k++) { u32 a = (u32)(i * SEC + k), b = (u32)(i * SEC + (k + 1) % SEC); mesh.quad(a, b, b + SEC, a + SEC); }
    }
    std::vector<DynPart> parts() const override { if (mesh.idx.empty()) return {}; return {{mesh.p.size(), &mesh}}; }
    void eval(f32 t) override { if (!N) return; pc.sample(t, cur); fwd = holder ? holder->root(t).dir(Vec3(0, 0.25f, -1)) : Vec3(0, 0, 1); }
    void write(int, SkinOut o) override {                                     // 扁的截面，扁面朝她的前方；沿著繩子連續地轉
        std::vector<Vec3> P((size_t)R), S((size_t)R), T((size_t)R); for (int i = 0; i < R; i++) { int k = mmin(i / SUB, N - 2); f32 u = (f32)(i - k * SUB) / SUB; P[(size_t)i] = catmull(cur[(size_t)mmax(k - 1, 0)], cur[(size_t)k], cur[(size_t)k + 1], cur[(size_t)mmin(k + 2, N - 1)], u); }
        for (int i = 0; i < R; i++) T[(size_t)i] = norm(P[(size_t)mmin(i + 1, R - 1)] - P[(size_t)mmax(i - 1, 0)]);
        Vec3 pv; for (int i = 0; i < R; i++) { Vec3 t = T[(size_t)i], s = cross(t, fwd); f32 l = len(s); if (i) { Vec3 c = norm(pv - t * dot(pv, t)); if (dot(s, c) < 0) s = -s; s = norm(lerp(c, l > 1e-4f ? s * (1 / l) : c, 0.10f * msmooth(0.15f, 0.6f, l))); } else s = norm(s); pv = s; S[(size_t)i] = s; }
        static const Vec2 SC[SEC] = {{1, 0.45f}, {0.86f, 1}, {-0.86f, 1}, {-1, 0.45f}, {-1, -0.45f}, {-0.86f, -1}, {0.86f, -1}, {1, -0.45f}};
        for (int i = 0; i < R; i++) { Vec3 n = cross(S[(size_t)i], T[(size_t)i]); for (int k = 0; k < SEC; k++) { size_t v = (size_t)(i * SEC + k); Vec3 d = S[(size_t)i] * (SC[k].x * width * 0.5f) + n * (SC[k].y * thick * 0.5f); o.p[v] = P[(size_t)i] + d; Vec3 nn = norm(S[(size_t)i] * (fabsf(SC[k].x) > 0.9f ? SC[k].x : SC[k].x * 0.15f) + n * (fabsf(SC[k].y) > 0.9f ? SC[k].y : SC[k].y * 0.6f)); o.a[v] = {packSnorm2(octEnc(nn)), mesh.c[v], packHalf2(mesh.uv[v]), mesh.aux[v]}; } }
    }
    bool mark(const std::string& n, Vec3* p) const override { if (n == "mid" && N) { *p = cur[(size_t)N / 5]; return true; } return false; }
    Xf root(f32 t) const override { return holder ? holder->root(t) : Xf(); }
};
ActorReg r1("reins", []() -> std::unique_ptr<Actor> { return std::make_unique<ReinsActor>(); }, "韁繩：from（兩個銜環）、hold／end（\"角色.R\"、\"角色.L\"：依序穿過的兩隻手）、drape（兩手之間的長度）、loop（末端一圈的長度）、width");
}  // namespace
}  // namespace i2m
