// 測試：img2movie-tests [只跑名字含這個字的]。沒有框架，失敗會印出是哪一行。
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include <atomic>
#include <filesystem>
#include <map>

#include "../engine/gen/face.h"
#include "../engine/anim/rig.h"
#include "../engine/core/image.h"
#include "../engine/gen/human.h"
#include "../engine/geo/sdf.h"
#include "../engine/net/http.h"
#include "../engine/scene/export.h"
#include "../engine/scene/moves.h"
#include "../cli/cli.h"
#include "test.h"

static std::string gFilm = "films/ruins/film.json";

static std::string ex(const std::string& n) { return joinPath(I2M_ROOT, "examples/" + n + "/film.json"); }

TEST(json1, "json 註解、結尾逗號、往返") {
    Json j = J("{ // 註解\n \"a\": [1, 2.5, -3e2,], \"中文\": \"x\\n\\u4e2d\", }"); CHECK(j["a"].size() == 3 && j["a"][2].f() == -300); CHECK(j["中文"].str() == "x\n中"); Json k = J(j.dump().c_str()); CHECK(k.dump() == j.dump());
    CHECK(J("[-0.5, .5, 1e3, 4000000000]")[3].i() == (int)4000000000u); for (const char* bad : {"{\"a\":}", "[1,2", "{\"a\" 1}", "", "[1] x", "[NaN]", "[-Infinity]", "[1e39]", "[0x10]", "[-]"}) { std::string e; Json::parse(bad, &e); CHECK(!e.empty(), "「%s」應該要報錯", bad); }
}
TEST(pool, "執行緒池 每個編號剛好一次") {
    for (size_t n : {0u, 1u, 7u, 1000u, 100003u}) { std::vector<std::atomic<int>> c(n); parallelFor(n, [&](size_t i) { c[i]++; }, 3); size_t bad = 0; for (auto& x : c) bad += x != 1; CHECK(bad == 0, "n=%zu 有 %zu 個不對", n, bad); }
    std::atomic<int> k{0}; parallelFor(40, [&](size_t) { parallelFor(50, [&](size_t) { k++; }); }); CHECK(k == 2000, "巢狀只跑了 %d", (int)k);
}
TEST(args, "指令的參數：不收值的選項不會吃掉後面的檔名和 -v") {
    const char* opts = "detail quick! turn"; auto q = [&](std::vector<std::string> v) { gVerbose = false; Args a = readArgs(v, opts); std::string s; for (auto& p : a.pos) s += p + "|"; for (auto& o : a.opt) s += o.first + "=" + o.second + "|"; s += gVerbose ? "v" : ""; gVerbose = false; return s; };
    for (auto& c : std::vector<std::pair<std::vector<std::string>, std::string>>{{{"--quick", "a.json"}, "a.json|quick=|"}, {{"a.json", "--quick", "-v"}, "a.json|quick=|v"}, {{"a.json", "--detail", "-v"}, "a.json|detail=|v"}, {{"a.json", "--detail", "2", "--quick"}, "a.json|detail=2|quick=|"}, {{"--turn", "-30", "a.json"}, "a.json|turn=-30|"}, {{"--detail=3", "a.json"}, "a.json|detail=3|"}, {{"--help", "a.json"}, "a.json|help=|"}}) CHECK(q(c.first) == c.second, "%s（該是 %s）", q(c.first).c_str(), c.second.c_str());
}
TEST(img_clear, "圖檔 去背的 PNG：墊上白底，記得哪裡是透明的") {
    const std::string f = joinPath(tmpDir(), "clear.png"); if (system(("ffmpeg -v error -nostdin -y -f lavfi -i color=red:size=16x8,format=rgba,geq=r=200:g=0:b=0:a='if(lt(X\\,8)\\,0\\,255)' -frames:v 1 '" + f + "' 2>/dev/null").c_str()) != 0) { LOG("  （跳過：沒有 ffmpeg）"); return; }
    Image a; std::string e; CHECK(loadImage(f, a, &e), "%s", e.c_str()); if (a.w != 16) return; CHECK(a.alpha(2, 4) == 0 && a.alpha(12, 4) == 255, "%d %d", a.alpha(2, 4), a.alpha(12, 4)); CHECK(a.at(2, 4)[0] == 255 && a.at(2, 4)[1] == 255 && a.at(12, 4)[0] > 190 && a.at(12, 4)[1] < 8, "透明的地方 %d %d、紅的地方 %d %d", a.at(2, 4)[0], a.at(2, 4)[1], a.at(12, 4)[0], a.at(12, 4)[1]);
    const Image b = resize(a, 8, 4); CHECK(b.alpha(1, 2) == 0 && b.alpha(6, 2) == 255, "縮小以後忘了哪裡是透明的"); Image c(4, 4); CHECK(c.alpha(1, 1) == 255, "");
}
TEST(pose_flow, "動作 姿勢關鍵格寫 flow：經過那一格不會停下來；沒寫的和以前一樣") {
    auto walk = [&](const char* mid) { Film F; F.world.useCache = false; F.world.simTo = 0.1f; CHECK(F.open(J(strf(R"({"duration":3,"models":{},"actors":[{"id":"人","make":"human","at":[0,0],"pose":[{"t":0,"base":"stand"},{"t":1,"base":"stand","move":[0,0.3,0.5]%s},{"t":2,"base":"stand","move":[0,0.6,1.0]}]}]})", mid).c_str()), I2M_ROOT), "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "開不起來"); CHECK(F.warnings.empty(), "%s", F.warnings.size() ? F.warnings[0].c_str() : "");
        std::vector<Vec3> p; for (f32 t : {0.0f, 0.9f, 1.0f, 1.1f, 2.0f}) { F.evalActors(t); Vec3 q; F.point(Json("人.Hips"), t, &q); p.push_back(q); } return p; };
    const auto a = walk(""), b = walk(",\"flow\":true"); const f32 va = len(a[3] - a[1]) / 0.2f, vb = len(b[3] - b[1]) / 0.2f; CHECK(va < 0.25f, "沒寫 flow 的那一格應該幾乎停下來：每秒 %.2f 公尺", va); CHECK(vb > 0.45f && vb < 0.75f, "寫了 flow 還是停了，或走太快：每秒 %.2f 公尺（平均 0.58）", vb);
    for (size_t i : {0, 2, 4}) CHECK(len(a[i] - b[i]) < 0.004f, "第 %zu 點的位置變了 %.1f 公分", i, len(a[i] - b[i]) * 100);
}
TEST(img, "圖檔 PNG 往返") {
    Image a(37, 23); Rng r(5); for (auto& p : a.px) p = (u8)(r.f() * 255); std::string f = joinPath(tmpDir(), "a.png"); CHECK(writeImage(f, a)); Image b; std::string e; CHECK(loadImage(f, b, &e), "%s", e.c_str()); CHECK(b.w == 37 && b.h == 23 && b.px == a.px); CHECK(!loadImage("/沒有.png", b, &e));
}
TEST(trim, "快取 只刪舊的、只刪到上限") {
    std::string d = joinPath(tmpDir(), "c"); makeDirs(d); std::string z(1000, 'x'); for (int i = 0; i < 6; i++) { std::string f = joinPath(d, strf("%d.mdl", i)); writeFile(f, z); struct utimbuf u; u.actime = u.modtime = time(nullptr) - 100000 + i * 1000; utime(f.c_str(), &u); } writeFile(joinPath(d, "keep.json"), z); writeFile(joinPath(d, "new.mdl"), z);
    trimCache(d, {".mdl"}, 3000); CHECK(fileExists(joinPath(d, "keep.json")) && fileExists(joinPath(d, "new.mdl"))); CHECK(!fileExists(joinPath(d, "0.mdl")) && !fileExists(joinPath(d, "3.mdl"))); CHECK(fileExists(joinPath(d, "5.mdl")));
}
TEST(simp, "減面 球還是球") {
    Mesh m = meshSdf([](Vec3 p) { return len(p) - 0.5f; }, Box3{Vec3(-0.7f), Vec3(0.7f)}, [] { SdfOpt o; o.h = 0.03f; return o; }()); size_t n = m.tris(); simplify(m, n / 5, 1e9f); CHECK(m.tris() <= n / 5 + 8 && m.tris() > n / 10, "%zu → %zu", n, m.tris()); f32 e = 0; for (auto& p : m.p) e = mmax(e, fabsf(len(p) - 0.5f)); CHECK(e < 0.01f, "最大差 %.4f", e);
}
// 範例 讀得進來、沒有多餘欄位：一支片一個測試，才能同時跑（衣服和頭髮的模擬很花時間）
static void example(const char* n) { Film F; F.world.simTo = 0.1f; const bool ok = F.load(ex(n)); CHECK(ok, "%s：%s", n, F.ctx.errors.empty() ? "?" : F.ctx.errors[0].c_str()); CHECK(F.warnings.empty(), "%s", n); for (auto& w : F.warnings) LOG("      %s：%s", n, w.c_str()); if (ok) for (auto& m : checkMoves(F)) CHECK(false, "%s：%s", n, m.c_str()); }      // 動作也量一遍（和 check --motion 一樣）：引擎擺人的規則一改，會先在這裡看到
TEST(ex_objects, "範例 objects 讀得進來") { example("objects"); }
TEST(ex_night, "範例 night 讀得進來") { example("night"); }
TEST(ex_water_glass, "範例 water-glass 讀得進來") { example("water-glass"); }
TEST(ex_vehicles, "範例 vehicles 讀得進來") { example("vehicles"); }
TEST(ex_people, "範例 people 讀得進來") { example("people"); }
TEST(ex_motion_props, "範例 motion-props 讀得進來") { example("motion-props"); }
TEST(ex_blender, "範例 blender 讀得進來") { example("blender"); }
TEST(ex_parts, "範例 parts 讀得進來") { example("parts"); }
TEST(ex_styles, "範例 styles 讀得進來") { example("styles"); }
TEST(ex_outfits, "範例 outfits 讀得進來") { example("outfits"); }
TEST(ex_motions, "範例 motions 讀得進來") { example("motions"); }
TEST(ex_street, "範例 street 讀得進來") { example("street"); }
TEST(ex_cinema, "範例 cinema 讀得進來") { example("cinema"); }
TEST(ex_runner, "範例 runner 讀得進來") { example("runner"); }
TEST(ex_signs, "範例 signs 讀得進來") { example("signs"); }
TEST(ex_restaurant, "範例 films/restaurant 讀得進來") { example("../films/restaurant"); }
TEST(ex_all, "範例 資料夾裡的每一支都有測試") {
    for (auto& e : std::filesystem::directory_iterator(joinPath(I2M_ROOT, "examples"))) { if (!std::filesystem::exists(e.path() / "film.json")) continue; const std::string n = "範例 " + e.path().filename().string() + " 讀得進來"; bool has = false; for (auto& t : all()) has |= n == t.name; CHECK(has, "%s", n.c_str()); }
}
TEST(errors, "錯誤 寫錯的檔案要講得出哪裡") {
    std::string f = joinPath(tmpDir(), "bad.json"); auto err = [&](const std::string& body) { writeFile(f, body); Film F; bool ok = F.load(f); std::string a; for (auto& e : F.ctx.errors) a += e + "\n"; for (auto& e : F.warnings) a += e + "\n"; CHECK(!ok || !F.warnings.empty(), "應該要有錯：%s", body.c_str()); return a; };
    const std::string sh = "\"duration\":1,\"shots\":[{\"from\":0,\"to\":1,\"at\":[0,1,5],\"look\":[0,1,0]}]"; CHECK(err("{" + sh + ",\"actors\":[{\"id\":\"a\",\"make\":\"dragon\"}]}").find("dragon") != std::string::npos); CHECK(err("{" + sh + ",\"models\":{\"m\":{\"make\":\"nope\"}},\"place\":[{\"model\":\"m\",\"at\":[0,0,0]}]}").find("nope") != std::string::npos);
    CHECK(err("{" + sh + ",\"typo\":1}").find("typo") != std::string::npos); err("{\"duration\":1,\"shots\":[{\"from\":0,\"to\":1,\"look\":[0,1,0]}]}"); err("{" + sh + ",\"actors\":[{\"id\":\"p\",\"make\":\"prop\",\"glb\":\"沒有.glb\"}]}"); err("這不是 JSON");
    auto man = [&](const std::string& s) { return err("{" + sh + ",\"actors\":[{\"id\":\"a\",\"make\":\"human\",\"hairStyle\":\"none\"," + s + "}]}"); };      // 人物：拼錯、型別不對、數字離譜，都要講出是哪一格
    for (auto& q : std::vector<std::pair<std::string, std::string>>{{R"("wear":[{"kind":"shirt","colour":"#ff0000"}])", "wear[0].colour"}, {R"("wear":["jeans",{"kind":"dress","length":50}])", "wear[1].length"}, {R"("wear":["jeans",{"kind":"tshirt","color":"red"}])", "wear[1].color"}, {R"("wear":["jeans",{"kind":"tshrt"}])", "wear[1].kind"}, {R"("height":"170")", "height"}, {R"("expression":{"smile":3})", "smile"}, {R"("body":{"legs":130})", "body.legs"}, {R"("body":{"weight":5})", "body.weight"}, {R"("beard":0.02,"beardStyle":"moustache")", "beardStyle"}, {R"("hands":["fist"])", "hands"}, {R"("hairSegs":60,"hairStyle":"bob")", "hairSegs"}, {R"("dress":true,"clothDetail":0)", "clothDetail"}, {R"("pose":[])", "pose"}, {R"("pose":[{"t":1,"base":"stand"},{"t":0,"base":"sit"}])", "pose[1].t"}, {R"("gaze":[{"t":1,"at":[0,1,2]},{"t":0,"at":[0,1,3]}])", "gaze[1].t"}, {R"("gaze":"沒有這個人")", "沒有這個人"}, {R"("on":"a")", "繞了一圈"}, {R"("wear":["jeans",{"kind":"shirt","buttons":100000}])", "wear[1].buttons"}, {R"("wear":["jeans","sneakers",{"kind":"shirt","belt":true}])", "wear[2].belt"}, {R"("wear":[{"kind":"skirt","fit":"slim"}])", "wear[0].fit"}, {R"("expression":{"mouth":"你好"})", "「你」"}, {R"("edit":[{"part":"head","move":[0,1,0]}])", "edit[0].move"}, {R"("gaze":"a.尾巴")", "尾巴"}, {R"("hands":{"right":{"near":"b.head"}})", "hands.right.near"}, {R"("hands":{"right":{"at":[0,1.2,3]}})", "搆不到"}}) { const std::string a = man(q.first); CHECK(a.find(q.second) != std::string::npos, "%s：沒有講出 %s，只說了「%s」", q.first.c_str(), q.second.c_str(), a.c_str()); }
}
// 快取認的是「實際的動作」：檔案裡這個人一個字都沒改，但他看著的人換了位置，頭髮就要重算
TEST(cache2, "快取 看著的人移動了，頭髮要重算") {
    std::string f = joinPath(tmpDir(), "cache2.json"); auto hair = [&](f32 x, bool fresh) { std::vector<Vec3> v; writeFile(f, strf(R"({"duration":1,"shots":[{"from":0,"to":1,"at":[0,1,5],"look":[0,1,0]}],"actors":[{"id":"a","make":"human","seed":2,"at":[0,0],"hairGuides":40,"hairStrands":400,"gaze":"b","wear":["tshirt","jeans"]},{"id":"b","make":"human","seed":3,"at":[%g,-1.5],"hairStyle":"none","wear":["tshirt","jeans"]}]})", x));
        Film F; F.world.useCache = !fresh; if (!F.load(f)) { CHECK(false, "讀不了"); return v; } F.evalActors(0.8f); auto P = F.actors[0]->parts(); for (size_t p = 0; p < P.size(); p++) if (P[p].hair) { v.resize((size_t)P[p].hair->guides * P[p].hair->pts); std::vector<HairRootGpu> r(P[p].hair->guides); F.actors[0]->writeGuides((int)p, {v.data(), r.data()}); } return v; };
    auto far = [](const std::vector<Vec3>& a, const std::vector<Vec3>& b) { f32 d = a.size() == b.size() && !a.empty() ? 0 : 1e9f; for (size_t i = 0; i < a.size() && i < b.size(); i++) d = mmax(d, dist(a[i], b[i])); return d; };
    const auto A = hair(-1.6f, false), B = hair(1.6f, false), C = hair(1.6f, true), D = hair(-1.6f, false); CHECK(far(A, B) > 0.02f, "看的方向換了，頭髮卻只動了 %.1f mm", far(A, B) * 1000); CHECK(far(B, C) < 1e-5f, "快取和重算差 %.2f mm", far(B, C) * 1000); CHECK(far(A, D) < 1e-5f, "換回來差 %.2f mm", far(A, D) * 1000);
}
// 同一個時間不管從哪裡跳過來，答案都一模一樣（暫停、倒退、重播的根本）
TEST(order, "時間 任意順序取同一刻完全相同") {
    for (auto n : {"motion-props", "vehicles", "blender"}) {
        Film F; if (!F.load(ex(n))) { CHECK(false, "%s 讀不了", n); continue; }
        auto snap = [&](f32 t) { F.evalActors(t); std::string h; auto add = [&](const void* p, size_t k) { h.append((const char*)p, k); }; Camera c = F.camera(t); add(&c.pos, 12); add(&c.q, 16); for (auto& a : F.actors) { auto P = a->parts(); for (size_t p = 0; p < P.size(); p++) if (P[p].hair) { std::vector<Vec3> v((size_t)P[p].hair->guides * P[p].hair->pts); std::vector<HairRootGpu> r(P[p].hair->guides); a->writeGuides((int)p, {v.data(), r.data()}); add(v.data(), v.size() * 12); } else { std::vector<Vec3> v(P[p].verts); std::vector<Renderer::DynMap::A> q(v.size()); a->write((int)p, {v.data(), q.data()}); add(v.data(), v.size() * 12); } auto R = a->rigids(); for (size_t k = 0; k < R.size(); k++) { Mat34 m = a->rigid((int)k); add(&m, sizeof m); } } return h; };
        f32 D = F.duration; std::vector<f32> T = {0, D * 0.2f, D * 0.5f, D * 0.83f}; std::vector<std::string> A; for (f32 t : T) A.push_back(snap(t)); for (int i = 3; i >= 0; i--) CHECK(snap(T[(size_t)i]) == A[(size_t)i], "%s 倒著取 t=%.2f 不一樣", n, T[(size_t)i]); CHECK(A[0] != A[2], "%s 根本沒有在動", n); snap(T[3]); CHECK(snap(T[1]) == A[1], "%s 跳著取不一樣", n);
    }
}
TEST(glb1, "GLB Blender 做的動畫、骨架、攝影機") {
    Gltf g; std::string e; GenCtx c; CHECK(g.load(joinPath(I2M_ROOT, "examples/blender/demo.glb"), &e, true, &c), "%s", e.c_str()); CHECK(g.skin.size() == 1 && g.cam.size() == 1 && g.anim.size() >= 3, "骨架 %zu 攝影機 %zu 動畫 %zu", g.skin.size(), g.cam.size(), g.anim.size());
    int box = -1, ball = -1, cam = -1; for (size_t i = 0; i < g.node.size(); i++) { if (g.node[i].name == "箱子") box = (int)i; if (g.node[i].name == "紅球") ball = (int)i; if (g.node[i].cam >= 0) cam = (int)i; } CHECK(box >= 0 && ball >= 0 && cam >= 0); if (box < 0 || ball < 0 || cam < 0) return;
    std::vector<Mat34> W; g.pose(-1, 4, W); Vec3 b = W[(size_t)box].col(3), k = W[(size_t)cam].col(3); CHECK(dist(b, Vec3(-2, 0.5f, 2)) < 1e-3f, "箱子在 %.3f %.3f %.3f", b.x, b.y, b.z); CHECK(dist(k, Vec3(3, 2.5f, 7)) < 1e-3f, "攝影機在 %.3f %.3f %.3f", k.x, k.y, k.z); g.pose(-1, 2, W); CHECK(fabsf(W[(size_t)ball].col(3).y - 2.1f) < 1e-3f, "球高 %.3f", W[(size_t)ball].col(3).y);
    std::string f = joinPath(tmpDir(), "x.glb"), d; readFile(joinPath(I2M_ROOT, "examples/blender/demo.glb"), d); Rng r(9); for (int i = 0; i < 300; i++) { std::string q = d; if (i % 3 == 0) q.resize((size_t)(r.f() * d.size())); else for (int m = 0; m < 6; m++) q[(size_t)(r.f() * mmin<size_t>(d.size(), i % 3 == 1 ? 4000 : d.size() - 1))] = (char)(r.f() * 255); writeFile(f, q); Gltf h; std::string er; h.load(f, &er, i % 10 == 0); } CHECK(true);      // 壞掉的檔案只能報錯，不能當掉
}
TEST(glb2, "GLB 匯出再讀回來") {
    Film F; if (!F.load(ex("vehicles"))) { CHECK(false, "讀不了"); return; } GlbExport o; o.t = 1; std::string f = joinPath(tmpDir(), "s.glb"), e; CHECK(exportGlb(F, f, o, &e), "%s", e.c_str()); Gltf g; CHECK(g.load(f, &e, true), "%s", e.c_str()); CHECK(g.cam.size() == F.shots.size());
    std::vector<Mat34> W; for (f32 t : {0.0f, 2.0f, 5.0f}) { g.pose(-1, t, W); F.evalActors(t); int n = 0; for (auto& a : F.actors) { auto R = a->rigids(); for (size_t k = 0; k < R.size(); k++) { std::string nm = a->id + (R.size() > 1 ? strf(".%zu", k + 1) : ""); for (size_t i = 0; i < g.node.size(); i++) if (g.node[i].name == nm) { n++; f32 d = dist(W[i].col(3), a->rigid((int)k).col(3)) + dist(W[i].col(0), a->rigid((int)k).col(0)); CHECK(d < 2e-3f, "%s t=%.1f 差 %.5f", nm.c_str(), t, d); } } } CHECK(n > 3, "只對到 %d 個", n); for (size_t i = 0; i < g.node.size(); i++) if (g.node[i].cam >= 0 && F.shots.size() == 1) CHECK(dist(W[i].col(3), F.camera(t).pos) < 2e-3f); }
}
TEST(cache3, "模型快取 有欄位沒作用的模型，每次讀都要說；包在 group 裡也一樣") {
    // 以前只有第一次說：模型從快取讀回來就不再看它的欄位，第二次 check 變成「可以拍」
    const std::string d = joinPath(tmpDir(), "say"); makeDirs(d); const std::string f = joinPath(d, "film.json"); auto say = [&](const char* part, bool group) { writeFile(f, strf(R"({"duration":1,"models":{"窗":{"make":"shape","parts":[{"box":[1,1,0.0%d],"material":%s}]}%s},"place":[{"model":"%s","at":[0,1,-2]}],"shots":[{"from":0,"to":1,"at":[0,1,2],"look":[0,1,0]}]})", 10 + (int)(nowSec() * 1e3) % 89, part, group ? R"(,"兩扇":{"make":"group","items":[{"model":"窗"},{"model":"窗","at":[2,0,0]}]})" : "", group ? "兩扇" : "窗")); std::string r[3]; for (auto& o : r) { Film F; CHECK(F.load(f), "%s", F.ctx.errors.empty() ? "?" : F.ctx.errors[0].c_str()); for (auto& w : F.warnings) o += w + "\n"; } CHECK(r[0] == r[1] && r[1] == r[2], "三次說的不一樣：「%s」「%s」「%s」", r[0].c_str(), r[1].c_str(), r[2].c_str()); return r[0]; };
    for (bool group : {false, true}) { const std::string bad = say(R"({"from":"glass","color":"#ffffff"})", group), ok = say(R"("glass")", group); CHECK(bad.find("material：要寫文字") != std::string::npos, "沒有說材質寫錯：「%s」", bad.c_str()); CHECK(ok.empty(), "寫對了還在說：「%s」", ok.c_str()); }
}

TEST(cache1, "模型快取 存取一致（含換色的材質）") {
    const char* d = "{\"make\":\"humanStatic\",\"wear\":[{\"kind\":\"shirt\",\"color\":\"#3366aa\"},{\"kind\":\"jeans\"}]}"; Json j = J(d); GenCtx c; c.materials = stdMaterials(); Model m; generators()["humanStatic"].fn(c, j, m, "m"); CHECK(c.errors.empty() && !m.mesh.p.empty()); std::string f = joinPath(tmpDir(), "m.mdl"); CHECK(m.save(f)); Model q; CHECK(q.load(f)); CHECK(q.mesh.p.size() == m.mesh.p.size() && q.mesh.idx == m.mesh.idx && q.matNames == m.matNames && q.mats.size() == m.mats.size()); for (size_t i = 0; i < q.mats.size() && i < m.mats.size(); i++) CHECK(!memcmp(&q.mats[i], &m.mats[i], sizeof(Material)), "材質 %s", m.matNames[i].c_str());
}
TEST(body0, "人體 底模壞了要講清楚，不能照讀") {
    std::string raw, e; CHECK(readFile(joinPath(I2M_ROOT, "assets/human/base.bin"), raw)); const std::string f = joinPath(tmpDir(), "base.bin"); BodyBase B; auto bad = [&](std::string s, const char* what) { writeFile(f, s); e.clear(); CHECK(!BodyBase::load(f, B, &e) && !e.empty(), "%s的底模居然讀得進來", what); };
    bad(raw.substr(0, raw.size() / 2), "只有一半"); bad(raw.substr(0, 7), "只有 7 個位元組"); { std::string s = raw; s[s.size() / 2] ^= 1; bad(s, "中間錯一個位元"); } bad("", "空"); writeFile(f, raw); CHECK(BodyBase::load(f, B, &e), "%s", e.c_str());
}
TEST(body1, "人體 要的尺寸做得到，沒寫的不亂跑") {
    BodyShape std0; std0.standard(); auto of = [](const BodyShape& s, const char* n) { return s.size(s.b->sizes[(size_t)s.b->find(s.b->sizes, n)]) * 100; };
    const char* K[] = {R"({"height":1.60,"seed":3,"body":{"waist":62,"hips":88}})", R"({"height":1.90,"body":{"sex":"male","waist":108,"shoulders":46,"legs":92}})", R"({"height":1.70,"body":{"sex":"male","weight":1.2}})"};
    for (auto t : K) { Json j = J(t); GenCtx c; BodyShape s; CHECK(s.build(c, j, "p") && c.errors.empty(), "%s", c.errors.empty() ? "" : c.errors[0].c_str()); for (auto& n : j["body"].k) if (n != "sex" && n != "weight") CHECK(fabsf(of(s, n.c_str()) - j["body"][n].f()) < 0.15f, "%s 要 %.1f 做出 %.2f", n.c_str(), j["body"][n].f(), of(s, n.c_str())); f32 lo = 9, hi = -9; for (u32 q : s.b->quads) { lo = mmin(lo, s.p[q].y); hi = mmax(hi, s.p[q].y); } CHECK(fabsf((hi - lo) / s.k - s.height) < 0.003f && fabsf(lo - HUMAN_SOLE) < 0.004f, "身高 %.3f 做出 %.3f，腳底在 %.4f", s.height, (hi - lo) / s.k, lo); }
    { GenCtx c; BodyShape a, b; a.build(c, J(R"({"height":1.65})"), "a"); b.build(c, J(R"({"height":1.65,"body":{"legs":84}})"), "b"); CHECK(fabsf(of(a, "legs") - of(b, "legs")) > 1); for (auto n : {"waist", "hips", "chest", "upperArm", "neck", "head"}) CHECK(fabsf(of(a, n) - of(b, n)) < 1.5f, "只改腿長，%s 卻從 %.1f 變成 %.1f", n, of(a, n), of(b, n)); }
    { GenCtx c; BodyShape s; CHECK(!s.build(c, J(R"({"body":{"wasit":60}})"), "p") && c.errors.size() == 1 && c.errors[0].find("waist") != std::string::npos, "打錯字要說有哪些可以用"); }
}
TEST(body3, "人體 誇張的臉不會破，耳朵拉尖不動頭皮，單位寫錯會提醒") {
    auto make = [](const char* j, BodyShape& s, GenCtx& c) { std::string e; return s.build(c, Json::parse(j, &e), "p"); }; const BodyBase& B = *BodyBase::get();
    // 臉縮得很短、嘴唇很薄：口腔的內壁不能從嘴唇下面穿出來。從裡面往前看，每一點都要先碰到皮膚
    { GenCtx c; BodyShape s; CHECK(make(R"({"seed":3,"height":1.55,"body":{"legs":73,"shoulders":33,"waist":58,"neck":27,"neckLength":11},"face":{"width":14,"jaw":9.6,"cheeks":13,"length":10,"mouth":3.6,"noseWidth":2.4,"noseLength":4.2,"eyeOpen":1.4,"eyeWidth":3.1,"lips":1.1},"edit":[{"part":"head","scale":1.3},{"part":"eyes","scale":1.6,"move":[0.2,-0.6,0]},{"part":"nose","scale":0.6},{"at":"cheek","push":0.35,"radius":3}]})", s, c), "%s", c.errors.empty() ? "" : c.errors[0].c_str());
      std::vector<u32> t; for (size_t f = 0; f < B.quads.size(); f += 4) { const u32* q = &B.quads[f]; bool k = B.headOf[q[0]] >= 0; for (int i = 0; i < 4; i++) k &= B.mat[q[i]] == BodyBase::SKIN; if (k) for (int i : {0, 1, 2, 0, 2, 3}) t.push_back(q[i]); } Bvh V; V.build(s.p, t); int out = 0; for (u32 v : B.head) if (B.mat[v] == BodyBase::SOCK) { int n = 0; for (f32 a : {-0.4f, 0.0f, 0.4f}) n += !V.ray(s.p[v], norm(Vec3(a, 0, -1)), 0.4f).ok(); out += n == 3; } CHECK(out == 0, "口腔內壁有 %d 個點露在外面", out); }
    // 耳朵拉尖 3.6 公分：只有耳朵動，後面的頭皮不動
    { GenCtx c; BodyShape a, b; make(R"({"seed":21})", a, c); make(R"({"seed":21,"edit":[{"at":"ear","push":[1.0,3.6,-1.6],"radius":2.4}]})", b, c); const auto& m = B.maskOf("ears"); f32 ear = 0, rest = 0; for (size_t h = 0; h < m.size(); h++) { f32& x = m[h] > 0.5f ? ear : rest; x = mmax(x, dist(a.raw[B.head[h]], b.raw[B.head[h]])); } CHECK(ear > 0.035f && rest < 1e-5f, "耳朵動了 %.1f 公分、旁邊動了 %.2f 公釐", ear * 100, rest * 1000); }
    { GenCtx c; BodyShape s; make(R"({"body":{"waist":30}})", s, c); CHECK(c.notes.size() == 1, "腰圍 30 公分要提醒"); GenCtx d; make(R"({"body":{"sex":"male","waist":112,"shoulders":54},"face":{"jaw":14}})", s, d); CHECK(d.notes.empty() && d.errors.empty(), "合理的尺寸不該提醒：%s", d.notes.empty() ? "" : d.notes[0].c_str()); }
}
TEST(beard, "鬍子 三種都長在該長的地方") {
    auto roots = [](const char* st, int& n, f32& side, f32& low, f32& high, f32* mid = nullptr) { GenCtx c; c.materials = stdMaterials(); std::string e; Json j = Json::parse(strf("{\"make\":\"human\",\"seed\":14,\"body\":{\"sex\":\"male\"},\"hairStyle\":\"none\",\"beard\":0.02,\"beardStyle\":\"%s\"}", st), &e); HumanBuild B; buildHuman(c, j, B, "p"); buildHairdo(c, j, B, "p"); const HairSet& H = B.hair;
        n = (int)H.strands.size(); side = 0; low = 1; high = -1; f32 in = 0; for (const HairStrand& s : H.strands) { Vec3 r = s.off; for (int z = 0; z < 3; z++) r += H.rest[s.g[z] * (size_t)H.pts] * s.w[z]; r = B.shape.face.toQ(r); side = mmax(side, fabsf(r.x)); low = mmin(low, r.y); high = mmax(high, r.y); in += fabsf(r.x) < 0.010f; } if (mid) *mid = in / mmax(1, n); return c.errors.size(); };
    int n; f32 side, low, high, mid; CHECK(!roots("mustache", n, side, low, high, &mid) && n > 2500 && side < 0.040f && low > -0.075f, "八字鬍只在嘴唇上面：%d 根、往旁邊 %.1f 公分、最低 %.1f 公分", n, side * 100, low * 100);
    CHECK(mid > 0.15f && high > -0.052f, "八字鬍從鼻底就長、中間不能空著：中間兩公分占 %.0f%%、最高 %.1f 公分", mid * 100, high * 100);
    CHECK(!roots("goatee", n, side, low, high) && n > 3000 && side < 0.042f && low < -0.100f, "山羊鬍不長到兩頰：%d 根、往旁邊 %.1f 公分", n, side * 100);
    CHECK(!roots("full", n, side, low, high) && n > 15000 && side > 0.055f && high > 0.0f, "落腮鬍要接到鬢角：%d 根、最高 %.1f 公分", n, high * 100); CHECK(roots("abc", n, side, low, high) == 1, "打錯字要說");
}
TEST(shoulder, "姿勢 手臂放下，鎖骨跟著往下；手臂的方向照寫的") {
    auto ang = [](const char* pose, f32& clav, Vec3& arm) { Film F; F.world.useCache = false; std::string e; Json d = Json::parse(strf("{\"title\":\"x\",\"duration\":1,\"actors\":[{\"id\":\"a\",\"make\":\"human\",\"at\":[0,0],\"hairStyle\":\"none\",\"pose\":%s}]}", pose), &e); if (!F.open(d, "x.json")) return false;
        F.evalActors(0.5f); Xf s, a, f; F.actors[0]->frame("RightShoulder", &s); F.actors[0]->frame("RightArm", &a); F.actors[0]->frame("RightForeArm", &f); clav = asinf(norm(a.p - s.p).y) / DEG; arm = norm(f.p - a.p); return true; };
    f32 c, k; Vec3 a, b; CHECK(ang("\"stand\"", c, a) && c < -12 && c > -24, "站著的時候鎖骨 %.1f 度（真人 -10 到 -20）", c); CHECK(ang("\"sit\"", c, b) && c < -8, "坐著的時候鎖骨 %.1f 度", c);
    CHECK(ang("{\"base\":\"stand\",\"RightShoulder\":[0,0,-4]}", k, b) && k > -8 && dot(a, b) > 0.95f, "自己寫了肩膀就照寫的：%.1f 度", k); CHECK(ang("{\"base\":\"stand\",\"RightArm\":[0,0,64]}", c, b) && c > 4 && b.y > 0.8f, "舉手的時候鎖骨往上：%.1f 度、手臂朝上 %.2f", c, b.y);
}
TEST(steps, "走路 上下台階、轉彎，身體和腳不會忽然跳一下") {
    Film F; F.world.useCache = false; std::string e; Json d = Json::parse(R"({"title":"x","duration":7,"ground":{"noise":0},"paths":{"p":[[0,4],[0.5,1.5],[0,-1],[-0.6,-3.5],[0.4,-8]]},
        "models":{"s":{"make":"stairs","steps":5,"width":2.9,"rise":0.084,"run":0.34,"seed":2},"t":{"make":"shape","material":"concrete","parts":[{"box":[2.9,0.42,2.0],"at":[0,0.21,0]}]}},
        "place":[{"model":"s","at":[0,0,0],"floor":true},{"model":"t","at":[0,0,-2.7],"floor":true},{"model":"s","at":[0,0,-5.4],"turn":180,"floor":true}],
        "actors":[{"id":"a","make":"human","path":"p","motion":"stroll","start":1,"hairStyle":"none","wear":["tshirt","jeans"]},{"id":"h","make":"horse","path":"p","side":0.6,"start":1.5}]})", &e);
    CHECK(F.open(d, "x.json"), "%s", F.ctx.errors.empty() ? e.c_str() : F.ctx.errors[0].c_str()); if (F.actors.size() != 2) return; const int m = F.actors[0]->id == "a" ? 0 : 1; Actor &A = *F.actors[(size_t)m], &H = *F.actors[(size_t)(1 - m)]; f32 top[4] = {}, high = 0; Vec3 q[4][4];
    for (int i = 0; i < 7 * 240; i++) { F.evalActors(i / 240.0f); Xf x; const char* N[] = {"Hips", "RightFoot", "LeftFoot"}; for (int k = 0; k < 4; k++) { Vec3 p; if (k < 3) { A.frame(N[k], &x); p = x.p; } else H.mark("head", &p); for (int s = 0; s < 3; s++) q[k][s] = q[k][s + 1]; q[k][3] = p; if (i > 3) { const Vec3 a = q[k][1] - q[k][0], b = q[k][2] - q[k][1], c = q[k][3] - q[k][2]; top[k] = mmax(top[k], mmin(len(b - a), len(b - c))); } } high = mmax(high, q[0][3].y); }
    CHECK(high > 1.2f, "有走上台階：臀部最高 %.2f 公尺", high); CHECK(top[0] < 0.002f && top[3] < 0.002f, "1/240 秒裡的突跳：人 %.1f、馬的頭 %.1f 公釐", top[0] * 1000, top[3] * 1000); CHECK(top[1] < 0.005f && top[2] < 0.005f, "腳的突跳：右 %.1f、左 %.1f 公釐", top[1] * 1000, top[2] * 1000);
}
TEST(upstairs, "走路 三公尺高的樓梯：走得上去，也能從樓上走下來") {
    Film F; F.world.useCache = false; std::string e; Json d = Json::parse(R"({"title":"x","duration":10,"ground":{"noise":0},"paths":{"up":[[0,3],[0,0],[0,-3],[0,-9]],"down":[[0.5,3.06,-9],[0.5,3.06,-6],[0.5,2,-2],[0.5,0,4]]},
        "models":{"s":{"make":"stairs","steps":18,"width":1.8,"rise":0.17,"run":0.29,"seed":2},"t":{"make":"shape","material":"concrete","parts":[{"box":[4,0.2,6],"at":[0,2.96,0]}]}},
        "place":[{"model":"s","at":[0,0,0],"floor":true},{"model":"t","at":[0,0,-8.2],"floor":true}],
        "actors":[{"id":"上","make":"human","path":"up","motion":"stroll","start":0.5,"speed":1,"hairStyle":"none","wear":["tshirt","jeans","sneakers"]},{"id":"下","make":"human","path":"down","motion":"stroll","start":0.5,"speed":1,"hairStyle":"none","wear":["tshirt","jeans","sneakers"]}]})", &e);
    CHECK(F.open(d, "x.json"), "%s", F.ctx.errors.empty() ? e.c_str() : F.ctx.errors[0].c_str());
    for (auto& a : F.actors) { f32 y[3]; int i = 0; for (f32 t : {0.0f, 4.0f, 10.0f}) { F.evalActors(t); Xf x; a->frame("Hips", &x); y[i++] = x.p.y; } const bool up = a->id == "上"; const f32 lo = up ? y[0] : y[2], hi = up ? y[2] : y[0]; CHECK(fabsf(lo - 0.93f) < 0.12f && fabsf(hi - 3.99f) < 0.12f && y[1] > 1.2f && y[1] < 3.9f, "%s樓：臀部 %.2f → %.2f → %.2f 公尺", a->id.c_str(), y[0], y[1], y[2]); }
}
TEST(ground, "站著 赤腳、穿鞋都踩在地上") {
    Film F; F.world.useCache = false; std::string e; Json d = Json::parse(R"({"title":"x","duration":1,"ground":{"noise":0},"actors":[
        {"id":"a","make":"human","at":[0,0],"motion":"idle","hairStyle":"none","wear":["tshirt","shorts"]},{"id":"b","make":"human","at":[1,0],"height":1.8,"motion":"idle","hairStyle":"none","wear":["tshirt","shorts","sneakers"]},{"id":"c","make":"human","at":[2,0,0],"height":1.5,"motion":"idle","hairStyle":"none","wear":["tshirt","shorts"]}]})", &e);
    CHECK(F.open(d, "x.json"), "%s", F.ctx.errors.empty() ? e.c_str() : F.ctx.errors[0].c_str()); F.evalActors(0.5f); std::vector<Vec3> P; std::vector<Renderer::DynMap::A> A;
    for (auto& a : F.actors) { f32 lo[2] = {1, 1}; const Vec3 r = a->root(0.5f).p; P.resize(a->parts()[0].verts); A.resize(P.size()); a->write(0, {P.data(), A.data()}); for (auto& p : P) { f32& l = lo[p.x > r.x]; l = mmin(l, p.y); } CHECK(mmin(lo[0], lo[1]) > -0.006f && mmax(lo[0], lo[1]) < 0.004f, "%s：左腳 %.1f、右腳 %.1f 公釐", a->id.c_str(), lo[0] * 1000, lo[1] * 1000); }
}
TEST(follow, "衣服 袖口跟著手腕、褲腳跟著腳踝") {
    Film F; F.world.useCache = false; if (!F.open(J(R"({"title":"x","duration":1,"actors":[
        {"id":"a","make":"human","at":[0,0],"hairStyle":"none","seed":3,"wear":["shirt","trousers"],"pose":"stand"},
        {"id":"b","make":"human","at":[2,0],"hairStyle":"none","seed":9,"body":{"sex":"male","weight":0.6},"wear":["jacket","jeans"],"pose":{"base":"stand","RightArm":[0,0,64]}},
        {"id":"c","make":"human","at":[4,0],"hairStyle":"none","seed":4,"height":1.55,"wear":["coat","trousers"],"pose":"sit"}]})"), "x.json")) { CHECK(false, "讀不進來"); return; }
    F.evalActors(0.5f); for (auto& a : F.actors) {
        const Mesh* m = a->parts()[0].rest; std::vector<Vec3> P(m->p.size()); std::vector<Renderer::DynMap::A> A(P.size()); a->write(0, {P.data(), A.data()});
        for (auto& q : std::initializer_list<std::pair<const char*, f32>>{{"LeftHand", 0.075f}, {"RightHand", 0.075f}, {"LeftFoot", 0.15f}, {"RightFoot", 0.15f}}) {
            Xf x; if (!a->frame(q.first, &x)) { CHECK(false, "沒有 %s", q.first); continue; } int n = 0; for (size_t i = 0; i < P.size(); i++) { const int k = (int)a->mats[m->aux[i] & 255].kind; n += k != K_SKIN && k != K_EYE && k != K_HAIR && dist(P[i], x.p) < q.second; }
            CHECK(n > 30, "%s 的 %s 旁邊只有 %d 個衣服的點", a->id.c_str(), q.first, n); } }
}
TEST(grip, "手 握拳時中間留一個洞給拿的東西；牽著的時候拇指那一端朝著對方") {
    Film F; F.world.useCache = false; if (!F.open(J(R"({"title":"x","duration":1,"models":{"球":{"make":"shape","parts":[{"ball":0.05}]}},"actors":[
        {"id":"a","make":"human","at":[0,0],"hairStyle":"none","seed":3,"wear":["tshirt","trousers"],"pose":"stand","hands":{"right":{"grip":"fist"},"left":{"at":[-0.25,1.0,0.3]}}},
        {"id":"b","make":"human","at":[2,0],"hairStyle":"none","seed":9,"body":{"sex":"male","hand":21},"wear":["tshirt","trousers"],"pose":"stand","hands":{"right":{"near":"c.head","offset":[-0.10,-0.16,0.16]}}},
        {"id":"c","make":"human","at":[2.5,-0.35],"height":1.3,"hairStyle":"none","wear":["tshirt","trousers"],"pose":"stand"}]})"), "x.json")) { CHECK(false, "讀不進來"); return; }
    F.evalActors(0.5f); for (int k = 0; k < 2; k++) for (const char* s : {"R", "L"}) {
        if (k && *s == 'L') continue; Actor& a = *F.actors[(size_t)k]; const Mesh* m = a.parts()[0].rest; std::vector<Vec3> P(m->p.size()); std::vector<Renderer::DynMap::A> A(P.size()); a.write(0, {P.data(), A.data()}); std::vector<u32> tri; for (size_t i = 0; i < m->idx.size(); i += 3) if (a.mats[m->aux[m->idx[i]] & 255].kind == K_SKIN) tri.insert(tri.end(), {m->idx[i], m->idx[i + 1], m->idx[i + 2]});
        Vec3 h, t, p; CHECK(a.mark(strf("hand.%s", s), &h) && a.mark(strf("thumb.%s", s), &t) && a.mark(strf("pinky.%s", s), &p)); Bvh b; b.build(P, tri); const f32 L = dist(t, p); CHECK(L > 0.07f && L < 0.11f, "拳頭兩端相距 %.1f 公分", L * 100); const Hit x = b.ray(t, norm(p - t), L); CHECK(!x.ok(), "%s.%s：從拇指端走 %.1f 公分就撞到手指", a.id.c_str(), s, x.t * 100);
        if (k) { Vec3 c; F.actors[2]->mark("head", &c); const f32 d = dot(norm(t - p), norm(c - h)); CHECK(d > 0.6f, "拇指那一端沒有朝著對方：%.2f", d); } }
}
TEST(body2, "人體 骨架擺成 T 字，皮膚就是 T 字") {
    GenCtx c; BodyShape s; s.build(c, J(R"({"height":1.72,"seed":5,"body":{"sex":"male"}})"), "p"); Skeleton k; s.skeleton(k); CHECK(k.b.size() == HB_COUNT); Pose P; P.w.resize(HB_COUNT); for (int i = 0; i < HB_COUNT; i++) P.w[(size_t)i] = Xf(s.jt[i], Quat()); s.twist(P); std::vector<Mat34> M; s.bones(P, M); auto T = s.tpose(); f32 e = 0; for (size_t v = 0; v < T.size(); v++) { Vec3 q; for (int n = 0; n < 4; n++) q += M[s.b->skin[v].j[n]].pt(s.p[v]) * s.b->skin[v].w[n]; e = mmax(e, dist(q, T[v])); } CHECK(e < 2e-5f, "最多差 %.5f 公釐", e * 1000);
}
TEST(surface1, "人體 軀幹的距離場、衣服跟著身體走") {
    const Dummy& D = Dummy::get(); const int N = 60000; std::vector<f32> e((size_t)N, 0); std::vector<u8> in((size_t)N, 0); parallelFor(N, [&](size_t i) { auto R = [&](u32 k) { return hashf(hash32((u32)i * 7 + k)); }; Vec3 x = D.t[(size_t)(R(1) * (f32)(D.t.size() - 1))] + (Vec3(R(2), R(3), R(4)) - Vec3(0.5f)) * 0.08f; if (x.y > 1.53f || fabsf(x.x) > 0.70f || x.y < 0.12f) return; f32 a = D.trunk.exact(x), b = D.trunk(x); e[i] = fabsf(a - b); in[i] = (a < 0) != (b < 0) && fabsf(a) > 0.003f; });
    f64 s = 0; int bad = 0; for (f32 x : e) s += x; for (u8 x : in) bad += x; std::sort(e.begin(), e.end()); CHECK(s / N < 2e-4 && e[(size_t)(N * 0.99)] < 2e-3f, "平均差 %.3f 公釐、99%% %.3f 公釐", s / N * 1000, e[(size_t)(N * 0.99)] * 1000); CHECK(bad == 0, "內外判錯 %d 點", bad);
    SurfaceWrap w; w.build(D.t, D.t, D.tri, D.part); f32 m = 0; for (int i = 0; i < 4000; i++) { auto R = [&](u32 k) { return hashf(hash32((u32)i * 5 + k)); }; Vec3 x(R(1) * 1.4f - 0.7f, R(2) * 1.6f, R(3) * 0.4f - 0.2f); m = mmax(m, dist(w.pt(x), x)); } CHECK(m < 5e-5f, "標準身體穿自己的衣服，布動了 %.4f 公釐", m * 1000);
}
// 布是有厚度的殼：內外兩面太近，做網格的時候會黏在一起，看起來就是一排小破口
TEST(shell, "衣服 寬裙襬、百褶、大帽簷沒有破口") {
    const char* W[] = {R"({"kind":"skirt","flare":0.5})", R"({"kind":"skirt","flare":1.2})", R"({"kind":"skirt","flare":0.35,"pleats":40})", R"({"kind":"dress","flare":0.9,"length":"calf"})", R"("coat")", R"({"kind":"hat","brim":0.3,"curl":1.5})", R"({"kind":"skirt","flare":0.4},"shirt","trousers"],"detail":3,"x":[)"};
    const size_t K = sizeof W / sizeof *W; std::vector<std::string> out(K); parallelFor(K, [&](size_t i) {
        std::string e; GenCtx c; c.materials = stdMaterials(); HumanBuild B; if (!buildHuman(c, Json::parse(std::string(R"({"make":"human","seed":0,"hairStyle":"none","wear":[)") + W[i] + "]}", &e), B, "p")) { out[i] = "做不出來"; return; }
        const Mesh& m = B.m.mesh; const size_t N = B.fine.size(); std::vector<std::pair<std::array<i32, 3>, u32>> at; std::vector<u32> id(m.p.size()); for (size_t v = N; v < m.p.size(); v++) at.push_back({{(i32)lroundf(m.p[v].x * 1e6f), (i32)lroundf(m.p[v].y * 1e6f), (i32)lroundf(m.p[v].z * 1e6f)}, (u32)v}); std::sort(at.begin(), at.end()); u32 n = 0; for (size_t k = 0; k < at.size(); k++) { n += k && at[k].first != at[k - 1].first; id[at[k].second] = n; }      // 位置一樣的頂點算同一點
        std::vector<u64> E; for (size_t t = 0; t < m.idx.size(); t += 3) { if (m.idx[t] < N) continue; for (size_t k = 0; k < 3; k++) { const u32 a = id[m.idx[t + k]], b = id[m.idx[t + (k + 1) % 3]]; if (a != b) E.push_back((u64)mmin(a, b) << 32 | mmax(a, b)); } } std::sort(E.begin(), E.end());
        size_t open = 0, stuck = 0; for (size_t k = 0, e; k < E.size(); k = e) { for (e = k; e < E.size() && E[e] == E[k]; e++) {} open += e - k == 1; stuck += e - k > 2; } if (open > 60 || stuck > 200) out[i] = strf("%zu 個三角形裡有 %zu 條邊開口、%zu 條邊黏住", E.size() / 3, open, stuck);
    });
    for (size_t i = 0; i < K; i++) CHECK(out[i].empty(), "%s：%s", W[i], out[i].c_str());
}
TEST(subdiv1, "細分 沒有破洞") {
    const BodyBase& B = *BodyBase::get(); std::vector<u32> q; for (size_t f = 0; f + 3 < B.quads.size(); f += 4) if (B.mat[B.quads[f]] <= BodyBase::SOCK) q.insert(q.end(), &B.quads[f], &B.quads[f] + 4); Subdiv d; d.build(q); auto open = [](const std::vector<u32>& Q) { std::map<std::pair<u32, u32>, int> e; for (size_t i = 0; i < Q.size(); i++) { u32 a = Q[i], b = Q[(i & 3) == 3 ? i - 3 : i + 1]; if (a != b) e[{mmin(a, b), mmax(a, b)}]++; } int o = 0; for (auto& x : e) o += x.second != 2; return o; };
    CHECK(d.quads.size() == q.size() * 4 && open(q) == 0 && open(d.quads) == 0, "開口邊 %d → %d", open(q), open(d.quads)); f32 m = 0; for (size_t i = 0; i < d.size(); i++) { f32 s = 0; for (u32 k = d.off[i]; k < d.off[i + 1]; k++) s += d.w[k]; m = mmax(m, fabsf(s - 1)); } CHECK(m < 1e-5f, "權重加起來差 %.6f", m);
}

TEST(face1, "表情 眼皮剛好閉合、眼球不穿出來、張嘴看得到牙齒") {
    const char* K[] = {R"({"make":"human","id":"a","wear":["tshirt"]})", R"({"make":"human","id":"b","height":1.82,"body":{"sex":"male"},"wear":["tshirt"],"edit":[{"part":"eyes","scale":1.25}]})", R"({"make":"human","id":"c","wear":["tshirt"],"face":{"eyeOpen":0.6,"eyeWidth":2.9,"mouth":5.6}})", R"({"make":"human","id":"d","height":1.55,"wear":["tshirt"],"asymmetry":1.2,"face":{"width":13.2,"eyeOpen":1.1}})"};
    for (auto t : K) {
        GenCtx c; c.materials = stdMaterials(); HumanBuild B; Json j = J(t); CHECK(buildHuman(c, j, B, "p"), "%s", c.errors.empty() ? "" : c.errors[0].c_str()); buildHairdo(c, j, B, "p"); FaceRig F; F.init(B); const Mesh& m = B.m.mesh; std::vector<u32> tri; for (size_t i = 0; i < m.idx.size(); i += 3) if (m.p[m.idx[i]].y > B.shape.me.jb[HB_NECK2].y && B.m.mats[m.aux[m.idx[i]] & 255].kind != K_HAIR) tri.insert(tri.end(), {m.idx[i], m.idx[i + 1], m.idx[i + 2]});
        auto look = [&](const FaceState& s) { std::vector<Vec3> p = F.p; for (size_t i = 0; i < p.size(); i++) if (B.m.mats[m.aux[i] & 255].kind == K_EYE) { const Vec3 e = B.shape.me.jb[p[i].x > 0 ? HB_EYER : HB_EYEL]; p[i] = e + rot(qy(s.gx) * qx(s.gy), p[i] - e); } Bvh b; b.build(p, tri); return b; };      // 眼球轉到視線的方向
        const f32 k = B.shape.me.k, tall = B.shape.me.size(B.shape.me.b->faceSizes[(size_t)B.shape.me.b->find(B.shape.me.b->faceSizes, "eyeOpen")]) * k; int seen0 = 0;
        for (f32 sh : {0.0f, 0.3f, 0.6f, 0.85f, 1.0f}) for (Vec2 g : {Vec2(0, 0), Vec2(0.4f, 0.2f), Vec2(-0.3f, -0.35f)}) {
            FaceState s; s.shut[0] = s.shut[1] = sh; s.gx = g.x; s.gy = g.y; F.pose(B, s); Bvh b = look(s); f32 gap = 0, over = 0, far_ = 0, fu = 0; int out = 0, seen = 0;
            for (int e = 0; e < 2; e++) for (int i = 0; i < 24; i++) { const f32 u = mlerp(0.06f, 0.94f, i / 23.0f), x = F.lidX(e, u); const Vec2 y = F.lids(B, e, u); if (sh >= 1) { gap = mmax(gap, y.x - y.y); over = mmax(over, y.y - y.x); } for (int v = -20; v <= 20; v++) { const f32 yy = 0.5f * (y.x + y.y) + v * 0.0006f; const Hit h = b.ray(Vec3(x, yy, -0.4f), Vec3(0, 0, 1), 1); if (!h.ok() || B.m.mats[m.aux[tri[b.order[h.tri] * 3]] & 255].kind != K_EYE) continue; seen++; const f32 o = mmax(yy - y.x, y.y - yy); if (o > 0.001f) out++; if (o > far_) { far_ = o; fu = u + e * 10; } } }
            CHECK(out == 0, "閉 %.2f、視線 (%.1f, %.1f)：眼球在 %d 個地方穿出眼皮，最多 %.2f 公釐（在 %.2f）", sh, g.x, g.y, out, far_ * 1000, fu); if (sh >= 1) CHECK(gap < 0.0004f && over < 0.0006f && seen < 6, "閉緊以後還留 %.2f 公釐的縫、疊過頭 %.2f 公釐，看得到 %d 點眼球", gap * 1000, over * 1000, seen); if (sh <= 0 && g.x == 0) { seen0 = seen; CHECK(seen > 200 * tall / 0.009f * 0.5f, "張開的時候看得到 %d 點眼球", seen); } if (sh == 0.6f && g.x == 0) CHECK(seen > seen0 / 8 && seen < seen0 * 3 / 4, "閉六成，看得到 %d 點（張開 %d）", seen, seen0);
        }
        { FaceState s; s.add("laugh", 1); F.pose(B, s); Bvh b = look(s); const Vec3 q = B.shape.me.point("lip.middle"); int teeth = 0; for (int i = -16; i <= 16; i++) for (int v = -14; v <= 14; v++) { const Hit h = b.ray(Vec3(q.x + i * 0.0015f, q.y + v * 0.001f, -0.4f), Vec3(0, 0, 1), 1); teeth += h.ok() && B.m.matNames[m.aux[tri[b.order[h.tri] * 3]] & 255] == "teeth"; } CHECK(teeth > 60, "大笑只看到 %d 點牙齒", teeth); }
        { FaceState s; F.pose(B, s); f32 e = 0; for (size_t i = 0; i < B.fine.size(); i++) e = mmax(e, dist(F.p[i], m.p[i])); CHECK(e < 1e-4f, "沒有表情的時候臉動了 %.3f 公釐", e * 1000); }
    }
    { FaceState s; CHECK(s.basic().size() == 68 && s.add("smile", 1) && s.add("cheek_puff.L", 1) && !s.add("smlie", 1)); GenCtx c; FaceTrack f; CHECK(!f.load(c, J(R"({"expression":[{"t":0,"smlie":1}]})"), "p") && c.errors.size() == 1 && c.errors[0].find("smile") != std::string::npos, "打錯字要說有哪些可以用"); }
    { GenCtx c; FaceTrack f; const int z = [] { auto& n = FaceState::basic(); return (int)(std::find(n.begin(), n.end(), "lip_corner_puller_l") - n.begin()); }(); CHECK(f.load(c, J(R"({"blink":false,"expression":[{"t":2,"smile":0.8},{"t":4,"smile":0},{"t":5,"mouth":"a m o -","step":0.2}]})"), "p")); auto at = [&](f32 t) { FaceState s; f.at(t, s); return s; }; CHECK(at(1).w[(size_t)z] == 0 && fabsf(at(2).w[(size_t)z] - 0.44f) < 0.01f && fabsf(at(3.6f).w[(size_t)z] - 0.44f) < 0.01f && at(4.01f).w[(size_t)z] < 0.01f, "表情要在 t 秒時到位、停住、再回去"); }
    { GenCtx c; FaceTrack f; f.load(c, J(R"({"id":"q"})"), "p"); int n = 0; bool was = false; f32 m = 0; for (f32 t = 0; t < 60; t += 0.01f) { FaceState s; f.at(t, s); m = mmax(m, s.shut[0]); const bool b = s.shut[0] > 0.5f; n += b && !was; was = b; } CHECK(n >= 12 && n <= 26 && m > 0.99f, "一分鐘眨眼 %d 次、最多閉 %.2f", n, m); }
}

// 顯示卡展開的髮絲要和 CPU 版一樣
// 一部只有幾個人的影片（不用檔案），給下面的測試用
static bool people(Film& F, const char* actors) {
    F.world.useCache = false; std::string e; Json d = Json::parse(strf(R"({"title":"x","fps":24,"duration":4,"models":{"角":{"make":"shape","material":"plastic","parts":[{"ball":0.02}]}},"paths":{"後面":[[-2.2,9.4],[2.2,9.4]],"馬路":[[-4,-3],[4,-3]]},"actors":[%s]})", actors), &e); const bool ok = e.empty() && F.open(d, "x.json"); CHECK(ok, "%s %s", e.c_str(), F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return ok;
}
static f32 topOf(Actor& a) { f32 y = -1; auto P = a.parts(); for (size_t p = 0; p < P.size(); p++) if (!P[p].hair) { std::vector<Vec3> v(P[p].verts); std::vector<Renderer::DynMap::A> q(v.size()); a.write((int)p, {v.data(), q.data()}); for (auto& x : v) y = mmax(y, x.y); } return y; }
TEST(parts1, "換零件 拿掉一塊、裝上一塊，零件跟著身體走") {
    Film F; if (!people(F, R"({"id":"a","make":"human","at":[0,0,0],"hairStyle":"none","motion":"walk"},{"id":"b","make":"human","at":[2,0,0],"motion":"walk","hide":"neck","parts":[{"model":"角","on":"head","at":[0.05,0.09,0.03],"mirror":true},{"model":"角","on":"hand.R"}]})")) return;
    Actor &a = *F.actors[0], &b = *F.actors[1]; CHECK(a.rigids().empty()); CHECK(b.rigids().size() == 3); if (b.rigids().size() != 3) return;
    for (f32 t : {0.3f, 1.1f, 2.7f}) {
        F.evalActors(t); Vec3 h, r; CHECK(a.mark("head", &h) && topOf(a) > h.y + 0.05f, "有頭的人，最高點應該在頭頂"); CHECK(b.mark("head", &h) && b.mark("hand.R", &r)); CHECK(topOf(b) < h.y - 0.08f, "拿掉脖子和頭之後，最高只到領口：%.3f，頭的中心 %.3f", topOf(b), h.y);
        const Mat34 x = b.rigid(0), y = b.rigid(1), z = b.rigid(2); const Vec3 o = x.pt(Vec3()), m = y.pt(Vec3()); const f32 L = len(Vec3(0.05f, 0.09f, 0.03f)); CHECK(fabsf(dist(o, h) - L) < 0.001f && fabsf(dist(m, h) - L) < 0.001f, "角離頭的距離變了：%.4f、%.4f", dist(o, h), dist(m, h)); CHECK(fabsf(dist(o, m) - 0.10f) < 0.001f, "左右兩支的距離 %.4f", dist(o, m)); CHECK(dist(z.pt(Vec3()), r) < 0.002f, "手上的零件離手 %.4f", dist(z.pt(Vec3()), r));
        auto det = [](const Mat34& q) { const Vec3 e = q.pt(Vec3()); return dot(cross(q.pt(Vec3(1, 0, 0)) - e, q.pt(Vec3(0, 1, 0)) - e), q.pt(Vec3(0, 0, 1)) - e); }; CHECK(det(x) > 0 && det(y) < 0, "第二支要是鏡像");
    }
    Film E; std::string e; Json d = Json::parse(R"({"title":"x","fps":24,"duration":1,"actors":[{"id":"a","make":"human","hide":"翅膀"}]})", &e); E.world.useCache = false; CHECK(!E.open(d, "x.json") && !E.ctx.errors.empty() && E.ctx.errors[0].find("翅膀") != std::string::npos, "寫錯的部位要講出來");
}
TEST(gaze1, "視線 看著別人；動作不會整段仰著頭") {
    Film F; if (!people(F, R"({"id":"a","make":"human","hairStyle":"none","at":[0,0,0],"turn":180,"pose":"stand","gaze":"b.head"},{"id":"b","make":"human","hairStyle":"none","at":[1.6,0,1.6],"height":1.3},{"id":"c","make":"human","hairStyle":"none","at":[0,0,4],"turn":180,"pose":"stand","gaze":[{"t":0,"at":"a.head"},{"t":2,"at":"b.head"}]},{"id":"w","make":"human","hairStyle":"none","at":[5,0,0],"motion":"wave"})")) return;
    auto face = [&](int i, f32 t) { F.evalActors(t); Xf x; F.actors[(size_t)i]->frame("Head", &x); return rot(x.q, Vec3(0, 0, -1)); }; auto to = [&](int i, int k) { Vec3 p, q; F.actors[(size_t)i]->mark("head", &p); F.actors[(size_t)k]->mark("head", &q); return norm(q - p); };
    { const Vec3 d = face(0, 1); CHECK(dot(d, to(0, 1)) > cosf(20 * DEG), "沒有看著旁邊那個人：差 %.0f 度", acosf(mclamp(dot(d, to(0, 1)), -1.0f, 1.0f)) / DEG); }
    { const Vec3 d = face(2, 3.5f); CHECK(d.x > 0.2f, "後來應該轉過去看右邊的人（x=%.2f）", d.x); }
    f32 s = 0; int n = 0; for (f32 t = 0; t < 4; t += 0.2f, n++) s += asinf(mclamp(face(3, t).y, -1.0f, 1.0f)) / DEG; CHECK(fabsf(s / n) < 7, "揮手的時候頭平均仰 %.1f 度", s / n);
}
// 誰看著誰、手伸向誰，都先算好全部人的動作再決定；所以檔案裡誰先寫都一樣
TEST(actors1, "角色 誰先寫誰後寫，結果都一樣") {
    const std::string A = R"({"id":"a","make":"human","hairStyle":"none","at":[0,0],"motion":"talk","gaze":"b","hands":{"left":{"near":"b.hand.R"}}})", B = R"({"id":"b","make":"human","hairStyle":"none","at":[0.75,0.1],"turn":60,"height":1.5,"motion":"wave","gaze":"杯子"})", C = R"({"id":"杯子","make":"prop","model":"角","hold":"a.hand.R"})"; std::vector<Vec3> first;
    for (auto& s : {A + "," + B + "," + C, C + "," + B + "," + A, B + "," + C + "," + A}) { Film F; if (!people(F, s.c_str())) return; std::vector<Vec3> v; for (f32 t : {0.2f, 1.3f, 2.9f}) { F.evalActors(t); for (auto n : {"a.head", "a.hand.L", "a.hand.R", "b.head", "b.hand.R", "杯子"}) { Vec3 p; CHECK(F.point(Json(n), t, &p), "%s", n); v.push_back(p); } for (auto n : {"a", "b"}) for (auto& a : F.actors) if (a->id == n) { Xf x; a->frame("Head", &x); v.push_back(rot(x.q, Vec3(0, 0, -1))); } } if (first.empty()) first = v; f32 d = 0; for (size_t i = 0; i < v.size(); i++) d = mmax(d, dist(v[i], first[i])); CHECK(d < 1e-5f, "換個順序差了 %.2f 公釐", d * 1000); }
}
TEST(gaze2, "視線 手上的東西、別人的手、馬；從背後走過去，頭不會一下子甩過去") {
    Film F; if (!people(F, R"({"id":"a","make":"human","hairStyle":"none","at":[0,0],"pose":"stand","gaze":"杯子","hands":{"right":{"at":[0.2,1.3,0.35]}}},{"id":"杯子","make":"prop","model":"角","hold":"a.hand.R"},{"id":"b","make":"human","hairStyle":"none","at":[3,0],"pose":"stand","gaze":"c.hand.R"},{"id":"c","make":"human","hairStyle":"none","at":[3,-1.5],"turn":180,"pose":[{"t":0,"base":"stand","RightArm":[0,0,80]}]},{"id":"d","make":"human","hairStyle":"none","at":[-3,0],"pose":"stand","gaze":"馬.head"},{"id":"馬","make":"horse","path":"馬路","start":2.4,"speed":0.01},{"id":"e","make":"human","hairStyle":"none","at":[0,8],"pose":"stand","gaze":"f.head"},{"id":"f","make":"human","hairStyle":"none","path":"後面","motion":"walk"})")) return;
    auto who = [&](const char* n) -> Actor& { for (auto& a : F.actors) if (a->id == n) return *a; return *F.actors[0]; }; F.evalActors(1.5f);
    for (auto& q : std::vector<std::pair<const char*, const char*>>{{"a", "杯子"}, {"b", "c.hand.R"}, {"d", "馬.head"}}) { Vec3 e, l, r, p; Xf x; Actor& a = who(q.first); a.mark("eye.L", &l); a.mark("eye.R", &r); e = (l + r) * 0.5f; a.frame("Head", &x); CHECK(F.point(Json(q.second), 1.5f, &p)); const f32 off = acosf(mclamp(dot(rot(x.q, Vec3(0, 0, -1)), norm(p - e)), -1.0f, 1.0f)) / DEG; CHECK(off < 20, "%s 看著 %s：頭的方向差 %.0f 度", q.first, q.second, off); }
    f32 last = 0, top = 0; for (int i = 0; i < 48 * 4; i++) { F.evalActors(i / 48.0f); Xf x; who("e").frame("Head", &x); const Vec3 g = rot(x.q, Vec3(0, 0, -1)); const f32 y = atan2f(g.x, -g.z) / DEG; if (i) top = mmax(top, fabsf(y - last) * 48); last = y; } CHECK(top < 260, "頭一秒轉了 %.0f 度", top);
}
TEST(hands2, "手 垂著的手在外套和裙子外面，不會插進布裡") {
    Film F; if (!people(F, R"({"id":"a","make":"human","hairStyle":"none","at":[0,0],"motion":"idle","body":{"sex":"male"},"wear":["shirt","trousers",{"kind":"coat","color":"#222222"}]},{"id":"b","make":"human","hairStyle":"none","at":[2,0],"motion":"idle","wear":["tshirt",{"kind":"skirt","flare":0.5}]})")) return;
    for (int k = 0; k < 2; k++) { Actor& a = *F.actors[(size_t)k]; const Mesh* m = a.parts()[0].rest; std::vector<u32> tri; for (size_t i = 0; i < m->idx.size(); i += 3) if (a.mats[m->aux[m->idx[i]] & 255].kind != K_SKIN) tri.insert(tri.end(), {m->idx[i], m->idx[i + 1], m->idx[i + 2]}); int in = 0, n = 0;
        for (f32 t = 0.1f; t < 4; t += 0.45f) { F.evalActors(t); std::vector<Vec3> P(m->p.size()); std::vector<Renderer::DynMap::A> A(P.size()); a.write(0, {P.data(), A.data()}); Bvh b; b.build(P, tri); Vec3 c; a.mark("hips", &c); for (int s = 0; s < 2; s++) { Vec3 h; a.mark(s ? "hand.L" : "hand.R", &h); h.y -= 0.03f; n++; in += b.ray(h, norm(Vec3(h.x - c.x, 0, h.z - c.z)), 0.4f).ok(); } }      // 從手往外（離身體中心的方向）走，不應該再碰到布
        CHECK(in == 0, "%s：%d 次裡有 %d 次手在布裡面", a.id.c_str(), n, in); }
}
// 轉頭的時候頭髮跟著頭走，不會被「沒轉過去的那顆頭」推開（曾經整排往外平移一階）
TEST(hair_turn, "頭髮 轉頭的時候不會折出一階") {
    Film F; if (!people(F, R"({"id":"a","make":"human","at":[0,0,0],"turn":180,"pose":"stand","hairStyle":"bob","gaze":[-3,1.5,0.6]})")) return; F.evalActors(1); auto& a = *F.actors[0]; auto P = a.parts(); int bad = 0, n = 0; f32 worst = 1;
    for (size_t p = 0; p < P.size(); p++) if (P[p].hair) { const int K = P[p].hair->pts, G = (int)P[p].hair->guides; std::vector<Vec3> v((size_t)(K * G)); std::vector<HairRootGpu> r((size_t)G); a.writeGuides((int)p, {v.data(), r.data()}); for (int g = 0; g < G; g++) for (int k = 2; k < K; k++) { const Vec3 *q = &v[(size_t)(g * K + k)], d = q[0] - q[-1], e = q[-1] - q[-2]; if (len(d) < 1e-4f || len(e) < 1e-4f) continue; const f32 c = dot(norm(d), norm(e)); n++; worst = mmin(worst, c); if (c < 0.5f) bad++; } }
    CHECK(n > 3000, "只有 %d 段", n); CHECK(bad * 200 < n, "%d 段裡有 %d 段折超過 60 度（最大 %.0f 度）", n, bad, acosf(mclamp(worst, -1.0f, 1.0f)) / DEG);
}
TEST(hair_gpu, "顯示卡 髮絲展開") {
    Film F; F.world.simFrom = 15.95f; F.world.simTo = 16.1f; if (!F.load(gFilm)) { CHECK(false, "讀不了影片"); return; }
    Renderer R; std::string err; if (!R.init(&err)) { LOG("  （跳過：%s）", err.c_str()); return; }
    R.resize(64, 36); std::vector<Material> mats(256); R.setMaterials(mats); SkyMap sm; bakeSky(F.sky, sm); R.setSky(sm);
    for (f32 t : {16.0f, 16.05f}) {
        F.evalActors(t);
        for (auto& a : F.actors) { auto P = a->parts(); for (size_t p = 0; p < P.size(); p++) if (P[p].hair) {
            size_t n = P[p].verts; std::vector<Vec3> cp(n), gp; std::vector<Renderer::DynMap::A> ca(n); a->write((int)p, {cp.data(), ca.data()});
            int id = R.addHair(*P[p].hair); RInst in; in.mesh = id; a->writeGuides((int)p, R.mapHair(id)); R.frameScene({in}); R.trace(0, 1, true, RenderOpt()); R.readPositions(id, gp);
            f32 e = 0; size_t bad = 0; for (size_t i = 0; i < n; i++) { f32 d = len(gp[i] - cp[i]); if (!(d < 1e-4f)) bad++; e = mmax(e, d); }
            CHECK(gp.size() == n && bad == 0, "%s 第 %zu 塊：%zu 個頂點裡有 %zu 個差超過 0.1 公釐，最大差 %.6f 公尺", a->id.c_str(), p, n, bad, e); LOG("    %s[%zu] %zu 點，最大差 %.7f 公尺", a->id.c_str(), p, n, e);
        } }
    }
}

int main(int argc, char** argv) {
    std::string only = argc > 1 ? argv[1] : ""; int n = 0;
    for (auto& t : all()) { if (!only.empty() && std::string(t.name).find(only) == std::string::npos) continue; int f0 = gFail; f64 t0 = nowSec(); try { t.fn(); } catch (std::exception& e) { gFail++; LOG("  ✗ 例外：%s", e.what()); } LOG("%s %s（%.2f 秒）", gFail == f0 ? "✓" : "✗", t.name, nowSec() - t0); n++; }
    if (!n) { LOG("沒有名字含「%s」的測試（剛加的測試要先編譯）", only.c_str()); return 2; }
    LOG("%d 個測試、%d 項檢查，%d 項失敗", n, gRun, gFail); return gFail ? 1 : 0;
}
