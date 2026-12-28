// img2movie：命令列工具。不帶參數會印出說明。
#include <unistd.h>

#include "../engine/core/os.h"
#include "../engine/live/flush.h"
#include "../engine/scene/export.h"
#include "../engine/scene/moves.h"
#include "cli.h"
using namespace i2m;

std::vector<f32> i2m::nums(const std::string& s) { std::vector<f32> r; const char* p = s.c_str(); while (*p) { char* e; f32 v = strtof(p, &e); if (e == p) { p++; continue; } r.push_back(v); p = e; } return r; }
int i2m::report(Film& f) {
    for (auto& e : f.ctx.errors) LOG("✗ %s", e.c_str());
    for (auto& e : f.warnings) LOG("· %s", e.c_str());
    return f.ctx.errors.empty() ? 0 : 1;
}
bool i2m::save(const std::string& path, const Image& im) { if (writeImage(path, im)) return true; LOG("✗ 寫不了 %s", path.c_str()); return false; }
std::string i2m::selfPath() { std::string s = exePath(); return s.empty() ? "img2movie" : s; }
bool i2m::useShots(Film& F, const std::string& file) {
    Json j; std::string err; if (!Json::load(file, j, &err)) { LOG("%s", err.c_str()); return false; }
    std::vector<Shot> s; const Json& list = j.isObj() ? j["shots"] : j; if (!F.parseShots(list, s, file) || s.empty()) { LOG("%s 裡沒有可以用的鏡頭", file.c_str()); report(F); return false; }
    F.shots = s; return true;
}
bool i2m::openFilm(const Args& a, Film& F) {
    for (auto& o : a.opt) if (o.first == "set") { size_t e = o.second.find('='); if (e != std::string::npos) F.overrides.push_back({o.second.substr(0, e), o.second.substr(e + 1)}); }
    if (a.has("actors")) { std::string v = a.str("actors") + ","; for (size_t i = 0, e; (e = v.find(',', i)) != std::string::npos; i = e + 1) if (e > i) F.only.push_back(v.substr(i, e - i)); if (F.only.empty()) F.only.push_back("none"); }      // --actors horse,reins 或 none
    F.world.useCache = !a.has("fresh"); bool ok = F.load(a.pos[0]); report(F);
    return ok && (!a.has("shots") || useShots(F, a.str("shots")));
}
// 參考圖和算出來的圖：分成 4×3 格比平均亮度與顏色（線性），給人或 agent 調光用
// 參考圖透明（去背）的地方不算
static void compareStats(const Image& a, const Image& b, const std::vector<f32>& pick) {
    const int X = 4, Y = 3; LOG("圖的上半是參考、下半是現在。亮度與顏色（｜的左邊是參考、右邊是現在；倍率＝參考／現在）"); f64 ta = 0, tb = 0; int cells = 0; auto lum = [](const f64* s) { return 0.2126 * s[0] + 0.7152 * s[1] + 0.0722 * s[2]; };
    for (int y = 0; y < Y; y++) for (int x = 0; x < X; x++) {
        f64 s[2][3] = {{0, 0, 0}, {0, 0, 0}}; int n = 0, all = 0; for (int v = a.h * y / Y; v < a.h * (y + 1) / Y; v += 3) for (int u = a.w * x / X; u < a.w * (x + 1) / X; u += 3) { all++; if (a.alpha(u, v) < 128) continue; const Vec3 p = a.lin(u, v), q = b.lin(u, v); for (int c = 0; c < 3; c++) s[0][c] += p[c], s[1][c] += q[c]; n++; }
        if (n * 8 < all) { LOG("  第 %d 列第 %d 欄  參考圖這裡是透明的", y + 1, x + 1); continue; } for (auto& k : s) for (f64& c : k) c /= n; const f64 l = lum(s[0]), m = lum(s[1]); ta += l; tb += m; cells++;
        LOG("  第 %d 列第 %d 欄  亮度 %.3f｜%.3f（×%.2f）  紅/綠 %.2f｜%.2f  藍/綠 %.2f｜%.2f", y + 1, x + 1, l, m, l / mmax(m, 1e-4), s[0][0] / mmax(s[0][1], 1e-4), s[1][0] / mmax(s[1][1], 1e-4), s[0][2] / mmax(s[0][1], 1e-4), s[1][2] / mmax(s[1][1], 1e-4));
    }
    if (cells) LOG("  整張  %.3f｜%.3f（×%.2f）", ta / cells, tb / cells, ta / mmax(tb, 1e-4));
    for (size_t k = 0; k + 1 < pick.size(); k += 2) {                         // 指定的點：同一個位置兩張圖各是什麼顏色（周圍 5×5 平均）
        f32 u = pick[k], v = pick[k + 1]; if (u <= 1 && v <= 1) { u *= (f32)a.w; v *= (f32)a.h; } Vec3 c[2]; for (int n = 0; n < 25; n++) { const int px = mclamp((int)u + n % 5 - 2, 0, a.w - 1), py = mclamp((int)v + n / 5 - 2, 0, a.h - 1); c[0] += a.lin(px, py) / 25; c[1] += b.lin(px, py) / 25; }
        const f64 p[3] = {c[0].x, c[0].y, c[0].z}, q[3] = {c[1].x, c[1].y, c[1].z}; auto hex = [](Vec3 l) { auto e = [](f32 w) { return (int)lroundf(msat(linToSrgb(w)) * 255); }; return strf("#%02x%02x%02x", e(l.x), e(l.y), e(l.z)); }; LOG("  (%.0f, %.0f)  %s｜%s（亮度 ×%.2f）%s", u, v, hex(c[0]).c_str(), hex(c[1]).c_str(), lum(p) / mmax(lum(q), 1e-4), a.alpha((int)u, (int)v) < 128 ? "　參考圖這裡是透明的" : "");
    }
}
// 世界座標 w 是什麼東西：範圍包得住它的物件裡，頂點離它最近的那個
static std::string whatIs(Film& F, Vec3 w, f32 t) {
    std::map<const Model*, std::string> names; for (auto& m : F.models) names[m.second.get()] = m.first;
    struct Hit { f32 d; std::string s; }; std::vector<Hit> hits;
    for (auto& it : F.items) {
        auto test = [&](const Mesh& m, const Mat34& xf) {
            if (m.idx.empty()) return; f32 sc = len(xf.col(1)); Vec3 q = inverse(xf).pt(w); Box3 b = m.bounds(); f32 e = 0.06f / mmax(sc, 1e-3f);
            if (q.x < b.lo.x - e || q.y < b.lo.y - e || q.z < b.lo.z - e || q.x > b.hi.x + e || q.y > b.hi.y + e || q.z > b.hi.z + e) return;
            f32 d = 1e9f; for (auto& p : m.p) d = mmin(d, len2(p - q)); hits.push_back({sqrtf(d) * sc, it.id.empty() ? names[it.model] : it.id + (names[it.model].empty() || names[it.model] == it.id ? "" : "（模型 " + names[it.model] + "）")});
        };
        test(it.model->mesh, it.xf); for (auto& p : it.model->parts) test(p.mesh, it.xf * mtrs(p.pivot));
    }
    F.evalActors(t);
    for (auto& a : F.actors) { auto rs = a->rigids(); for (size_t k = 0; k < rs.size(); k++) { Film::Item it; it.model = rs[k].model; it.id = "角色 " + a->id; for (int e = -1; e < (int)it.model->parts.size(); e++) { const Mesh& m = e < 0 ? it.model->mesh : it.model->parts[(size_t)e].mesh; if (m.idx.empty()) continue; Mat34 xf = a->rigid((int)k) * mtrs(e < 0 ? Vec3() : it.model->parts[(size_t)e].pivot); Vec3 q = inverse(xf).pt(w); f32 sc = len(xf.col(1)), d = 1e9f; for (auto& p : m.p) d = mmin(d, len2(p - q)); if (sqrtf(d) * sc < 0.5f) hits.push_back({sqrtf(d) * sc, it.id}); } } }
    // 會變形的角色：這一刻離他身上最近的點有多遠，那裡是皮膚還是衣服
    for (auto& a : F.actors) { auto ps = a->parts(); for (size_t k = 0; k < ps.size(); k++) { const Mesh* m = ps[k].rest; if (!m || ps[k].hair || m->idx.empty()) continue; std::vector<Vec3> P(m->p.size()); std::vector<Renderer::DynMap::A> A(P.size()); a->write((int)k, {P.data(), A.data()}); f32 d = 1e9f; size_t at = 0; for (size_t i = 0; i < P.size(); i++) if (const f32 l = len2(P[i] - w); l < d) d = l, at = i; if (d > 0.09f) continue;
        const u32 s = m->aux.empty() ? 0 : m->aux[at] & 255, kd = s < a->mats.size() ? a->mats[s].kind : K_PLAIN; const char* n = kd == K_SKIN ? "的皮膚" : kd == K_CLOTH ? "的布" : kd == K_LEATHER ? "的皮革" : kd == K_EYE ? "的眼睛" : kd == K_HAIR || kd == K_COAT ? "的毛髮" : ""; hits.push_back({sqrtf(d), "角色 " + a->id + n}); } }
    std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.d < y.d; });
    std::string s; for (size_t i = 0, n = 0; i < hits.size() && n < 3; i++) { if (s.find(hits[i].s) != std::string::npos) continue; s += (n++ ? "；" : "") + hits[i].s + strf("（%.0f 公分）", hits[i].d * 100); }
    return s.empty() ? "地面，或附近沒有東西" : s;
}
static int cmdLook(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie look 影片.json [--t 秒] [--size 1280x720] [--spp 64] [--cam x,y,z,看x,看y,看z,視角（可以寫好幾次）] [--on 角色.點 --dist 公尺 --turn 度] [--sheet 好幾張拼成一張] [--out 檔案]"); return 2; }
    Film F; if (a.has("quick")) { auto q = nums(a.str("t", "0")); f32 lo = 1e9f, hi = 0; for (f32 v : q) { lo = mmin(lo, v); hi = mmax(hi, v); } F.world.simFrom = lo - 0.05f; F.world.simTo = hi + 0.1f; }      // 只模擬要看的那一段
    if (!openFilm(a, F)) return 1;
    Renderer R; std::string err; if (!R.init(&err)) { LOG("%s", err.c_str()); return 1; }
    Stage S; if (!S.attach(R, F, &err)) { LOG("%s", err.c_str()); return 1; }
    RenderJob j; auto sz = nums(a.str("size", strf("%d %d", F.width * 2 / 3, F.height * 2 / 3))); j.w = (int)sz[0] & ~1; j.h = sz.size() > 1 ? (int)sz[1] & ~1 : j.w * 9 / 16; j.spp = (int)a.num("spp", 64); j.slices = (int)a.num("slices", 1); j.debug = (int)a.num("debug", 0); j.batch = (int)a.num("batch", 4);
    if (a.has("exposure")) { GradeDesc g = F.grade; g.exposure = a.num("exposure", g.exposure); R.setGrade(g); }
    auto ts = nums(a.str("t", "0")); const std::string on = a.str("on"); Image im; std::string out = a.str("out", "out/look.png"); std::vector<Image> all;
    std::vector<std::vector<f32>> cams; for (auto& o : a.opt) if (o.first == "cam") { cams.push_back(nums(o.second)); if (cams.back().size() < 6) { LOG("--cam 要寫 x,y,z,看x,看y,看z[,視角]"); return 2; } } if (cams.empty()) cams.push_back({}); const size_t nc = cams.size();      // --cam 可以寫好幾次：同一個時刻從好幾個地方看
    for (size_t e = 0; e < ts.size() * nc; e++) {
        const size_t i = e / nc; const std::vector<f32>& cv = cams[e % nc];
        Camera c; if (cv.size() >= 6) { c.pos = {cv[0], cv[1], cv[2]}; c.q = qlook(Vec3(cv[3], cv[4], cv[5]) - c.pos); c.fovy = cv.size() > 6 ? cv[6] : 40; }
        // --on 女人.hand.R：鏡頭對準身上的點。turn 是從那個角色的正面往旁邊繞幾度（正的＝繞到他的左手邊），dist 幾公尺外，pitch 往上抬幾度
        if (!on.empty()) { Vec3 p; if (!F.point(Json(on), ts[i], &p)) { LOG("✗ --on：沒有「%s」這個點；寫成 角色.點，例如 女人.hand.R、女人.face", on.c_str()); return 1; } const f32 u = a.num("turn", 0) * DEG, e = a.num("pitch", 5) * DEG; const Vec3 d = F.actorRoot(on.substr(0, on.find('.')), ts[i]).dir(Vec3(-sinf(u) * cosf(e), sinf(e), -cosf(u) * cosf(e))); c.pos = p + d * a.num("dist", 1); c.q = qlook(-d); c.fovy = a.num("fov", 30); }
        f64 t0 = nowSec(); renderFrame(S, ts[i], j, im, cv.size() >= 6 || !on.empty() ? &c : nullptr);
        // --pick "x,y x,y"：畫面上這幾點在世界的哪裡、是什麼（0–1 的比例，或像素）
        if (a.has("pick")) { auto pk = nums(a.str("pick")); for (size_t k = 0; k + 1 < pk.size(); k += 2) { f32 u = pk[k], v = pk[k + 1]; if (u > 1 || v > 1) { u /= j.w; v /= j.h; } Vec3 w; f32 z = 0; if (R.pick((int)(u * j.w), (int)(v * j.h), &w, &z)) LOG("  (%.3f, %.3f) → [%.2f, %.2f, %.2f]，離鏡頭 %.2f 公尺：%s", u, v, w.x, w.y, w.z, z, whatIs(F, w, ts[i]).c_str()); else LOG("  (%.3f, %.3f) → 天空", u, v); } }
        if (a.has("compare") && !F.refImage.empty()) {                       // 和參考圖並排（上：參考、下：算出來的）
            Image ref; if (loadImage(joinPath(F.dir, F.refImage), ref, &err)) { Image q = resize(ref, j.w, j.h), sh(j.w, j.h * 2); compareStats(q, im, nums(a.str("pick"))); blit(sh, q, 0, 0); blit(sh, im, 0, j.h); im = sh; } else LOG("%s", err.c_str());
        }
        if (a.has("sheet")) { all.push_back(im); LOG("第 %zu 張：t=%.2f%s", all.size(), ts[i], nc > 1 ? strf("、第 %zu 個機位", e % nc + 1).c_str() : ""); continue; }      // --sheet：拼成一張，由左到右、由上到下
        std::string o = out; { size_t d = o.rfind('.'); o = o.substr(0, d) + (ts.size() > 1 ? strf("_%05.2f", ts[i]) : "") + (nc > 1 ? strf("_cam%zu", e % nc + 1) : "") + o.substr(d); }
        if (!save(o, im)) return 1;
        LOG("t=%.2f → %s（%d×%d、%d 次取樣、%.0f ms；每批 %d 次 %.1f ms）", ts[i], o.c_str(), im.w, im.h, j.spp, (nowSec() - t0) * 1e3, j.batch, R.stats.msTrace);
    }
    if (!all.empty()) { const int n = (int)all.size(), w = all[0].w, h = all[0].h, cols = nc > 1 && ts.size() > 1 ? (int)nc : [&] { int b = 1; f32 best = 1e9f; for (int c = 1; c <= n; c++) { const int r = (n + c - 1) / c; const f32 e = fabsf(logf((f32)(c * w) / (f32)(r * h) / 1.6f)) + (f32)(c * r - n) / (f32)n; if (e < best) best = e, b = c; } return b; }(), rows = (n + cols - 1) / cols; Image sh(cols * w, rows * h); for (int k = 0; k < n; k++) blit(sh, all[(size_t)k], k % cols * w, k / cols * h); if (!save(out, sh)) return 1; LOG("→ %s（%d 張、一排 %d 張，%d×%d）", out.c_str(), n, cols, sh.w, sh.h); }
    LOG("顯存用了 %.2f GB", R.vk.allocated / 1e9);
    return 0;
}
// 單看一個模型：四個方向拼成一張
static int cmdModel(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie model '{\"make\":\"rock\"}' 或 影片.json 模型名 [--views 4] [--out 檔案] [--turn 度]"); return 2; }
    GenCtx c; c.materials = stdMaterials(); Model m; Json doc, def; std::string err;
    if (a.pos[0][0] == '{') { def = Json::parse(a.pos[0], &err); if (!err.empty()) { LOG("%s", err.c_str()); return 1; } }
    else { if (!Json::load(a.pos[0], doc, &err)) { LOG("%s", err.c_str()); return 1; } for (auto& k : doc["materials"].k) { const Json& q = doc["materials"][k]; std::string b = q.str("from", k); c.materials[k] = parseMaterial(q, c.materials.count(b) ? c.materials[b] : Material()); } if (a.pos.size() < 2) { LOG("要寫模型名"); return 1; } def = doc["models"][a.pos[1]]; c.dir = dirOf(a.pos[0]); }
    f64 t0 = nowSec(); generate(c, def, m, "model"); for (auto& e : c.errors) LOG("✗ %s", e.c_str());
    if (m.mesh.idx.empty() && m.parts.empty()) return 1;
    Box3 b = m.mesh.idx.empty() ? Box3() : m.mesh.bounds(); size_t nt = m.mesh.tris(); for (auto& p : m.parts) if (!p.mesh.idx.empty()) { Box3 q = p.mesh.bounds(); b.add(q.lo + p.pivot); b.add(q.hi + p.pivot); nt += p.mesh.tris(); }
    LOG("%.3f M 三角形、%zu 塊，%.2f 秒；範圍 (%.2f %.2f %.2f)–(%.2f %.2f %.2f)", nt / 1e6, m.parts.size() + 1, nowSec() - t0, b.lo.x, b.lo.y, b.lo.z, b.hi.x, b.hi.y, b.hi.z);
    Renderer R; if (!R.init(&err)) { LOG("%s", err.c_str()); return 1; }
    std::vector<Material> mats = m.mats; Material fl; fl.base = Vec3(0.22f); fl.rough = 0.9f; mats.push_back(fl); R.setMaterials(mats);
    std::vector<RInst> in; auto add = [&](const Mesh& q, Vec3 at, u32 mb) { if (q.idx.empty()) return; RInst r; r.mesh = R.addMesh(q); r.xf = r.prev = mtrs(at); r.matBase = mb; in.push_back(r); };
    add(m.mesh, Vec3(), 0); for (auto& p : m.parts) add(p.mesh, p.pivot, 0); if (!a.has("nofloor")) add(mkGrid(60, 60, 2, 2), Vec3(0, b.lo.y, 0), (u32)m.mats.size()); R.buildStatic();
    SkyDesc sd; sd.azimuth = a.num("sun", 130); sd.elevation = a.num("elevation", 42); sd.skyPower = a.num("sky", sd.skyPower); sd.sunPower = a.num("sunpower", sd.sunPower); SkyMap sm; bakeSky(sd, sm); R.setSky(sm); GradeDesc g; g.exposure = a.num("exposure", 0.17f); g.vignette = 0; g.grain = 0; R.setGrade(g);
    auto tn = nums(a.str("turns")); int n = tn.empty() ? (int)a.num("views", 4) : (int)tn.size(), sz = (int)a.num("px", 720), cols = n <= 3 ? n : (n + 1) / 2, rows = (n + cols - 1) / cols; Image sheet(cols * sz, rows * sz), im; R.resize(sz, sz); RenderOpt o; o.debug = (int)a.num("debug", 0); int spp = (int)a.num("spp", 48);
    auto fc = nums(a.str("focus")); Vec3 ct = b.center(); f32 rad = len(b.size()) * 0.5f; if (fc.size() >= 4) { ct = {fc[0], fc[1], fc[2]}; rad = fc[3]; }
    for (int i = 0; i < n; i++) {
        f32 an = (tn.empty() ? a.num("turn", 25) + i * 360.0f / n : tn[(size_t)i]) * DEG, el = a.num("pitch", 14) * DEG; Camera cm; cm.fovy = 28; Vec3 d(sinf(an) * cosf(el), sinf(el), cosf(an) * cosf(el)); cm.pos = ct + d * (rad / sinf(cm.fovy * DEG * 0.5f) * 1.02f); cm.q = qlook(-d); R.setCamera(cm); R.frameScene(in); for (int s = 0; s < spp; s += 8) R.trace(s, 8, s == 0, o); R.finish(spp, o, sz, sz); R.readback(im); blit(sheet, im, (i % cols) * sz, (i / cols) * sz);
    }
    std::string out = a.str("out", "out/model.png"); if (!save(out, sheet)) return 1; LOG("→ %s", out.c_str());
    return 0;
}
// 整個場景寫成 .glb：在 Blender 裡看、量尺寸、調攝影機（調好再匯出，影片檔的鏡頭寫 "glb": "檔案.glb" 就能用）
static int cmdExportGlb(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie export-glb 影片.json [--t 秒] [--out 檔案.glb] [--still 不要動畫] [--keep 0.3 減面] [--only id,id] [--skip id,id] [--no-hair]"); return 2; }
    Film F; F.path = a.pos[0]; f32 t = a.num("t", 0); if (!a.has("full")) { F.world.simFrom = mmax(0.0f, t - 0.6f); F.world.simTo = t + 0.1f; } if (!F.load(a.pos[0])) return report(F); if (a.has("full") == false && t <= 0) t = 0;
    GlbExport o; o.t = t; o.anim = !a.has("still"); o.hair = !a.has("no-hair"); o.keep = mclamp(a.num("keep", 1), 0.005f, 1.0f); auto list = [](const std::string& s) { std::vector<std::string> v; for (size_t i = 0; i < s.size();) { size_t e = mmin(s.find(',', i), s.size()); if (e > i) v.push_back(s.substr(i, e - i)); i = e + 1; } return v; }; o.only = list(a.str("only")); o.skip = list(a.str("skip"));
    std::string out = a.str("out", "out/scene.glb"), err, sum; if (!exportGlb(F, out, o, &err, &sum)) { LOG("%s", err.c_str()); return 1; } LOG("→ %s（%s）", out.c_str(), sum.c_str()); return 0;
}
static int cmdCheck(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie check 影片.json [--motion 一格一格量每個人的動作：跳一下、打滑、懸空、穿過去] [--at \"2 4.5\" 第幾秒每個角色在哪裡] [--full 連布料模擬一起跑]"); return 2; }
    gVerbose = true; Film F; if (!a.has("full")) { F.world.simFrom = 0; F.world.simTo = 0.1f; }      /* 只檢查，不跑整段模擬 */
    F.load(a.pos[0]); int r = report(F);
    if (!r) for (auto& x : flushSay(flushFaces(F))) LOG("· %s", x.c_str());
    if (!r) for (f32 t : nums(a.str("at"))) { LOG("第 %.2f 秒：", t); for (auto& x : whereAt(F, t)) LOG("  %s", x.c_str()); }
    if (!r && a.has("motion")) { int n = 0; for (auto& x : walksOf(F)) LOG("  %s", x.c_str()); auto v = checkMoves(F, &n); for (auto& x : v) LOG("· %s", x.c_str()); LOG("動作：量了 %d 個人、%.0f 秒，%s", n, F.duration, v.empty() ? "沒有量到毛病" : strf("%zu 個地方要看", v.size()).c_str()); }
    LOG(r ? "有錯" : "可以拍"); return r;
}
struct Cmd { const char* name; int (*fn)(const Args&); const char* opts; const char* help; };      // opts：認得的選項；後面有 ! 的不收值
static const Cmd CMDS[] = {
    {"new", cmdNew, "ref title", "新影片：new 資料夾 [--ref 參考圖]"},
    {"camera", cmdCamera, "tall square rect ground horizon fov height out", "從參考圖反推鏡頭：camera 圖 --tall \"x,腳底y,頂端y,公尺; …\""},
    {"palette", cmdPalette, "at count grid", "從參考圖取色：palette 圖 [--at \"x,y …\"]"},
    {"list", cmdList, "", "列出能用的東西：list [make|actors|faces|expressions|materials|motion|fonts]"},
    {"check", cmdCheck, "full! motion! at", "檢查影片檔，不算圖：check 影片.json [--motion] [--at 秒]"},
    {"model", cmdModel, "views px spp out focus turns turn pitch sun sunpower sky elevation exposure nofloor! size slices", "單獨看一個模型：model 影片.json 名稱"},
    {"person", cmdPerson, "show expression ref box part marks turn pitch px spp out bare!", "做人的工作台：person 影片.json 角色 [--show body,face,mood,basic,faces] [--ref 參考圖]"},
    {"face", cmdFace, "out up turn marks px plain! hair asym steps sex age name zh sheet size lines tall most fresh! hue", "照著臉模（.glb、.obj）調整人臉：face fit 臉模.glb --out faces/阿明.face、face measure 臉模.glb"},
    {"look", cmdLook, "t size spp slices shutter cam sheet! on turn dist pitch fov compare! exposure debug batch quick! actors fresh! set shots pick out", "算一格來看：look 影片.json --t 秒 [--on 角色.hand.R --dist 0.6 --turn 30] [--compare] [--pick \"x,y\"]"},
    {"play", cmdPlay, "port tailnet! allow host t live full-spp out-dir web set fresh! shots quick!", "開互動播放器（瀏覽器）：play 影片.json"},
    {"render", cmdRender, "out from to size fps spp slices shutter shots crf audio fresh! progress! batch set quick!", "輸出影片：render 影片.json --out 檔案.mp4"},
    {"pack", cmdPack, "out detail quick! no-people! fresh!", "做成可以走進去的網頁版：pack 影片.json"},
    {"walk", cmdWalk, "dir port host tailnet! allow", "在本機打開網頁版，存鏡頭：walk 影片.json"},
    {"export", cmdExport, "out dir about title id cover no-cover! spp", "送出去：export scene 影片.json（一個場景一個檔）、export site（自己架的網站）、export nomen（Nomen Land 的房間）"},
    {"motion", cmdMotion, "prompt seconds seed steps cpu! force!", "用 kimodo.cpp 做一段人的動作：motion 資料夾 名稱 --prompt \"…\""},
    {"export-glb", cmdExportGlb, "t out still! keep only skip no-hair! full!", "把場景匯出給 Blender：export-glb 影片.json"},
};
static bool goodOpts(const Cmd& c, const Args& a) {
    std::string all = c.opts; all.erase(std::remove(all.begin(), all.end(), '!'), all.end()); bool ok = true;
    for (auto& o : a.opt) { if (o.first == "help" || (" " + all + " ").find(" " + o.first + " ") != std::string::npos) continue; LOG("%s 沒有 --%s 這個選項。可以用：%s", c.name, o.first.c_str(), all.empty() ? "（沒有選項）" : all.c_str()); ok = false; } return ok;
}
int main(int argc, char** argv) {
    const std::string cmd = argc > 1 ? argv[1] : ""; std::vector<std::string> v; for (int i = 2; i < argc; i++) v.push_back(argv[i]);
    try {
        for (auto& c : CMDS) if (cmd == c.name) { Args a = readArgs(v, c.opts); if (!goodOpts(c, a)) return 2; if (c.fn == cmdCheck || c.fn == cmdList || c.fn == cmdPalette || c.fn == cmdCamera) gLog = stdout;      /* 這幾個印出來的就是結果：可以接 grep、存成檔案 */ if (a.has("help") && c.fn != cmdExport) a.pos.clear(); return c.fn(a); }
    } catch (std::exception& e) { LOG("失敗：%s", e.what()); return 1; }
    if (!cmd.empty() && cmd != "help" && cmd != "--help" && cmd != "-h") LOG("沒有「%s」這個指令", cmd.c_str());
    LOG("img2movie 指令 …（指令 --help 看用法；-v 多印一點）"); for (auto& c : CMDS) LOG("  %-11s %s", c.name, c.help);
    if (cmd.empty() || cmd == "help" || cmd == "--help" || cmd == "-h") return 0;
    return 2;
}
