// 測試：一格一格模擬的布（層次、重算結果一樣、快取）、長裙底下的腿、領口
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <unordered_map>

#include "../engine/anim/rig.h"
#include "../engine/gen/human.h"
#include "../engine/scene/film.h"
#include "test.h"

namespace {
const char* WALK = R"({"title":"x","fps":24,"duration":%g,"shots":[{"from":0,"to":%g,"at":[1,1.2,-4],"look":[0,0.9,0]}],"actors":[{"id":"a","make":"human","dress":true,"hairStyle":"none","at":[0,0,0],"motion":"walk"%s}]})";
// 兩片布真的交叉：A 的邊穿過 B 的三角形幾次。跟看不看得見、哪一面朝外都無關
int crossed(const std::vector<Vec3>& a, const std::vector<u32>& ia, const std::vector<Vec3>& b, const std::vector<u32>& ib) {
    const f32 h = 0.02f; auto cell = [&](f32 v) { return (i64)floorf(v / h) + (1 << 20); }; auto key = [](i64 x, i64 y, i64 z) { return (u64)(x << 42 | y << 21 | z); }; std::unordered_map<u64, std::vector<u32>> g; g.reserve(ib.size());
    auto each = [&](const Vec3* p, int n, auto&& fn) { Vec3 lo = p[0], hi = p[0]; for (int i = 1; i < n; i++) lo = vmin(lo, p[i]), hi = vmax(hi, p[i]); for (i64 z = cell(lo.z); z <= cell(hi.z); z++) for (i64 y = cell(lo.y); y <= cell(hi.y); y++) for (i64 x = cell(lo.x); x <= cell(hi.x); x++) fn(key(x, y, z)); };
    for (u32 t = 0; t + 2 < ib.size(); t += 3) { const Vec3 p[3] = {b[ib[t]], b[ib[t + 1]], b[ib[t + 2]]}; each(p, 3, [&](u64 k) { g[k].push_back(t); }); }
    std::atomic<int> n{0}; parallelFor(ia.size() / 3, [&](size_t f) { for (int e = 0; e < 3; e++) { const u32 i = ia[f * 3 + (size_t)e], j = ia[f * 3 + (size_t)(e + 1) % 3]; if (i > j) continue; const Vec3 s[2] = {a[i], a[j]}, d = s[1] - s[0]; std::vector<u32> hit; each(s, 2, [&](u64 k) { auto it = g.find(k); if (it == g.end()) return; for (u32 t : it->second) {
        const Vec3 o = b[ib[t]], u = b[ib[t + 1]] - o, v = b[ib[t + 2]] - o, q = cross(d, v), w = s[0] - o; const f32 det = dot(u, q); if (fabsf(det) < 1e-14f) continue; const f32 x = dot(w, q) / det; if (x < 0 || x > 1) continue; const Vec3 r = cross(w, u); const f32 y = dot(d, r) / det; if (y < 0 || x + y > 1) continue; const f32 l = dot(v, r) / det; if (l >= 0 && l <= 1 && std::find(hit.begin(), hit.end(), t) == hit.end()) hit.push_back(t); } }); n += (int)hit.size(); } }, 256);
    return n;
}
struct Worn { std::vector<std::vector<Vec3>> p; std::vector<const std::vector<u32>*> idx; };      // 襯裙、外裙、披肩、垂尾、腰巾：這一刻的樣子
Worn worn(Film& F, f32 t) { Worn w; F.evalActors(t); Actor& A = *F.actors[0]; const auto P = A.parts(); for (size_t k = 2; k < P.size(); k++) { if (!P[k].rest) continue; std::vector<Vec3> p(P[k].rest->p.size()); std::vector<Renderer::DynMap::A> n(p.size()); A.write((int)k, {p.data(), n.data()}); w.p.push_back(std::move(p)); w.idx.push_back(&P[k].rest->idx); } return w; }
}  // namespace

// 一層一層穿的衣服：裡面的不能穿到外面來。以前沒有說誰在裡面，一開始就擺在一起，走到哪裡裙子都插在披肩外面
TEST(cloth_order, "布料 走路時襯裙、外裙、披肩一層一層分得開；裙子下面看得到小腿") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(strf(WALK, 0.5, 0.5, ""), &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    int worst[2] = {}, sum[2] = {}, n = 0; for (int f = 0; f <= 12; f += 3, n++) { const Worn w = worn(F, (f32)f / 24); CHECK(w.p.size() == 5, "布有 %zu 片", w.p.size()); if (w.p.size() != 5) return; for (size_t k = 0; k < 2; k++) { const int c = crossed(w.p[k], *w.idx[k], w.p[k + 1], *w.idx[k + 1]) + crossed(w.p[k + 1], *w.idx[k + 1], w.p[k], *w.idx[k]); worst[k] = mmax(worst[k], c); sum[k] += c; } }
    LOG("    穿過去的邊：襯裙和外裙平均 %d、最多 %d；外裙和披肩平均 %d、最多 %d", sum[0] / n, worst[0], sum[1] / n, worst[1]); CHECK(worst[0] < 200, "襯裙和外裙交叉了 %d 處", worst[0]); CHECK(worst[1] < 100, "外裙和披肩交叉了 %d 處", worst[1]);
    // 小腿以前在離地 33 公分的地方切掉，裙襬一掀起來就看到一條直邊
    Actor& A = *F.actors[0]; const Mesh& m = *A.parts()[0].rest; size_t legs = 0; for (size_t i = 0; i < m.p.size(); i++) legs += A.mats[m.aux[i] & 255].kind == K_SKIN && m.p[i].y > 0.40f && m.p[i].y < 0.55f && fabsf(m.p[i].x) < 0.25f; CHECK(legs > 1000, "離地 40–55 公分的腿只有 %zu 個點", legs);
}

// 整段模擬是很多執行緒一起算的：誰先誰後不能影響結果；換了衣服、地面就要重算，沒換就不要重算
TEST(cloth_same, "布料 同樣的輸入兩次結果一模一樣；改了裙長、地面會重算，沒改就用快取") {
    const std::string dir = joinPath(tmpDir(), "cloth-same"), f = joinPath(dir, "film.json"); std::filesystem::create_directories(dir); auto files = [&] { std::vector<std::string> v; std::error_code e; for (auto& x : std::filesystem::directory_iterator(joinPath(dir, "cache"), e)) if (x.path().filename().string().find("-cloth") != std::string::npos) v.push_back(x.path().filename().string()); std::sort(v.begin(), v.end()); return v; };
    auto run = [&](const char* more, bool cache, const char* ground = "") { Worn w; std::string s = strf(WALK, 0.3, 0.3, (std::string(",\"clothDetail\":0.4") + more).c_str()); s.insert(1, ground); writeFile(f, s); Film F; F.world.useCache = cache; if (!F.load(f)) { CHECK(false, "%s", F.ctx.errors.empty() ? "讀不了" : F.ctx.errors[0].c_str()); return w; } return worn(F, 0.25f); };
    auto same = [](const Worn& a, const Worn& b) { if (a.p.size() != b.p.size() || a.p.empty()) return false; for (size_t k = 0; k < a.p.size(); k++) if (a.p[k].size() != b.p[k].size() || memcmp(a.p[k].data(), b.p[k].data(), a.p[k].size() * sizeof(Vec3))) return false; return true; };
    const Worn a = run("", false), b = run("", false); CHECK(same(a, b), "同一份檔案算兩次，結果不一樣"); CHECK(files().empty(), "說好不用快取，還是存了");
    const Worn c = run("", true); const auto one = files(); CHECK(same(a, c) && one.size() == 1, "存了 %zu 個檔", one.size()); if (one.size() != 1) return;
    { std::string s; const std::string p = joinPath(joinPath(dir, "cache"), one[0]); CHECK(readFile(p, s) && s.size() > 1000); for (size_t i = 0; i < 11 * sizeof(Vec3) && i < s.size(); i++) s[i] = 0; writeFile(p, s); const Worn x = run("", true); CHECK(!same(a, x) && files() == one, "沒有用快取，又算了一次"); }      // 把快取裡每一格的位置抹掉，讀出來就會不一樣：證明真的是讀的
    run(",\"skirtLength\":0.80", true); CHECK(files().size() == 2, "裙子短了，快取卻沒有換（%zu 個檔）", files().size());
    run("", true, "\"ground\":{\"noise\":0.3,\"noiseScale\":0.5},"); CHECK(files().size() == 3, "地面變了，快取卻沒有換（%zu 個檔）", files().size());
}

// 領口沿著布面剪：繞脖子一圈，線要平滑（V 領的尖端除外），不能在肩膀上跳出一個缺口；布邊上包著一條 3–5 公釐的邊
TEST(neckline, "衣服 領口繞一圈是平滑的，布邊上包著一條窄邊") {
    const char* W[] = {R"({"kind":"tshirt"})", R"({"kind":"tshirt","neck":"v"})", R"({"kind":"tshirt","neck":"boat"})", R"({"kind":"sweater"})", R"("dress")", R"({"kind":"top","neck":"deep","sleeve":"none"})"}; const char* S[] = {"female", "male"};
    const size_t K = sizeof W / sizeof *W; for (size_t q = 0; q < K; q++) {
        std::string e; GenCtx c; c.materials = stdMaterials(); HumanBuild B; if (!buildHuman(c, Json::parse(strf(R"({"make":"human","seed":3,"hairStyle":"none","body":{"sex":"%s"},"wear":[%s,"jeans"]})", S[q & 1], W[q]), &e), B, "p")) { CHECK(false, "%s 做不出來", W[q]); continue; }
        const Garment *g = nullptr, *t = nullptr; for (size_t i = 0; i < B.wear.size(); i++) if (B.wear[i].kind == "trim") { t = &B.wear[i]; g = &B.wear[i - 1]; } CHECK(g && t, "%s 沒有包邊", W[q]); if (!g || !t) continue;
        // 每個方向上，從脖子往下第一個有布的地方
        const int N = 360; const f32 z0 = 0.005f; std::vector<Vec3> r((size_t)N); parallelFor((size_t)N, [&](size_t i) { const f32 a = TAU * (f32)i / N; const Vec3 d(-sinf(a), 0, -cosf(a)); auto on = [&](f32 y) { const Vec3 o(0, y, z0); f32 lo = 0, hi = 0.17f; for (f32 s = hi; s > 0; s -= 0.004f) { if (g->dist(o + d * s) < 0) { lo = s; break; } hi = s; } for (int k = 0; k < 12; k++) { const f32 m = (lo + hi) * 0.5f; (g->dist(o + d * m) < 0 ? lo : hi) = m; } return o + d * lo; };
            f32 y = 1.62f; while (y > 1.2f && g->region(on(y)) > 0) y -= 0.002f; f32 lo = y, hi = y + 0.002f; for (int k = 0; k < 10; k++) { const f32 m = (lo + hi) * 0.5f; (g->region(on(m)) > 0 ? hi : lo) = m; } r[i] = on(lo); }, 4);
        // 一公分一段，前後兩段的方向差多少；包邊離布邊多遠
        std::vector<Vec3> p{r[0]}; for (auto& v : r) if (dist(v, p.back()) > 0.010f) p.push_back(v); f32 turn = 0, gap = 0, far = 0; Vec3 at; for (size_t i = 1; i + 1 < p.size(); i++) { const f32 a = acosf(mclamp(dot(norm(p[i] - p[i - 1]), norm(p[i + 1] - p[i])), -1.0f, 1.0f)) / DEG; if (a > turn && !(fabsf(p[i].x) < 0.020f && p[i].z < 0)) turn = a, at = p[i]; }
        for (int i = 0; i < N; i++) { gap = mmax(gap, dist(r[(size_t)i], r[(size_t)(i + 1) % N])); f32 m = 1; for (auto& v : t->made.p) m = mmin(m, dist(v, r[(size_t)i])); far = mmax(far, m); }
        CHECK(turn < 35, "%s 在 (%.3f %.3f %.3f) 一公分內轉了 %.0f 度", W[q], at.x, at.y, at.z, turn); CHECK(gap < 0.008f, "%s 相鄰一度的兩點隔了 %.1f 公釐", W[q], gap * 1000); CHECK(far < 0.004f, "%s 包邊離布邊 %.1f 公釐", W[q], far * 1000);
        // 包邊是封閉的管子，面朝外
        const Mesh& m = t->made; std::vector<u64> E; f64 vol = 0; for (size_t k = 0; k < m.idx.size(); k += 3) { const u32* v = &m.idx[k]; vol += dot(m.p[v[0]], cross(m.p[v[1]], m.p[v[2]])) / 6; for (int i = 0; i < 3; i++) E.push_back((u64)v[i] << 32 | v[(i + 1) % 3]); } std::sort(E.begin(), E.end()); size_t open = 0; for (u64 x : E) open += !std::binary_search(E.begin(), E.end(), x << 32 | x >> 32); f32 L = 0; for (size_t i = 0; i < r.size(); i++) L += dist(r[i], r[(i + 1) % r.size()]);
        CHECK(open == 0 && vol > 0, "%s 的包邊有 %zu 條開口、體積 %g", W[q], open, vol); const f32 wide = (f32)vol / L / 0.0030f * 1000; LOG("    %-52s 最彎 %2.0f 度／公分、領口一圈 %.1f 公分、包邊的截面 %.1f 平方公釐", W[q], turn, L * 100, vol / L * 1e6); CHECK(wide > 2 && wide < 8, "%s 的包邊寬 %.1f 公釐", W[q], wide);
    }
}
