#include "packer.h"

#include <atomic>

#include "../net/http.h"
#include "count.h"
#include "pack.h"
#include "plantcodec.h"
#include "reduce.h"

namespace i2m {

std::string pieceName(const std::string& d) { const std::string h = sha1(d); std::string s; for (size_t i = 0; i < 12; i++) s += strf("%02x", (u8)h[i]); return s; }

bool packFilm(const std::string& path, const PackOpt& o, LivePack& P, std::string* err) {
    P = LivePack(); const f64 t0 = nowSec(); auto fail = [&](const Film& F) { if (err) { err->clear(); for (auto& e : F.ctx.errors) *err += e + "\n"; } return false; }; auto say = [&](const std::string& s) { if (o.verbose) { printf("%s\n", s.c_str()); fflush(stdout); } };
    Film F; if (!F.load(path)) return fail(F); LiveSrc S; viewLive(F, S); Film G; G.only = {"nobody"}; if (!G.load(path)) return fail(G); gatherLive(G, S, o.scene);      // G：只有場景，烘光時不能有人
 say(strf("場景讀好、減好面：%.1f 秒", nowSec() - t0));
    // 植物先壓再解開：烘光要看到瀏覽器會長出來的那個樣子
    std::vector<std::string> plant(S.models.size()); std::atomic<bool> bad{false}; parallelFor(plant.size(), [&](size_t i) { LiveSrcModel& m = S.models[i]; if (!m.f.count()) return; plant[i] = encodePlant(m.f, m.limbs, PlantOpt()); Foliage f; if (!decodePlant(plant[i].data(), plant[i].size(), m.limbs, f)) { bad = true; return; } m.f = std::move(f); }); if (bad) { if (err) *err = "植物壓過之後解不開"; return false; }
    WalkMap W = walkLive(G, S); focusLive(G, S, W, o.scene); say(strf("走得到的地方 %.0f 平方公尺", (f32)W.h.size() * W.step * W.step)); if (!bakeLive(G, S, o.scene, err)) return false;
    LiveHead H; H.sky = G.sky; { SkyMap k; bakeSky(G.sky, k); sunLive(S, k.sunDir); memcpy(H.sun, S.sun, sizeof H.sun); } { const f32 f[11] = {G.fog.density, G.fog.base, G.fog.height, G.fog.g, G.fog.color.x, G.fog.color.y, G.fog.color.z, G.fog.maxDist, G.fog.ambient, G.fog.noise, G.fog.noiseScale}, g[8] = {G.grade.exposure, G.grade.bloom, G.grade.vignette, G.grade.grain, G.grade.contrast, G.grade.saturation, G.grade.warmth, G.grade.tint}, w[6] = {G.world.wind.dir.x, G.world.wind.dir.y, G.world.wind.dir.z, G.world.wind.strength, G.world.wind.gust, G.world.wind.speed}; memcpy(H.fog, f, sizeof f); memcpy(H.grade, g, sizeof g); memcpy(H.wind, w, sizeof w); }
    H.mats = S.mats; H.castMat = (u32)(S.mats.size() / 24); for (auto& m : S.models) { LiveHead::M q; for (u32 k : m.kinds) q.kinds.push_back((u8)k); q.limbs = m.limbs; q.mat = m.mat; q.back = m.back; q.lit = m.lit; H.models.push_back(q); }
    // 人物
    if (!F.lamps.empty()) lampsLive(F, S); LiveCast C; CastSteps st; { std::vector<Material> mats; CastBake cb = o.cast; cb.nobody = !o.people; cb.probe = &S; { f64 n = 0; for (auto& t : S.items) n += S.models[t.model].lit ? (f64)S.models[t.model].solid.tris() : 0; for (auto& m : S.models) n += (f64)m.solid.tris() + (f64)m.f.count(); if (n < 100e3) cb.rate *= 0.12f; }      /* 小場景還有空間：人物也留細一點，肩膀、帽子的輪廓才圓 */ if (!bakeCast(F, C, mats, st, cb, err)) return false; for (auto& q : mats) { f32 b[24] = {}; memcpy(b, &q, 80); b[20] = (f32)q.kind; b[21] = (f32)q.flags; H.mats.insert(H.mats.end(), b, b + 24); } }
    { const Camera c = F.camera(F.refTime); H.first.p = c.pos; H.first.q = c.q; H.first.fov = c.fovy; H.first.lens = c.lens; H.first.focus = c.focus; H.first.exposure = c.exposure; H.start = W.empty() ? c.pos - Vec3(0, 1.6f, 0) : W.near(c.pos - Vec3(0, 1.6f, 0)); const Vec3 d = c.fwd(); H.yaw = atan2f(-d.x, -d.z); }
    auto add = [&](u32 kind, u32 index, u32 level, std::string d) { P.pieces.push_back({kind, index, level, std::move(d)}); };
    add(PK_HEAD, 0, 0, packHead(H)); for (u32 g = 0; g < 2; g++) add(PK_GRID, g, 0, packGrid(S.grid[g])); add(PK_ITEMS, 0, 0, packItems(S));
    // 用到哪些材質：瀏覽器只編用得到的著色器
    std::map<u32, bool> gs, gc; bool plant0 = false; f32 shiny = 0;           // shiny：照得出周圍的表面有幾平方公尺（金屬算足，漆和塑膠只反射一點點，算四分之一）。太少就不值得多畫四張環境圖：載入會慢半秒
    auto mirrors = [&](const Mesh& Q, u32 mat0, const std::vector<f32>& M) { f32 sum = 0; for (size_t i = 0; i < Q.idx.size(); i += 3) { const f32* q = &M[(mat0 + (Q.aux[Q.idx[i]] & 255)) * 24]; const u32 k = (u32)(q[20] + 0.5f); if (liveGloss(k, q)) sum += 0.5f * len(cross(Q.p[Q.idx[i + 1]] - Q.p[Q.idx[i]], Q.p[Q.idx[i + 2]] - Q.p[Q.idx[i]])) * (k == K_METAL || q[7] > 0 ? 1.0f : 0.25f) * (q[3] < 0.2f ? 2.0f : 1.0f); } return sum; };
    std::vector<f32> put(S.models.size(), 0); for (auto& t : S.items) put[t.model] += sq(len(t.xf.col(0))); for (size_t i = 0; i < S.models.size(); i++) { const LiveSrcModel& m = S.models[i]; plant0 |= m.f.count() > 0; std::map<u32, bool> slot; for (u32 a : m.solid.aux) slot[a & 255] = true; for (auto& k : slot) { const u32 g = liveGroup(m.kinds[k.first], &S.mats[(m.mat + k.first) * 24]); gs[g] = true; if (g == 18 || g == 19) shiny += 1; } shiny += mirrors(m.solid, m.mat, S.mats) * put[i]; }
    std::vector<Vec3> moving; for (auto& p : C.parts) { std::map<u32, bool> slot; for (u32 a : p.mesh.aux) slot[a & 255] = true; for (auto& k : slot) { const f32* q = &H.mats[(H.castMat + p.mat + k.first) * 24]; const u32 g = castGroup((u32)(q[20] + 0.5f), q); gc[g] = true; if (g == 18 || g == 19) shiny += 1; } const f32 area = mirrors(p.mesh, H.castMat + p.mat, H.mats); shiny += area; if (area > 0.05f && !C.path.empty()) for (int f = 0; f < C.frames; f += mmax(1, C.frames / 6)) moving.push_back(C.path[(size_t)f * C.actors.size() + (size_t)p.actor].p + Vec3(0, 1, 0)); }
    const bool gloss = shiny > 0.15f; if (o.verbose) printf("  亮面 %.2f 平方公尺%s\n", shiny, gloss ? "" : "：不用環境圖"); if (gloss) envLive(S, moving); if (!S.more.lamps.empty() || !S.more.env.empty()) add(PK_EXTRA, 0, 0, packExtra(S.more));
    std::vector<LivePiece> solid[2]; std::vector<std::string> z[2]; for (auto& q : z) q.resize(S.models.size()); parallelFor(S.models.size(), [&](size_t m) {
        const LiveSrcModel& M = S.models[m]; if (M.solid.idx.empty()) return; std::vector<const Vec3*> L; if (M.lit) for (auto& i : S.items) if (i.model == m) L.push_back(&S.vert[i.light]); z[1][m] = packSolid(M.solid, M.limb, M.kinds, L, 0.002f);
        if (M.lit && !M.rough.idx.empty() && M.rough.tris() < M.solid.tris() * 3 / 4) { const MeshOnto on(M.solid, M.rough); std::vector<std::vector<Vec3>> e; for (auto* l : L) e.push_back(on.light(l)); std::vector<const Vec3*> q; for (auto& x : e) q.push_back(x.data()); z[0][m] = packSolid(M.rough, {}, M.kinds, q, 0.005f); if (z[0][m].size() > z[1][m].size() / 2) z[0][m].clear(); } });      // 粗的省不到一半就不必送兩次
    { size_t all = 0; for (auto& q : z[1]) all += q.size(); if (all < 600000) for (auto& q : z[0]) q.clear(); }      // 整個場景本來就很小：直接送細的
    for (u32 m = 0; m < S.models.size(); m++) { const bool two = !z[0][m].empty(); if (two) solid[0].push_back({PK_SOLID, m, 0, std::move(z[0][m])}); if (!z[1][m].empty()) solid[two ? 1 : 0].push_back({PK_SOLID, m, 1, std::move(z[1][m])}); }
    for (auto& q : solid[0]) P.pieces.push_back(std::move(q)); for (u32 m = 0; m < plant.size(); m++) if (!plant[m].empty()) add(PK_PLANT, m, 0, std::move(plant[m])); for (u32 m = 0; m < S.models.size(); m++) { bool lit = false; for (auto& l : S.models[m].f.leaf) lit |= l.lit != 0; if (lit) add(PK_LEAFLIGHT, m, 0, packLit(S.models[m].f, S.models[m].back)); }
    P.first = (u32)P.pieces.size(); if (!W.empty()) add(PK_WALK, 0, 0, packWalk(W));
    { add(PK_TIME, 0, 0, packCastTime(C)); std::vector<std::string> a(C.parts.size()), b(C.hairs.size()); parallelFor(a.size(), [&](size_t k) { a[k] = packCastPart(C.parts[k], o.cast.step, st.part[k]); }); parallelFor(b.size(), [&](size_t k) { b[k] = packCastHair(C.hairs[k], st.hair[k]); }); for (u32 k = 0; k < a.size(); k++) add(PK_PART, k, 0, std::move(a[k])); for (u32 k = 0; k < b.size(); k++) add(PK_HAIR, k, 0, std::move(b[k])); }
    for (auto& q : solid[1]) P.pieces.push_back(std::move(q));
    { LiveLoad L; for (size_t i = 0; i < P.pieces.size(); i++) { const LivePiece& q = P.pieces[i]; if (!L.take(q.kind, q.index, q.data.data(), q.data.size())) { if (err) *err = strf("打包出來的第 %zu 塊（種類 %u、第 %u 個）自己解不開，這是程式的錯", i, q.kind, q.index); return false; } } const f64 c0 = nowSec(); for (auto& s : countLive(F, L, o.people)) P.notes.push_back(s); if (o.verbose) printf("  數過零件（%.1f 秒）\n", nowSec() - c0); }
    auto str = [](const std::string& s) { return Json(s).dump(); }; std::string& J = P.list; J = strf("{\"format\":1,\"title\":%s,\"seconds\":%g,\"fps\":%g,\"size\":[%d,%d],\"still\":%g,\"shots\":[", str(F.title).c_str(), F.duration, F.fps, F.width, F.height, F.refTime);
    for (size_t i = 0; i < F.shots.size(); i++) J += strf("%s{\"name\":%s,\"from\":%g,\"to\":%g}", i ? "," : "", str(F.shots[i].name).c_str(), F.shots[i].from, F.shots[i].to); J += "],\"actors\":["; std::map<std::string, int> many, nth; for (size_t q = 0; q < F.doc["actors"].size(); q++) { const Json& a = F.doc["actors"][q]; if (a.str("name", "").empty()) many[a.str("make", "")]++; } for (size_t i = 0; i < C.actors.size(); i++) {      // 角色：名字給人看（film.json 的 actors[].name；沒寫的話人和馬用通稱，不只一個就編號；其他東西不列進「繞著誰看」的清單）
            std::string make, name; for (size_t q = 0; q < F.doc["actors"].size(); q++) { const Json& a = F.doc["actors"][q]; if (a.str("id", "") == C.actors[i].id) { make = a.str("make", ""); name = a.str("name", ""); } } if (name.empty()) { name = make == "human" ? "人物" : make == "horse" ? "馬" : ""; if (!name.empty() && many[make] > 1) name += strf(" %d", ++nth[make]); }
            J += strf("%s{\"id\":%s,\"make\":%s,\"name\":%s}", i ? "," : "", str(C.actors[i].id).c_str(), str(make).c_str(), str(name).c_str()); }
    { auto ids = [](const std::map<u32, bool>& m) { std::string s; for (auto& k : m) s += strf("%s%u", s.empty() ? "" : ",", k.first); return "[" + s + "]"; }; J += strf("],\"uses\":{\"solid\":%s,\"cast\":%s,\"plant\":%d,\"hair\":%d,\"gloss\":%d,\"env\":%zu,\"lamps\":%zu,\"stars\":%d,\"fine\":%d,\"mats\":%zu", ids(gs).c_str(), ids(gc).c_str(), plant0 ? 1 : 0, C.hairs.empty() ? 0 : 1, gloss ? 1 : 0, S.more.env.size(), S.more.lamps.size(), G.sky.stars > 0 ? 1 : 0, S.fine ? 1 : 0, H.mats.size() / 24); }
    J += strf("},\"first\":%u,\"pieces\":[", P.first); for (size_t i = 0; i < P.pieces.size(); i++) { const LivePiece& q = P.pieces[i]; J += strf("%s[%u,%u,%u,\"%s\",%zu]", i ? "," : "", q.kind, q.index, q.level, pieceName(q.data).c_str(), q.data.size()); } J += "]}\n";
    // 和影片不一樣的地方：做場景的人要知道
    { int moves = 0, blinks = 0, held = 0; for (size_t i = 0; i < S.more.lamps.size(); i++) { const LiveLamp& l = S.more.lamps[i]; const bool m = !l.move.empty(); moves += m; blinks += !m && (!l.k.empty() || l.from > 0 || l.to < F.duration); if (!m) held += l.cosOut <= cosf(80 * DEG) ? 6 : 1; } auto note = [&](const std::string& s) { P.notes.push_back(s); }; for (auto& s : st.notes) note(s); { size_t n = 0; for (auto& i : S.items) n += i.xf.det() < 0; if (n) note(strf("%zu 樣東西的 scale 是負的（左右相反）：瀏覽器版不會反過來。請在 models 裡把零件做成相反的（mirror）", n)); }
      if (H.mats.size() / 24 > 680) note(strf("材質有 %zu 種，超過一般顯示卡一次放得下的 680 種：請把顏色一樣的合併", H.mats.size() / 24)); if (moves) note(strf("%d 盞會動的燈：照得到東西，但石頭、家具不會替它擋光，也沒有反彈光", moves)); if (blinks) note(strf("%d 盞會閃或只亮一段時間的燈：直接照到的地方會跟著變，反彈光固定是第 0 秒的樣子", blinks)); if (held > 24) note("燈很多：電腦上最多 24 面、手機上 12 面影子圖（四面八方的燈一盞用 6 面），排不進去的燈沒有影子"); if (gs.count(19) || gc.count(19)) note("水和厚玻璃：只折射一次、倒影取自畫面和幾個固定位置，比影片簡單"); if (gloss && !C.parts.empty()) note("鏡面、水裡的人物倒影只在人物也在畫面裡的時候看得到"); }
    say(strf("打包好了：%.1f 秒", nowSec() - t0)); return true;
}

}  // namespace i2m
