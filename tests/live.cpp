// 走得進去的場景：編碼、減面、植物的清單、走路、人物的曲線、整包
#include <math.h>
#include <string.h>

#include <map>
#include <set>

#include "../engine/live/foliage.h"
#include "../engine/live/meshcodec.h"
#include "../engine/live/packer.h"
#include "../engine/live/plantcodec.h"
#include "../engine/live/reduce.h"
#include "test.h"

namespace {
GeoQ geoOf(const Mesh& m, u32 seed) {
    Rng r(seed); GeoQ g; g.step = 0.002f; g.nbits = 8; g.chans = 3; g.idx = m.idx; for (size_t v = 0; v < m.p.size(); v++) { for (int k = 0; k < 3; k++) g.x.push_back((i32)lrintf(m.p[v][k] / g.step)); const Vec2 o = octEnc(m.n[v]); g.n.push_back((i8)lrintf(o.x * 127)); g.n.push_back((i8)lrintf(o.y * 127)); for (int k = 0; k < 3; k++) g.at.push_back((u8)(r.next() & 255)); } return g;
}
typedef std::array<u32, 3> Tri3;
std::multiset<Tri3> trisOf(const std::vector<u32>& idx, const std::vector<u32>* map) { std::multiset<Tri3> s; for (size_t i = 0; i < idx.size(); i += 3) { Tri3 t; for (size_t k = 0; k < 3; k++) t[k] = map ? (*map)[idx[i + k]] : idx[i + k]; std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end()); s.insert(t); } return s; }      // 從最小的編號開始寫，方向不變
int openEdges(const Mesh& m) { std::map<std::pair<u32, u32>, int> e; for (size_t i = 0; i < m.idx.size(); i += 3) for (size_t k = 0; k < 3; k++) { const u32 a = m.idx[i + k], b = m.idx[i + (k + 1) % 3]; e[{mmin(a, b), mmax(a, b)}]++; } int n = 0; for (auto& q : e) n += q.second != 2; return n; }
Mesh ball(f32 r, f32 h) { SdfOpt o; o.h = h; Mesh m = meshSdf([r](Vec3 p) { return len(p) - r; }, Box3{Vec3(-r * 1.3f), Vec3(r * 1.3f)}, o); m.uv.assign(m.p.size(), Vec2()); m.c.assign(m.p.size(), 0x808080); m.aux.assign(m.p.size(), 0); return m; }
}  // namespace

TEST(l_coder, "走進去 編碼 大小數字都還原") {
    Rng r(3); std::vector<i32> v{0, 1, -1, 2, -2, 16777215, -16777215}; for (int i = 0; i < 20000; i++) { const i32 a = (i32)(r.f() * (f32)(1 << (r.next() % 23))); v.push_back(r.next() & 1 ? a : -a); }
    Enc e; Num n; Sym<5> y; for (i32 x : v) { n.io(e, x); y.io(e, (u32)x & 31); raw32(e, (u32)x * 2654435761u); } const std::string s = e.done(); Dec d(s.data(), s.size()); Num n2; Sym<5> y2; size_t bad = 0; for (i32 x : v) { bad += n2.io(d) != x; bad += y2.io(d) != ((u32)x & 31); bad += raw32(d, 0) != (u32)x * 2654435761u; } CHECK(!bad, "%zu 個不一樣", bad);
}

TEST(l_mesh, "走進去 網格編碼 頂點和三角形一個不差，壞資料不會當掉") {
    Mesh m = ball(0.5f, 0.05f); m.append(mkBox(Vec3(1, 0.4f, 0.7f))); m.append(mkGrid(3, 2, 14, 9)); m.append(mkTube({Vec3(0, 0, 0), Vec3(0.5f, 1, 0), Vec3(1, 1, 1)}, {0.1f, 0.08f, 0.02f}, 7)); Rng r(7); std::vector<u32> I; for (size_t i = 0; i < m.idx.size(); i += 3) if (r.f() > 0.06f) I.insert(I.end(), &m.idx[i], &m.idx[i] + 3); m.idx = I;      // 隨便挖掉一些：有洞、有孤島
    const u32 a = m.idx[0], b = m.idx[1], z = m.vert(Vec3(0, 2, 0), Vec3(0, 1, 0)); m.tri(a, b, z); m.tri(b, a, z); m.tri(m.idx[3], m.idx[4], m.idx[5]);      // 三片共用一條邊、背靠背、整片重複
    const GeoQ g = geoOf(m, 11); std::vector<u32> o; const std::string s = encodeGeo(g, &o); GeoQ d; CHECK(decodeGeo(s.data(), s.size(), d)); CHECK(d.verts() == o.size()); if (d.verts() != o.size()) return; size_t bad = 0;
    for (size_t v = 0; v < o.size(); v++) { bad += memcmp(&d.x[v * 3], &g.x[o[v] * 3], 12) != 0; bad += memcmp(&d.n[v * 2], &g.n[o[v] * 2], 2) != 0; bad += memcmp(&d.at[v * 3], &g.at[o[v] * 3], 3) != 0; } CHECK(!bad, "%zu 個頂點不一樣", bad); CHECK(trisOf(d.idx, &o) == trisOf(g.idx, nullptr), "三角形不一樣：%zu 和 %zu 個", d.tris(), g.tris());
    CHECK((f32)s.size() < (f32)g.tris() * 6.0f, "%zu 個三角形用了 %zu 個位元組", g.tris(), s.size()); size_t kept = 0;
    for (int i = 0; i < 400; i++) { std::string q = s; if (i & 1) q.resize(r.next() % q.size()); else q[44 + r.next() % (q.size() - 48)] ^= (char)(1 << (r.next() % 8)); GeoQ x; if (decodeGeo(q.data(), q.size(), x) && !(x.x == d.x && x.idx == d.idx && x.at == d.at)) kept++; } CHECK(!kept, "%zu 份壞掉的資料被當成好的", kept);
}

TEST(l_reduce, "走進去 減面 少很多三角形，形狀和顏色的界線還在") {
    Mesh m = ball(0.5f, 0.02f); for (size_t v = 0; v < m.p.size(); v++) m.c[v] = m.p[v].y > 0.1f ? 0x2020c0 : 0x30a030; const size_t n = m.tris(); Mesh a = m; lookReduce(a, 1e-4f); CHECK(a.tris() * 8 < n && a.tris() > 60, "%zu → %zu", n, a.tris()); CHECK(openEdges(a) == 0, "%d 條邊破了", openEdges(a));
    Bvh b; b.build(m); f32 far = 0, turn = 1; for (size_t v = 0; v < a.p.size(); v++) { Vec3 q, g; far = mmax(far, b.closest(a.p[v], 1, &q, &g)); turn = mmin(turn, dot(norm(a.p[v]), a.n[v])); } CHECK(far < 0.012f, "最遠離開原本的表面 %.1f 公釐", far * 1000); CHECK(turn > 0.9f, "法線歪了 %.0f 度", acosf(turn) / DEG);
    size_t wrong = 0, all = 0; for (size_t v = 0; v < a.p.size(); v++) if (fabsf(a.p[v].y - 0.1f) > 0.06f) { all++; wrong += ((a.c[v] & 255) > 120) != (a.p[v].y > 0.1f); } CHECK(all > 20 && wrong * 20 < all, "%zu 個頂點裡有 %zu 個顏色跑到另一邊", all, wrong);
    // 看不到的地方有破洞：先補起來。看得到的洞不能補
    Mesh h = ball(0.5f, 0.05f); std::vector<u32> I; const Vec3 at = h.p[h.idx[0]]; for (size_t i = 0; i < h.idx.size(); i += 3) { bool cut = false; for (size_t k = 0; k < 3; k++) cut |= dist(h.p[h.idx[i + k]], at) < 0.08f; if (!cut) I.insert(I.end(), &h.idx[i], &h.idx[i] + 3); } h.idx = I; CHECK(openEdges(h) > 4); std::vector<f32> imp(h.p.size(), 1); { Mesh s = h; std::vector<u8> hid(s.p.size(), 0); std::vector<f32> q = imp; CHECK(closeHoles(s, hid, q) == 0); } std::vector<u8> hid(h.p.size(), 1); CHECK(closeHoles(h, hid, imp) == 1); CHECK(openEdges(h) == 0, "還有 %d 條邊開著", openEdges(h)); CHECK(hid.size() == h.p.size() && imp.size() == h.p.size());
}

TEST(l_plant, "走進去 植物 每一片葉子都認得，存成清單再長回來一樣多") {
    for (const char* t : {R"({"make":"fern","seed":3})", R"({"make":"bush","seed":5})", R"({"make":"tree","seed":2,"height":6})", R"({"make":"herb","seed":4})"}) {
        const Json j = J(t); const std::string k = j.str("make", ""); GenCtx c; c.materials = stdMaterials(); Model m; if (!generate(c, j, m, "m")) { CHECK(false, "%s 做不出來：%s", t, c.errors.empty() ? "" : c.errors[0].c_str()); continue; }
        std::vector<Vec4> L{Vec4(0, 0, 0, 0)}; size_t all = m.mesh.tris(), rest = 0; Box3 b0 = m.mesh.bounds(); for (auto& p : m.parts) { L.push_back(Vec4(p.pivot, p.wind)); all += p.mesh.tris(); const Box3 q = p.mesh.bounds(); b0.add(q.lo + p.pivot); b0.add(q.hi + p.pivot); }
        const Foliage f = findFoliage(m); for (auto& r : f.rest) rest += r.tris(); CHECK(f.leaf.size() > 20 && rest * 12 < all, "%s：認出 %zu 片葉子、%zu 段莖，%zu 個三角形裡有 %zu 個認不出來", k.c_str(), f.leaf.size(), f.stem.size(), all, rest);
        const std::string s = encodePlant(f, L, PlantOpt()); Foliage g; CHECK(decodePlant(s.data(), s.size(), L, g), "%s 解不開", k.c_str()); CHECK(g.leaf.size() == f.leaf.size() && g.stem.size() == f.stem.size(), "%s：%zu 片葉子變成 %zu、%zu 段莖變成 %zu", k.c_str(), f.leaf.size(), g.leaf.size(), f.stem.size(), g.stem.size());
        f32 a = 0, b = 0; Box3 x, y; auto sum = [](const LeafRec& l, f32& s, Box3& q) { s += l.L * l.W; q.add(l.p); q.add(l.p + rot(l.q, Vec3(0, l.L, 0))); }; for (auto& l : f.leaf) sum(l, a, x); for (auto& l : g.leaf) sum(l, b, y); CHECK(fabsf(a - b) < a * 0.08f, "%s：葉子面積 %.3f 變成 %.3f 平方公尺", k.c_str(), a, b); const f32 e = len(x.hi - x.lo); CHECK(dist(x.lo, y.lo) < e * 0.08f && dist(x.hi, y.hi) < e * 0.08f, "%s 的外框變了 %.3f、%.3f（大小 %.2f）", k.c_str(), dist(x.lo, y.lo), dist(x.hi, y.hi), e);
        Foliage g2; CHECK(decodePlant(s.data(), s.size(), L, g2) && g2.leaf.size() == g.leaf.size() && !memcmp((const void*)&g2.leaf[0].p, (const void*)&g.leaf[0].p, 12), "同一份資料每次長出來要一樣"); LOG("    %s：%zu 個三角形 → %zu 片葉子、%zu 段莖 → %.1f KB", k.c_str(), all, f.leaf.size(), f.stem.size(), (f32)s.size() / 1e3f);
    }
}

TEST(l_walk, "走進去 走路 會踩地、上台階、沿著牆滑、鑽過橋下") {
    Mesh m = mkGrid(12, 12, 24, 24); auto box = [&](Vec3 size, Vec3 at) { Mat34 x; x.m[0][3] = at.x; x.m[1][3] = at.y; x.m[2][3] = at.z; m.append(mkBox(size), x); }; box(Vec3(0.3f, 2, 5), Vec3(2, 1, 0)); box(Vec3(1, 0.3f, 1), Vec3(-2, 0.15f, 0)); box(Vec3(1.2f, 0.8f, 1.2f), Vec3(0, 0.4f, -3)); box(Vec3(3, 0.2f, 2), Vec3(-3, 2.5f, 3.5f));
    Bvh B; B.build(m); const WalkMap w = walkMap(B, Box3{Vec3(-5, -1, -5), Vec3(5, 4, 5)}, {Vec3(0, 0.2f, 0)}); CHECK(!w.empty()); if (w.empty()) return; f32 top = 0; for (f32 h : w.h) top = mmax(top, h); CHECK(top < 0.4f, "爬到 %.2f 公尺高的地方去了（牆頂、橋上都走不到）", top);
    Vec3 p = w.move(Vec3(0, 0, 0), 4, 0); CHECK(p.x > 1.35f && p.x < 1.75f, "牆在 1.85，人停在 %.2f", p.x); p = w.move(Vec3(0, 0, 0), 3, 1.5f); CHECK(p.x < 1.75f && p.z > 1.2f, "斜斜撞牆要沿著滑：停在 %.2f, %.2f", p.x, p.z);
    p = w.move(Vec3(-0.8f, 0, 0), -1.2f, 0); CHECK(fabsf(p.y - 0.3f) < 0.02f && p.x < -1.8f, "台階 30 公分上得去：%.2f, %.2f", p.x, p.y); p = w.move(p, 1.4f, 0); CHECK(fabsf(p.y) < 0.02f, "再走下來 %.2f", p.y); p = w.move(Vec3(0, 0, -1), 0, -3); CHECK(p.z > -2.35f && p.y < 0.05f, "80 公分高的桌子過不去：%.2f, %.2f", p.z, p.y);
    p = w.move(Vec3(0, 0, 3.5f), -3, 0); CHECK(p.x < -2.8f && p.y < 0.05f, "橋下淨高 2.4 公尺走得過去：%.2f, %.2f", p.x, p.y); const Vec3 q = w.near(Vec3(0, 5, 0)); CHECK(len(q) < 0.2f);
    const std::string s = packWalk(w); WalkMap u; CHECK(unpackWalk(s.data(), s.size(), u) && u.at == w.at && u.h.size() == w.h.size() && u.nx == w.nx && u.step == w.step); f32 e = 0; for (size_t i = 0; i < mmin(u.h.size(), w.h.size()); i++) e = mmax(e, fabsf(u.h[i] - w.h[i])); CHECK(e < 0.006f, "高度差 %.3f", e); LOG("    %zu 格 → %zu 個位元組", w.h.size(), s.size());
}

// 一個穿裙子的人走一秒：烘成曲線、壓過、解開，和影片同一刻的表面比
TEST(l_cast, "走進去 人物 存成曲線再解開，和影片差不到幾公釐") {
    Film F; F.world.useCache = false; std::string e; const Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"shots":[{"name":"一","from":0,"to":0.5,"at":[1,1.5,3],"look":[0,1.2,0],"fov":30},{"name":"二","from":0.5,"to":1,"at":[-2,1.2,2],"look":[0,1,0],"fov":40}],"actors":[{"id":"a","make":"human","at":[0,0,0],"motion":"walk","hairStyle":"bob"}]})", &e); CHECK(e.empty(), "%s", e.c_str()); if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    CastBake o; o.glowRays = 0; LiveCast C; std::vector<Material> mats; CastSteps st; CHECK(bakeCast(F, C, mats, st, o, &e), "%s", e.c_str()); if (C.parts.empty()) { CHECK(false, "沒有表面"); return; } LiveCast D; const std::string T = packCastTime(C); CHECK(unpackCastTime(T.data(), T.size(), D)); size_t bytes = T.size();
    for (size_t k = 0; k < C.parts.size(); k++) { const std::string s = packCastPart(C.parts[k], o.step, st.part[k]); bytes += s.size(); CastPart p; CHECK(unpackCastPart(s.data(), s.size(), p), "第 %zu 塊解不開", k); CHECK(p.mesh.tris() == C.parts[k].mesh.tris() && p.moving == C.parts[k].moving && p.band.size() == C.parts[k].band.size()); size_t odd = 0; for (auto& q : p.mesh.skin) { int w = 0; for (f32 x : q.w) w += (int)(x * (f32)CAST_WEIGHTS + 0.5f); odd += w != CAST_WEIGHTS; } CHECK(!odd, "%zu 個頂點的權重加起來不是 1：離原點越遠歪越多", odd); D.parts.push_back(std::move(p)); }
    for (size_t k = 0; k < C.hairs.size(); k++) { const std::string s = packCastHair(C.hairs[k], st.hair[k]); bytes += s.size(); CastHair h; CHECK(unpackCastHair(s.data(), s.size(), h) && h.count == C.hairs[k].count && h.rest.size() == C.hairs[k].rest.size(), "第 %zu 叢頭髮", k); D.hairs.push_back(std::move(h)); }
    for (f32 t : {0.0f, 0.31f, 0.77f, 1.0f}) {
        F.evalActors(t); std::vector<Vec3> P; std::vector<u32> I; Actor& A = *F.actors[0]; auto Q = A.parts(); for (size_t k = 0; k < Q.size(); k++) if (Q[k].rest) { const size_t b = P.size(); P.resize(b + Q[k].rest->p.size()); std::vector<Renderer::DynMap::A> q(Q[k].rest->p.size()); A.write((int)k, {&P[b], q.data()}); for (u32 i : Q[k].rest->idx) I.push_back((u32)b + i); } Bvh B; B.build(P, I);
        CastFrame f; D.eval(t, f); std::vector<f32> far; size_t at = 0; for (auto& p : D.parts) { for (size_t v = 0; v < p.mesh.p.size(); v++) { Vec3 x = v < p.moving ? f.p[at + v] : p.mesh.p[v]; if (!(p.cloth && v < p.moving)) { Vec3 y; for (int k = 0; k < 4; k++) if (p.mesh.skin[v].w[k] > 0) y += f.bone[p.mesh.skin[v].j[k]].pt(x) * p.mesh.skin[v].w[k]; x = y; } Vec3 on, n; far.push_back(B.closest(x, 0.2f, &on, &n)); } at += p.moving; }
        std::sort(far.begin(), far.end()); const f32 mid = far[far.size() / 2], bad = far[far.size() * 99 / 100]; CHECK(mid < 0.002f && bad < 0.012f, "第 %.2f 秒：一半的頂點差 %.1f 公釐、最差的百分之一差 %.1f 公釐", t, mid * 1000, bad * 1000);
        int s = -1; const CastCam c = D.camera(t, &s); const Camera k = F.camera(t); CHECK(dist(c.p, k.pos) < 1e-3f && fabsf(c.fov - k.fovy) < 0.05f && s == (t < 0.5f ? 0 : 1), "第 %.2f 秒的鏡頭：差 %.4f 公尺、第 %d 個", t, dist(c.p, k.pos), s);
    }
    LOG("    %.0f KB", (f32)bytes / 1e3f);
}

TEST(l_pack, "顯示卡 走進去 整包：每一塊都解得開、內容一樣名字就一樣") {
    { Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } } const std::string f = joinPath(tmpDir(), "s.json");
    writeFile(f, R"({"title":"小場景","fps":24,"duration":1,"size":[320,180],"sky":{"azimuth":200,"elevation":40},"models":{"石":{"make":"rock","size":[0.8,0.5,0.7],"seed":3},"蕨":{"make":"fern","seed":2},"箱":{"make":"shape","material":"wood","parts":[{"box":[1,0.6,1],"at":[0,0.3,0]}]},"地":{"make":"shape","parts":[{"box":[9,0.1,9],"at":[0,-0.05,0]}]}},"place":[{"model":"地","floor":true},{"model":"石","at":[1,0,-1]},{"model":"蕨","at":[-1,0,-1]},{"model":"蕨","at":[-1.4,0,-2]},{"model":"箱","at":[0,0,-3]}],"shots":[{"name":"看","from":0,"to":1,"at":[0,1.5,3],"look":[0,0.5,-1],"fov":45}]})");
    PackOpt o; o.scene.rays = 32; LivePack a, b; std::string e; CHECK(packFilm(f, o, a, &e), "%s", e.c_str()); CHECK(packFilm(f, o, b, &e), "%s", e.c_str()); if (a.pieces.empty()) return; CHECK(a.list == b.list, "同一部影片打包兩次，目錄要一樣"); const Json j = J(a.list.c_str()); CHECK(j["format"].i() == 1 && j["pieces"].size() == a.pieces.size() && a.first > 3 && a.first <= a.pieces.size()); std::set<u32> kinds; for (auto& q : a.pieces) kinds.insert(q.kind); for (u32 k : {PK_HEAD, PK_GRID, PK_ITEMS, PK_PLANT, PK_SOLID, PK_TIME, PK_WALK}) CHECK(kinds.count(k), "少了第 %u 種", k); CHECK(!kinds.count(PK_PART));
    LiveLoad L; size_t bad = 0; for (size_t i = 0; i < a.pieces.size(); i++) { const LivePiece& q = a.pieces[i]; bad += j["pieces"][i][3].str() != pieceName(q.data); if (!L.take(q.kind, q.index, q.data.data(), q.data.size())) { bad++; continue; } if (i + 1 == a.first) { LiveScene s; L.build(s); CHECK(!s.items.empty() && !s.leaf.empty(), "收到第一眼就要畫得出來"); } } CHECK(!bad, "%zu 塊有問題", bad); LiveScene s; L.build(s); CHECK(s.items.size() >= 4 && !L.walk.empty()); CHECK(dist(L.cast.camera(0.5f).p, Vec3(0, 1.5f, 3)) < 0.01f, "沒有人物也要有影片的鏡頭");
    for (auto& q : a.pieces) for (int i = 0; i < 6; i++) { std::string x = q.data; if (x.size() < 9) continue; x[(size_t)(hash3((u32)i, (u32)x.size(), 9) % x.size())] ^= 0x15; LiveLoad M = L; M.take(q.kind, q.index, x.data(), x.size()); } LOG("    %zu 塊、%.0f KB，第一眼 %.0f KB", a.pieces.size(), (f32)a.bytes(0, (u32)a.pieces.size()) / 1e3f, (f32)a.bytes(0, a.first) / 1e3f);      // 壞掉的資料可以解不開，不可以當掉
}

// 改了 engine/live 要記得重編瀏覽器用的那一份（web/live/build.sh 把每個原始檔的 cksum 寫在旁邊）
TEST(l_wasm, "走進去 瀏覽器用的 WASM 和現在的原始碼是同一版") {
    std::string l, s; CHECK(readFile(joinPath(I2M_ROOT, "web/live/live.wasm.src"), l)); std::vector<std::string> bad; size_t n = 0, i = 0; while (i < l.size()) { size_t e = l.find('\n', i); if (e == std::string::npos) e = l.size(); const std::string q = l.substr(i, e - i); i = e + 1; const size_t k = q.find(' '), z = q.rfind(' '); if (k == std::string::npos) continue; n++; const std::string f = q.substr(z + 1); s.clear(); readFile(joinPath(I2M_ROOT, f), s);
        u32 h = 0; auto step = [&](u32 b) { h ^= b << 24; for (int e2 = 0; e2 < 8; e2++) h = h & 0x80000000u ? h << 1 ^ 0x04c11db7u : h << 1; }; for (char c : s) step((u8)c); for (size_t e2 = s.size(); e2; e2 >>= 8) step(e2 & 255); if (std::to_string(~h) != q.substr(0, k)) bad.push_back(f); }
    CHECK(n > 20 && bad.empty(), "%s 改過了，請執行 WASI_SDK=… web/live/build.sh", bad.empty() ? "清單" : bad[0].c_str());
}
