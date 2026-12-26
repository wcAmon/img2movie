#include "packer.h"

#include <atomic>

#include "../net/http.h"
#include "pack.h"
#include "plantcodec.h"

namespace i2m {

std::string pieceName(const std::string& d) { const std::string h = sha1(d); std::string s; for (size_t i = 0; i < 12; i++) s += strf("%02x", (u8)h[i]); return s; }

// 粗的那一份的光：細的每個頂點照它管的面積，分給它落在的那個粗三角形的三個角（只抄最近的一點，會抄到石縫裡的黑）
struct Onto {
    std::vector<u32> tri; std::vector<Vec3> bar; std::vector<f32> w; const Mesh &a, &b; std::vector<u32> alone; std::vector<u32> near;
    Onto(const Mesh& fine, const Mesh& rough) : tri(fine.verts()), bar(fine.verts()), w(fine.verts(), 0), a(fine), b(rough) {
        for (size_t i = 0; i < a.idx.size(); i += 3) { const f32 s = len(cross(a.p[a.idx[i + 1]] - a.p[a.idx[i]], a.p[a.idx[i + 2]] - a.p[a.idx[i]])); for (size_t e = 0; e < 3; e++) w[a.idx[i + e]] += s; }
        Bvh B; B.build(b.p, b.idx); parallelFor(a.verts(), [&](size_t v) { Vec3 q, n; u32 t = 0; if (B.closest(a.p[v], 1e9f, &q, &n, &t) > 1e8f) { w[v] = 0; return; } if (dot(n, a.n[v]) < 0) w[v] *= 0.02f; const u32* T = &b.idx[B.order[t] * 3]; tri[v] = B.order[t]; const Vec3 A = b.p[T[0]], e1 = b.p[T[1]] - A, e2 = b.p[T[2]] - A, e = q - A; const f32 d11 = dot(e1, e1), d12 = dot(e1, e2), d22 = dot(e2, e2), d1 = dot(e, e1), d2 = dot(e, e2), D = d11 * d22 - d12 * d12; const f32 u = D > 1e-14f ? msat((d22 * d1 - d12 * d2) / D) : 0, z = D > 1e-14f ? msat((d11 * d2 - d12 * d1) / D) : 0; bar[v] = Vec3(mmax(0.0f, 1 - u - z), u, z); }, 256);
        std::vector<f32> s(b.verts(), 0); for (size_t v = 0; v < a.verts(); v++) for (int e = 0; e < 3; e++) s[b.idx[tri[v] * 3 + (u32)e]] += w[v] * bar[v][e]; Bvh A; bool built = false; for (u32 v = 0; v < s.size(); v++) if (s[v] <= 1e-9f) { if (!built) { A.build(a.p, a.idx); built = true; } Vec3 q, n; u32 t = 0; A.closest(b.p[v], 1e9f, &q, &n, &t); alone.push_back(v); near.push_back(a.idx[A.order[t] * 3]); }      // 一個細頂點也沒落在旁邊的角
    }
    std::vector<Vec3> light(const Vec3* e) const { std::vector<Vec3> s(b.verts()); std::vector<f32> k(b.verts(), 0); for (size_t v = 0; v < a.verts(); v++) for (int c = 0; c < 3; c++) { const u32 q = b.idx[tri[v] * 3 + (u32)c]; const f32 g = w[v] * bar[v][c]; s[q] += e[v] * g; k[q] += g; } for (size_t v = 0; v < s.size(); v++) if (k[v] > 1e-9f) s[v] = s[v] / k[v]; for (size_t i = 0; i < alone.size(); i++) s[alone[i]] = e[near[i]]; return s; }
};

bool packFilm(const std::string& path, const PackOpt& o, LivePack& P, std::string* err) {
    P = LivePack(); const f64 t0 = nowSec(); auto fail = [&](const Film& F) { if (err) { err->clear(); for (auto& e : F.ctx.errors) *err += e + "\n"; } return false; }; auto say = [&](const std::string& s) { if (o.verbose) { printf("%s\n", s.c_str()); fflush(stdout); } };
    Film G; G.only = {"nobody"}; if (!G.load(path)) return fail(G); LiveSrc S; gatherLive(G, S, o.scene); say(strf("場景讀好、減好面：%.1f 秒", nowSec() - t0));
    // 植物先壓再解開：烘光要看到瀏覽器會長出來的那個樣子
    std::vector<std::string> plant(S.models.size()); std::atomic<bool> bad{false}; parallelFor(plant.size(), [&](size_t i) { LiveSrcModel& m = S.models[i]; if (!m.f.count()) return; plant[i] = encodePlant(m.f, m.limbs, PlantOpt()); Foliage f; if (!decodePlant(plant[i].data(), plant[i].size(), m.limbs, f)) { bad = true; return; } m.f = std::move(f); }); if (bad) { if (err) *err = "植物壓過之後解不開"; return false; }
    WalkMap W = walkLive(G, S); focusLive(G, S, W, o.scene); say(strf("走得到的地方 %.0f 平方公尺", (f32)W.h.size() * W.step * W.step)); if (!bakeLive(G, S, o.scene, err)) return false;
    LiveHead H; H.sky = G.sky; { const f32 f[11] = {G.fog.density, G.fog.base, G.fog.height, G.fog.g, G.fog.color.x, G.fog.color.y, G.fog.color.z, G.fog.maxDist, G.fog.ambient, G.fog.noise, G.fog.noiseScale}, g[8] = {G.grade.exposure, G.grade.bloom, G.grade.vignette, G.grade.grain, G.grade.contrast, G.grade.saturation, G.grade.warmth, G.grade.tint}, w[6] = {G.world.wind.dir.x, G.world.wind.dir.y, G.world.wind.dir.z, G.world.wind.strength, G.world.wind.gust, G.world.wind.speed}; memcpy(H.fog, f, sizeof f); memcpy(H.grade, g, sizeof g); memcpy(H.wind, w, sizeof w); }
    H.mats = S.mats; H.castMat = (u32)(S.mats.size() / 24); for (auto& m : S.models) { LiveHead::M q; for (u32 k : m.kinds) q.kinds.push_back((u8)k); q.limbs = m.limbs; q.mat = m.mat; q.back = m.back; q.lit = m.lit; H.models.push_back(q); }
    // 人物（影片要連角色一起再讀一次）
    Film F; if (!F.load(path)) return fail(F); LiveCast C; CastSteps st; { std::vector<Material> mats; CastBake cb = o.cast; cb.nobody = !o.people; cb.probe = &S; if (!bakeCast(F, C, mats, st, cb, err)) return false; for (auto& q : mats) { f32 b[24] = {}; memcpy(b, &q, 80); b[20] = (f32)q.kind; b[21] = (f32)q.flags; H.mats.insert(H.mats.end(), b, b + 24); } }
    { const Camera c = F.camera(F.refTime); H.first.p = c.pos; H.first.q = c.q; H.first.fov = c.fovy; H.first.lens = c.lens; H.first.focus = c.focus; H.first.exposure = c.exposure; H.start = W.empty() ? c.pos - Vec3(0, 1.6f, 0) : W.near(c.pos - Vec3(0, 1.6f, 0)); const Vec3 d = c.fwd(); H.yaw = atan2f(-d.x, -d.z); }
    auto add = [&](u32 kind, u32 index, u32 level, std::string d) { P.pieces.push_back({kind, index, level, std::move(d)}); };
    add(PK_HEAD, 0, 0, packHead(H)); for (u32 g = 0; g < 2; g++) add(PK_GRID, g, 0, packGrid(S.grid[g])); add(PK_ITEMS, 0, 0, packItems(S));
    std::vector<LivePiece> solid[2]; std::vector<std::string> z[2]; for (auto& q : z) q.resize(S.models.size()); parallelFor(S.models.size(), [&](size_t m) {
        const LiveSrcModel& M = S.models[m]; if (M.solid.idx.empty()) return; std::vector<const Vec3*> L; if (M.lit) for (auto& i : S.items) if (i.model == m) L.push_back(&S.vert[i.light]); z[1][m] = packSolid(M.solid, L, 0.002f);
        if (M.lit && !M.rough.idx.empty() && M.rough.tris() < M.solid.tris() * 3 / 4) { const Onto on(M.solid, M.rough); std::vector<std::vector<Vec3>> e; for (auto* l : L) e.push_back(on.light(l)); std::vector<const Vec3*> q; for (auto& x : e) q.push_back(x.data()); z[0][m] = packSolid(M.rough, q, 0.005f); if (z[0][m].size() > z[1][m].size() / 2) z[0][m].clear(); } });      // 粗的省不到一半就不必送兩次
    for (u32 m = 0; m < S.models.size(); m++) { const bool two = !z[0][m].empty(); if (two) solid[0].push_back({PK_SOLID, m, 0, std::move(z[0][m])}); if (!z[1][m].empty()) solid[two ? 1 : 0].push_back({PK_SOLID, m, 1, std::move(z[1][m])}); }
    for (auto& q : solid[0]) P.pieces.push_back(std::move(q)); for (u32 m = 0; m < plant.size(); m++) if (!plant[m].empty()) add(PK_PLANT, m, 0, std::move(plant[m])); for (u32 m = 0; m < S.models.size(); m++) { bool lit = false; for (auto& l : S.models[m].f.leaf) lit |= l.lit != 0; if (lit) add(PK_LEAFLIGHT, m, 0, packLit(S.models[m].f, S.models[m].back)); }
    P.first = (u32)P.pieces.size(); if (!W.empty()) add(PK_WALK, 0, 0, packWalk(W));
    { add(PK_TIME, 0, 0, packCastTime(C)); std::vector<std::string> a(C.parts.size()), b(C.hairs.size()); parallelFor(a.size(), [&](size_t k) { a[k] = packCastPart(C.parts[k], o.cast.step, st.part[k]); }); parallelFor(b.size(), [&](size_t k) { b[k] = packCastHair(C.hairs[k], st.hair[k]); }); for (u32 k = 0; k < a.size(); k++) add(PK_PART, k, 0, std::move(a[k])); for (u32 k = 0; k < b.size(); k++) add(PK_HAIR, k, 0, std::move(b[k])); }
    for (auto& q : solid[1]) P.pieces.push_back(std::move(q));
    { LiveLoad L; for (size_t i = 0; i < P.pieces.size(); i++) { const LivePiece& q = P.pieces[i]; if (!L.take(q.kind, q.index, q.data.data(), q.data.size())) { if (err) *err = strf("打包出來的第 %zu 塊（種類 %u、第 %u 個）自己解不開，這是程式的錯", i, q.kind, q.index); return false; } } }
    auto str = [](const std::string& s) { return Json(s).dump(); }; std::string& J = P.list; J = strf("{\"format\":1,\"title\":%s,\"seconds\":%g,\"fps\":%g,\"size\":[%d,%d],\"still\":%g,\"shots\":[", str(F.title).c_str(), F.duration, F.fps, F.width, F.height, F.refTime);
    for (size_t i = 0; i < F.shots.size(); i++) J += strf("%s{\"name\":%s,\"from\":%g,\"to\":%g}", i ? "," : "", str(F.shots[i].name).c_str(), F.shots[i].from, F.shots[i].to); J += "],\"actors\":["; for (size_t i = 0; i < C.actors.size(); i++) {      // 角色：名字給人看（film.json 的 actors[].name；沒寫的話人和馬用通稱，其他東西不列進「繞著誰看」的清單）
            std::string make, name; for (size_t q = 0; q < F.doc["actors"].size(); q++) { const Json& a = F.doc["actors"][q]; if (a.str("id", "") == C.actors[i].id) { make = a.str("make", ""); name = a.str("name", ""); } } if (name.empty()) name = make == "human" ? "人物" : make == "horse" ? "馬" : "";
            J += strf("%s{\"id\":%s,\"make\":%s,\"name\":%s}", i ? "," : "", str(C.actors[i].id).c_str(), str(make).c_str(), str(name).c_str()); }
    J += strf("],\"first\":%u,\"pieces\":[", P.first); for (size_t i = 0; i < P.pieces.size(); i++) { const LivePiece& q = P.pieces[i]; J += strf("%s[%u,%u,%u,\"%s\",%zu]", i ? "," : "", q.kind, q.index, q.level, pieceName(q.data).c_str(), q.data.size()); } J += "]}\n"; say(strf("打包好了：%.1f 秒", nowSec() - t0)); return true;
}

}  // namespace i2m
