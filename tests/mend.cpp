// 走近看人物：夾住的腋下、坐著的膝蓋、細細的眼鏡框，減面以後不能破、不能翻面、不能有稜角；兩片大的面疊在同一個平面要說出來
#include <algorithm>
#include <map>

#include "../engine/live/castbake.h"
#include "../engine/live/flush.h"
#include "../engine/live/packer.h"
#include "../engine/scene/film.h"
#include "test.h"
using namespace i2m;

namespace {
bool open(Film& F, const char* text) { F.world.useCache = false; std::string e; const Json d = Json::parse(text, &e); CHECK(e.empty(), "%s", e.c_str()); if (F.open(d, "x.json")) return true; CHECK(false, "%s", F.ctx.errors.empty() ? "打不開" : F.ctx.errors[0].c_str()); return false; }
bool bake(Film& F, LiveCast& C, std::vector<Material>& mats) { CastBake o; o.glowRays = 0; CastSteps st; std::string e; const bool ok = bakeCast(F, C, mats, st, o, &e); CHECK(ok && !C.parts.empty(), "%s", e.c_str()); return ok && !C.parts.empty(); }
struct Look { std::vector<Vec3> p, n; std::vector<u32> i; std::vector<u32> kind, flag; Bvh b; };
Look web(const LiveCast& C, const std::vector<Material>& mats, f32 t) {       // 網頁這一刻的樣子
    Look L; CastFrame f; C.eval(t, f); size_t at = 0; for (auto& p : C.parts) {
        const u32 b = (u32)L.p.size(); for (size_t v = 0; v < p.mesh.p.size(); v++) { const bool mv = v < p.moving; const Vec3 r = mv ? f.p[at + v] : p.mesh.p[v], n = mv ? f.n[at + v] : p.mesh.n[v]; Vec3 x, y; if (p.cloth && mv) x = r, y = n; else for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) { const Mat34& m = f.bone[p.mesh.skin[v].j[k]]; x += m.pt(r) * p.mesh.skin[v].w[k]; y += m.dir(n) * p.mesh.skin[v].w[k]; } const Material& q = mats[p.mat + (p.mesh.aux[v] & 255)]; L.p.push_back(x); L.n.push_back(norm(y)); L.kind.push_back(q.kind); L.flag.push_back(p.cloth ? 0 : q.flags); }
        for (u32 i : p.mesh.idx) L.i.push_back(b + i); at += p.moving; }
    L.b.build(L.p, L.i); return L;
}
Look film(Film& F, f32 t) {                                                   // 影片這一刻的樣子
    Look L; F.evalActors(t); for (auto& a : F.actors) { auto Q = a->parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest && !Q[k].hair) { const u32 b = (u32)L.p.size(); const Mesh& M = *Q[k].rest; L.p.resize(b + M.p.size()); std::vector<Renderer::DynMap::A> x(M.p.size()); a->write((int)k, {&L.p[b], x.data()}); for (u32 i : M.idx) L.i.push_back(b + i); for (u32 s : M.aux) L.kind.push_back((s & 255) < a->mats.size() ? a->mats[s & 255].kind : 0u); } }
    L.b.build(L.p, L.i); return L;
}
// 十六個方向各看一張（一格三公釐）：影片裡第一眼看到布的地方，網頁裡看到什麼
struct Seen { size_t all = 0, through = 0, wrong = 0; };
Seen look(const Look& A, const Look& B) {
    Box3 bb; for (size_t i = 0; i < A.p.size(); i++) if (A.kind[i] == K_CLOTH) bb.add(A.p[i]); const Vec3 mid = (bb.lo + bb.hi) * 0.5f; const f32 half = len(bb.hi - bb.lo) * 0.5f, px = 0.003f; const int S = (int)(2 * half / px); Seen o;
    for (int view = 0; view < 16; view++) {
        const f32 a = (f32)(view % 8) * TAU / 8 + 0.2f, el = view < 8 ? 0.0f : 0.45f; const Vec3 dir(sinf(a) * cosf(el), sinf(el), cosf(a) * cosf(el)), eye = mid + dir * (1.5f + half), r = norm(cross(-dir, Vec3(0, 1, 0))), u = cross(r, -dir); std::vector<Seen> row((size_t)S);
        parallelFor((size_t)S, [&](size_t y) { for (int x = 0; x < S; x++) {
            const Vec3 d = norm(mid + r * (((f32)x + 0.5f) * px - half) + u * (half - ((f32)y + 0.5f) * px) - eye); const Hit h = A.b.ray(eye, d, 9); if (!h.ok() || A.kind[A.i[A.b.order[h.tri] * 3]] != K_CLOTH || fabsf(dot(A.b.triN(h.tri), d)) < 0.2f) continue;
            bool in = true; for (int k = 0; k < 8 && in; k++) { const f32 w = (f32)k * TAU / 8; const Hit q = A.b.ray(eye + (r * cosf(w) + u * sinf(w)) * 0.006f, d, 9); in = q.ok() && fabsf(q.t - h.t) < 0.015f; } if (!in) continue; row[y].all++;      // 輪廓邊上不算
            f32 s = 0; int what = 0; for (int k = 0; k < 24 && !what; k++) { const Hit q = B.b.ray(eye + d * s, d, 9); if (!q.ok()) break; s += q.t; const u32* z = &B.i[B.b.order[q.tri] * 3]; const Vec3 g = cross(B.p[z[1]] - B.p[z[0]], B.p[z[2]] - B.p[z[0]]); const Vec3 n = B.n[z[0]] * (1 - q.u - q.v) + B.n[z[1]] * q.u + B.n[z[2]] * q.v;
                const bool shell = B.kind[z[0]] == K_CLOTH && (B.flag[z[0]] & 1), front = shell && (B.flag[z[0]] & 2) ? dot(g, d) < 0 : dot(dot(g, n) < 0 ? -g : g, d) < 0 || dot(norm(n), d) < -0.05f; if (front || !shell) what = s > h.t + 0.02f ? 2 : 1; s += 1e-5f; }
            row[y].through += !what; row[y].wrong += what == 2; } });
        for (auto& q : row) o.all += q.all, o.through += q.through, o.wrong += q.wrong;
    }
    return o;
}
}  // namespace

// 八個抽樣的姿勢手都垂著、夾住腋下，只有最後十分之一秒舉起來：沒被抽到的時刻也不能破
TEST(m_armpit, "打包 衣服：手一舉起來，腋下不會少一塊") {
    Film F; if (!open(F, R"({"title":"x","fps":24,"duration":3,"shots":[{"name":"一","from":0,"to":3,"at":[0,1.4,-3],"look":[0,1.1,0],"fov":40}],"actors":[{"id":"a","make":"human","at":[0,0,0],"hairStyle":"none","wear":[{"kind":"shirt","color":"#5a7a9a","tuck":true},{"kind":"trousers"},{"kind":"shoes"}],"hands":{"right":{"at":[0.55,1.95,-0.05],"weight":[[0,0],[2.82,0],[2.95,1]]},"left":{"at":[-0.55,1.95,-0.05],"weight":[[0,0],[2.82,0],[2.95,1]]}}}]})")) return;
    LiveCast C; std::vector<Material> mats; if (!bake(F, C, mats)) return; const f32 t = 71.0f / 24; const Look A = film(F, t), B = web(C, mats, t); const Seen s = look(A, B); LOG("    舉起手：衣服 %zu 格，看穿 %zu、看到後面 %zu", s.all, s.through, s.wrong); CHECK(s.all > 100000 && s.through + s.wrong < s.all / 1000, "衣服 %zu 格裡有 %zu 格看穿、%zu 格看到後面那層", s.all, s.through, s.wrong);
}

// 減面以後的三角形很大，膝蓋彎到九十度時，跟著骨頭轉的法線會歪過頭。封閉的殼要照三角形繞的方向分裡外
TEST(m_knee, "打包 衣服：坐著的人，膝蓋和手肘的布不會被當成背面") {
    Film F; if (!open(F, R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.4,-3],"look":[0,0.8,0],"fov":40}],"actors":[{"id":"a","make":"human","at":[0,0,0],"pose":"sit","seat":0.45,"hairStyle":"none","wear":[{"kind":"top","color":"#5a7a9a"},{"kind":"trousers"},{"kind":"shoes"}]}]})")) return;
    LiveCast C; std::vector<Material> mats; if (!bake(F, C, mats)) return; const Look A = film(F, 0.5f), B = web(C, mats, 0.5f); size_t shell = 0, aimed = 0, back = 0; for (auto& p : C.parts) if (!p.cloth) for (size_t i = 0; i < p.mesh.idx.size(); i += 3) { const u32* z = &p.mesh.idx[i]; const Material& m = mats[p.mat + (p.mesh.aux[z[0]] & 255)]; if (m.kind != K_CLOTH || !(m.flags & 1)) continue; shell++; aimed += (m.flags & 2) > 0; back += dot(cross(p.mesh.p[z[1]] - p.mesh.p[z[0]], p.mesh.p[z[2]] - p.mesh.p[z[0]]), p.mesh.n[z[0]] + p.mesh.n[z[1]] + p.mesh.n[z[2]]) < 0; }
    const Seen s = look(A, B); LOG("    封閉的殼 %zu 個三角形，靜止時和法線相反的 %zu；坐著：衣服 %zu 格，看穿 %zu、看到後面 %zu", shell, back, s.all, s.through, s.wrong); CHECK(shell > 500 && aimed == shell, "%zu 個三角形裡只有 %zu 個說了繞的方向可靠", shell, aimed); CHECK(back < shell / 10, "靜止時有 %zu 個三角形繞反了", back); CHECK(s.all > 60000 && s.through + s.wrong < s.all / 1000, "衣服 %zu 格裡有 %zu 格看穿、%zu 格看到後面那層", s.all, s.through, s.wrong);
}

// 眼鏡框半徑兩公分多、鐵絲一公釐：容許的誤差照整個人算（半個像素），圓框就是十幾邊形
TEST(m_ring, "打包 掛件：眼鏡的圓框減面以後還是圓的") {
    Film F; if (!open(F, R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,-1],"look":[0,1.5,0],"fov":30}],"models":{"圈":{"make":"shape","parts":[{"torus":[0.0225,0.0012],"sides":32}]}},"actors":[{"id":"a","make":"human","at":[0,0,0],"hairStyle":"none","wear":[{"kind":"top"},{"kind":"trousers"},{"kind":"shoes"}],"parts":[{"model":"圈","on":"head","at":[0.032,0.02,0.10]}]}]})")) return;
    LiveCast C; std::vector<Material> mats; if (!bake(F, C, mats)) return; f32 off = 1; size_t n = 0; for (auto& p : C.parts) { Box3 b; for (auto& x : p.mesh.p) b.add(x); if (p.mesh.p.empty() || len(b.hi - b.lo) > 0.1f) continue; const Vec3 c = (b.lo + b.hi) * 0.5f, e = b.hi - b.lo; const int thin = e.x < e.y && e.x < e.z ? 0 : e.y < e.z ? 1 : 2; off = 0; n = p.mesh.tris();
        for (size_t i = 0; i < p.mesh.idx.size(); i++) { Vec3 m = (p.mesh.p[p.mesh.idx[i]] + p.mesh.p[p.mesh.idx[i % 3 == 2 ? i - 2 : i + 1]]) * 0.5f - c; m[thin] = 0; const f32 r = len(m); off = mmax(off, 0.0225f - 0.0012f - r); } }
    LOG("    圓框 %zu 個三角形，邊的中間往裡縮最多 %.2f 公釐", n, off * 1000); CHECK(n && off < 0.0002f, "邊的中間往裡縮了 %.2f 公釐（%zu 個三角形）", off * 1000, n);
}

TEST(m_flush, "打包 兩片大的面疊在同一個平面：會閃的說出來，看不到的、一樣的、錯開的不說") {
    const char* one = R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.5,-6],"look":[0,1.2,0],"fov":50}],"models":{"地":{"make":"shape","parts":[{"box":[40,0.2,40],"at":[0,-0.1,0],"round":0}]},"甲":{"make":"shape","parts":[{"box":[2,2,1],"round":0,"color":"#a03020"}]},"乙":{"make":"shape","parts":[{"box":[2,2,1],"round":0,"color":"%s"}]},"板":{"make":"shape","parts":[{"box":[9,6,0.1],"round":0}]}},"place":[{"model":"地","floor":true},{"model":"甲","at":[0,1,0]},{"model":"乙","at":[1,1.5,%s]}%s]})";
    auto say = [&](const char* color, const char* z, const char* more) { Film F; if (!open(F, strf(one, color, z, more).c_str())) return std::string("打不開"); std::string o; for (auto& s : flushSay(flushFaces(F))) o += s; return o; };
    const std::string bad = say("#205080", "0", ""); CHECK(bad.find("甲") != std::string::npos && bad.find("乙") != std::string::npos, "兩面牆疊在一起沒有說：%s", bad.c_str());
    for (auto& q : std::vector<std::array<const char*, 4>>{{"差 8 公釐", "#205080", "0.008", ""}, {"一樣的顏色", "#a03020", "0", ""}, {"前後都用板子蓋住", "#205080", "0", ",{\"model\":\"板\",\"at\":[0,2,-0.6]},{\"model\":\"板\",\"at\":[0,2,0.6]},{\"model\":\"板\",\"at\":[-1.6,2,0],\"turn\":90},{\"model\":\"板\",\"at\":[2.6,2,0],\"turn\":90},{\"model\":\"板\",\"at\":[0,3.2,0],\"tilt\":[90,0]}"}}) { const std::string s = say(q[1], q[2], q[3]); CHECK(s.empty(), "%s，不該說：%s", q[0], s.c_str()); }
}

TEST(m_order, "顯示卡 打包 鏡頭對焦在人的臉上：打得起來，疊著的兩面牆也說了") {
    const std::string f = tmpDir() + "/mend-order.json"; writeFile(f, R"({"title":"x","fps":24,"duration":0.5,"shots":[{"name":"一","from":0,"to":0.5,"at":[0,1.5,-6],"look":[0,1.2,0],"fov":50,"focus":"a.head"}],"models":{"地":{"make":"shape","parts":[{"box":[8,0.2,8],"at":[0,-0.1,0],"round":0}]},"甲":{"make":"shape","parts":[{"box":[2,2,1],"round":0,"color":"#a03020"}]},"乙":{"make":"shape","parts":[{"box":[2,2,1],"round":0,"color":"#205080"}]}},"place":[{"model":"地","floor":true},{"model":"甲","at":[0,1,0]},{"model":"乙","at":[1,1.5,0]}],"actors":[{"id":"a","make":"human","at":[0,0,-2],"hairStyle":"none","wear":[{"kind":"top"},{"kind":"trousers"}]}]})");
    PackOpt o; o.scene.rays = 8; o.cast.glowRays = 8; LivePack P; std::string e; if (!packFilm(f, o, P, &e)) { CHECK(false, "%s", e.c_str()); return; }
    int n = 0; for (auto& s : P.notes) n += s.find("疊在同一個平面") != std::string::npos; CHECK(n == 1, "說了 %d 次", n);
}
