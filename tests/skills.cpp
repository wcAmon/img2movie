// 手冊的測試：文件裡的每一段 JSON 都要讀得進來、沒有多餘的欄位；提到的指令、選項、檔案都要真的有。
// 手冊裡的 JSON 常常只是檔案的一段，這裡看最外面的名字，把它接到一個小底片上再交給引擎讀。
#include <algorithm>
#include <set>

#include "../engine/anim/take.h"
#include "../engine/gen/body.h"
#include "../engine/gen/font.h"
#include "../engine/gen/model.h"
#include "../engine/gfx/render.h"
#include "../engine/live/gather.h"
#include "../engine/scene/film.h"
#include "../engine/scene/measure.h"
#include "../engine/scene/moves.h"
#include "test.h"

namespace {
struct Block { std::string file; int line; std::string lang, text; };
struct Entry { std::string key, value; };

std::vector<std::string> manuals() {                                          // 給代理人和人看的每一份文件
    std::vector<std::string> v; std::error_code ec; const std::string root = I2M_ROOT;
    for (auto n : {"AGENTS.md", "README.md"}) v.push_back(joinPath(root, n));
    for (auto n : {"docs/skills", "docs/tutorial"}) for (auto& e : std::filesystem::recursive_directory_iterator(joinPath(root, n), ec)) if (e.path().extension() == ".md") v.push_back(e.path().string());
    std::sort(v.begin() + 2, v.end()); return v;
}
std::string shortName(const std::string& f) { return f.substr(std::string(I2M_ROOT).size() + 1); }
std::vector<Block> blocks(const std::string& file) {
    std::vector<Block> out; std::string t; CHECK(readFile(file, t), "%s 讀不到", file.c_str()); int ln = 0; bool in = false; Block b;
    for (size_t i = 0; i < t.size();) { size_t e = mmin(t.find('\n', i), t.size()); std::string s = t.substr(i, e - i); i = e + 1; ln++; if (s.rfind("```", 0) == 0) { if (in) out.push_back(b); else b = {file, ln + 1, s.substr(3), ""}; in = !in; } else if (in) b.text += s + "\n"; }
    CHECK(!in, "%s 有一段 ``` 沒有結束", shortName(file).c_str()); return out;
}
// 最外層切成一項一項：「"名字": 值」或單獨一個 { … }；項目之間的逗號和 // 註解可有可無
bool split(const std::string& t, std::vector<Entry>& out) {
    size_t i = 0; auto gap = [&](bool comma) { while (i < t.size()) { if (isspace((unsigned char)t[i]) || (comma && t[i] == ',')) i++; else if (t[i] == '/' && i + 1 < t.size() && t[i + 1] == '/') i = mmin(t.find('\n', i), t.size()); else break; } };
    auto str = [&] { const size_t a = i++; while (i < t.size() && t[i] != '"') i += t[i] == '\\' ? 2 : 1; i = mmin(i + 1, t.size()); return t.substr(a, i - a); };
    auto value = [&] { const size_t a = i; int d = 0; while (i < t.size()) { const char c = t[i]; if (c == '"') { str(); if (!d) break; continue; } if (c == '/' && i + 1 < t.size() && t[i + 1] == '/') { if (!d) break; i = mmin(t.find('\n', i), t.size()); continue; } if (c == '{' || c == '[') d++; if (c == '}' || c == ']') { if (--d <= 0) { i++; break; } } if (!d && (c == ',' || c == '\n')) break; i++; } return t.substr(a, i - a); };
    for (gap(true); i < t.size(); gap(true)) { Entry e; if (t[i] == '"') { e.key = str(); e.key = e.key.substr(1, e.key.size() - 2); gap(false); if (i >= t.size() || t[i] != ':') return false; i++; gap(false); } else if (t[i] != '{' && t[i] != '[') return false; e.value = value(); if (e.value.empty()) return false; out.push_back(e); }
    return !out.empty();
}
const std::set<std::string> FILM = {"title", "size", "fps", "duration", "reference", "render", "sky", "fog", "grade", "wind", "ground", "materials", "models", "place", "scatter", "paths", "actors", "lights", "shots", "explore"};
bool mentions(const std::string& t, const std::string& id) { return t.find("\"" + id + "\"") != std::string::npos || t.find("\"" + id + ".") != std::string::npos; }
// 一組欄位 → 一部完整的影片
Json whole(const std::vector<Entry>& g, std::string* err) {
    Json d = Json::obj(), man = Json::obj(); std::string all; auto parse = [&](const std::string& s) { std::string e; Json j = Json::parse(s, &e); if (!e.empty() && err->empty()) *err = e; return j; };
    d.set("duration", 12); Json models = Json::obj(), actors = Json::arr(), place = Json::arr(), paths = Json::obj(); d.set("ground", Json::obj());
    for (auto& e : g) {
        Json v = parse(e.value); all += e.key + " " + v.dump() + "\n"; const std::string make = v.type == Json::Obj ? v.str("make", "") : "";
        if (e.key.empty()) {
            if (v.has("shots") || v.has("actors") || v.has("ground") || v.has("models") || v.has("sky")) return v;      // 整個檔案
            if (generators().count(make)) models.set("模型" + strf("%zu", models.size()), v); else actors.push(v);
        } else if (e.key == "models") { for (size_t i = 0; i < v.k.size(); i++) models.set(v.k[i], v.a[i]); }
        else if (e.key == "actors") { for (auto& a : v.a) actors.push(a); }
        else if (e.key == "paths") { for (size_t i = 0; i < v.k.size(); i++) paths.set(v.k[i], v.a[i]); }
        else if (e.key == "place") { for (auto& a : v.a) place.push(a); }
        else if (FILM.count(e.key)) d.set(e.key, v);
        else if (generators().count(make)) models.set(e.key, v);
        else man.set(e.key, v);
    }
    auto has = [&](const std::string& id) { for (auto& a : actors.a) if (a.str("id", "") == id) return true; return false; };
    auto add = [&](const char* s) { actors.push(parse(s)); };
    if (!man.k.empty()) { man.set("id", "阿明"); man.set("make", "human"); if (!man.has("path") && !man.has("at")) { man.set("at", parse("[0, 0]")); if (!man.has("turn")) man.set("turn", 180); } actors.push(man); }
    // 這一段提到、但沒有寫出來的人、馬、東西、路線：補上配角
    if (mentions(all, "阿明") && !has("阿明")) add(R"({ "id": "阿明", "make": "human", "at": [0, 0], "turn": 180, "hairStyle": "none" })");
    if (mentions(all, "小美") && !has("小美")) add(R"({ "id": "小美", "make": "human", "at": [0.4, 1.3], "hairStyle": "none" })");
    if (mentions(all, "紳士") && !has("紳士")) add(R"({ "id": "紳士", "make": "human", "at": [0, 0], "turn": 180, "hairStyle": "none" })");      // 教學那一篇的主角
    if (mentions(all, "horse") && !has("horse")) add(R"({ "id": "horse", "make": "horse", "path": "馬站的地方", "start": 4.95, "speed": 0 })"), paths.set("馬站的地方", parse("[[0.35, -6], [0.35, 6]]"));      // 站在阿明的左手邊，頭和他並排
    for (auto n : {"杯子", "車"}) if (mentions(all, n) && !has(n) && all.find("\"at\":\"" + std::string(n)) != std::string::npos) add(strf(R"({ "id": "%s", "make": "prop", "model": "%s", "at": [0.3, 1.0, 0.5] })", n, n).c_str());
    std::string now; for (auto& a : actors.a) now += a.dump(); for (auto& a : place.a) now += a.dump(); if (d.has("scatter")) now += d["scatter"].dump();
    for (const char* k : {"\"model\":", "\"path\":"}) for (size_t i = 0; (i = now.find(k, i)) != std::string::npos;) { i += strlen(k); while (i < now.size() && now[i] == ' ') i++; if (now[i] != '"') continue; const size_t e = now.find('"', i + 1); const std::string n = now.substr(i + 1, e - i - 1); if (k[1] == 'p') { if (!paths.has(n.c_str())) paths.set(n, parse("[[-6, -12], [-2, -6], [0, 0], [1, 6]]")); } else if (!models.has(n.c_str())) models.set(n, parse(R"({ "make": "shape", "parts": [ { "box": [0.1, 0.1, 0.1] } ] })")); }
    if (!models.k.empty()) d.set("models", models);
    if (!actors.a.empty()) d.set("actors", actors);
    if (!paths.k.empty()) d.set("paths", paths);
    const bool none = place.a.empty(); for (size_t i = 0; i < models.k.size() && none; i++) { Json p = Json::obj(); p.set("model", models.k[i]); p.set("at", parse(strf("[%zu, -6]", i * 3))); place.push(p); }      // 沒有擺出來的模型也要真的長一次
    if (!place.a.empty()) d.set("place", place);
    return d;
}
}  // namespace

// 每一段 JSON 都讀得進來、沒有多餘欄位。一份手冊一項（長的再分幾份），才能同時跑：每一段都要真的把人和模型做出來，很花時間
static void manualJson(const std::string& name, int part = 1, int of = 1) {
    const std::string f = joinPath(I2M_ROOT, name); int n = 0, k = 0;
    for (auto& b : blocks(f)) {
        if (b.lang != "json" && b.lang != "jsonc") continue; const std::string at = shortName(f) + strf(":%d", b.line); std::vector<Entry> all; if (!split(b.text, all)) { CHECK(false, "%s 不是 JSON 的樣子", at.c_str()); continue; }
        // 同一個名字出現第二次＝「或者這樣寫」：另外算一組
        std::vector<std::vector<Entry>> gs(1); std::set<std::string> seen; for (auto& e : all) { if (!e.key.empty() && !seen.insert(e.key).second) { gs.push_back({}); seen = {e.key}; } gs.back().push_back(e); }
        for (auto& g : gs) {
            if (k++ % of != part - 1) continue;
            std::string err; Json d = whole(g, &err); CHECK(err.empty(), "%s：%s", at.c_str(), err.c_str()); if (!err.empty()) continue;
            static const bool font = pickFont("", "明體", codesOf("電影院老街茶行"), nullptr) != nullptr; if (!font && std::any_of(g.begin(), g.end(), [](const Entry& e) { return e.value.find("\"text\"") != std::string::npos; })) { LOG("  （這台電腦沒有中文的明體，略過 %s）", at.c_str()); continue; }
            Film F; F.world.simFrom = 0; F.world.simTo = 0.1f; const bool ok = F.open(d, joinPath(I2M_ROOT, "examples/people/film.json")); n++;
            CHECK(ok, "%s（%s）：%s", at.c_str(), g[0].key.c_str(), F.ctx.errors.empty() ? "?" : F.ctx.errors[0].c_str()); CHECK(F.warnings.empty(), "%s（%s）", at.c_str(), g[0].key.c_str()); for (auto& w : F.warnings) LOG("      %s", w.c_str());
        }
    }
    CHECK(n > 0, "%s 沒有找到 JSON", name.c_str());
}
TEST(mj_agents_md_1, "手冊 JSON AGENTS.md（1/2）") { manualJson("AGENTS.md", 1, 2); }
TEST(mj_agents_md_2, "手冊 JSON AGENTS.md（2/2）") { manualJson("AGENTS.md", 2, 2); }
TEST(mj_docs_skills_motion_skill_md_1, "手冊 JSON docs/skills/motion/SKILL.md（1/4）") { manualJson("docs/skills/motion/SKILL.md", 1, 4); }
TEST(mj_docs_skills_motion_skill_md_2, "手冊 JSON docs/skills/motion/SKILL.md（2/4）") { manualJson("docs/skills/motion/SKILL.md", 2, 4); }
TEST(mj_docs_skills_motion_skill_md_3, "手冊 JSON docs/skills/motion/SKILL.md（3/4）") { manualJson("docs/skills/motion/SKILL.md", 3, 4); }
TEST(mj_docs_skills_motion_skill_md_4, "手冊 JSON docs/skills/motion/SKILL.md（4/4）") { manualJson("docs/skills/motion/SKILL.md", 4, 4); }
TEST(mj_docs_skills_person_skill_md_1, "手冊 JSON docs/skills/person/SKILL.md（1/2）") { manualJson("docs/skills/person/SKILL.md", 1, 2); }
TEST(mj_docs_skills_person_skill_md_2, "手冊 JSON docs/skills/person/SKILL.md（2/2）") { manualJson("docs/skills/person/SKILL.md", 2, 2); }
TEST(mj_docs_skills_person_clothes_md_1, "手冊 JSON docs/skills/person/clothes.md（1/2）") { manualJson("docs/skills/person/clothes.md", 1, 2); }
TEST(mj_docs_skills_person_clothes_md_2, "手冊 JSON docs/skills/person/clothes.md（2/2）") { manualJson("docs/skills/person/clothes.md", 2, 2); }
TEST(mj_docs_skills_person_faces_md, "手冊 JSON docs/skills/person/faces.md") { manualJson("docs/skills/person/faces.md"); }
TEST(mj_docs_skills_person_parts_md, "手冊 JSON docs/skills/person/parts.md") { manualJson("docs/skills/person/parts.md"); }
TEST(mj_docs_skills_scene_skill_md, "手冊 JSON docs/skills/scene/SKILL.md") { manualJson("docs/skills/scene/SKILL.md"); }
TEST(mj_docs_skills_scene_pieces_md_1, "手冊 JSON docs/skills/scene/pieces.md（1/4）") { manualJson("docs/skills/scene/pieces.md", 1, 4); }
TEST(mj_docs_skills_scene_pieces_md_2, "手冊 JSON docs/skills/scene/pieces.md（2/4）") { manualJson("docs/skills/scene/pieces.md", 2, 4); }
TEST(mj_docs_skills_scene_pieces_md_3, "手冊 JSON docs/skills/scene/pieces.md（3/4）") { manualJson("docs/skills/scene/pieces.md", 3, 4); }
TEST(mj_docs_skills_scene_pieces_md_4, "手冊 JSON docs/skills/scene/pieces.md（4/4）") { manualJson("docs/skills/scene/pieces.md", 4, 4); }
TEST(mj_docs_skills_walkin_skill_md, "手冊 JSON docs/skills/walkin/SKILL.md") { manualJson("docs/skills/walkin/SKILL.md"); }
TEST(mj_docs_tutorial_readme_md_1, "手冊 JSON docs/tutorial/README.md（1/2）") { manualJson("docs/tutorial/README.md", 1, 2); }
TEST(mj_docs_tutorial_readme_md_2, "手冊 JSON docs/tutorial/README.md（2/2）") { manualJson("docs/tutorial/README.md", 2, 2); }
TEST(mj_all, "手冊 有 JSON 的每一份都有測試") {
    for (auto& f : manuals()) { bool any = false; for (auto& b : blocks(f)) any |= b.lang == "json" || b.lang == "jsonc"; if (!any) continue; const std::string n = "手冊 JSON " + shortName(f); bool has = false; for (auto& t : all()) has |= std::string(t.name).rfind(n, 0) == 0; CHECK(has, "%s", n.c_str()); }
}
// 指令表寫在 cli/main.cpp：{"look", cmdLook, "t size spp quick! …", "說明"}，後面有 ! 的不收值
TEST(manual_cmds, "手冊 提到的指令和選項都真的有") {
    std::string src; CHECK(readFile(joinPath(I2M_ROOT, "cli/main.cpp"), src)); std::map<std::string, std::set<std::string>> cmds; auto words = [](const std::string& s) { std::vector<std::string> v; for (size_t i = 0; i < s.size();) { while (i < s.size() && isspace((unsigned char)s[i])) i++; size_t e = i; bool q = false; while (e < s.size() && (q || !isspace((unsigned char)s[e]))) { if (s[e] == '"' || s[e] == '\'') q = !q; e++; } if (e > i) v.push_back(s.substr(i, e - i)); i = e; } return v; };
    for (size_t i = src.find("CMDS[]"); (i = src.find("\n    {\"", i)) != std::string::npos;) { i += 7; size_t e = src.find('"', i); std::string nm = src.substr(i, e - i); size_t a = src.find('"', e + 1), z = src.find('"', a + 1); for (auto& w : words(src.substr(a + 1, z - a - 1))) cmds[nm].insert(w.back() == '!' ? w.substr(0, w.size() - 1) : w); cmds[nm].insert("help"); i = z; }
    CHECK(cmds.size() >= 13 && cmds["look"].count("spp"), "指令表讀不出來（%zu 個）", cmds.size()); int n = 0;
    for (auto& f : manuals()) for (auto& b : blocks(f)) if (b.lang == "sh") {
        int ln = b.line - 1; for (size_t i = 0; i < b.text.size();) {
            size_t e = b.text.find('\n', i); std::string s = b.text.substr(i, e - i); i = e + 1; ln++; const std::string at = shortName(f) + strf(":%d", ln); auto w = words(s.substr(0, mmin(s.find(" #"), s.size()))); size_t k = 0; while (k < w.size() && w[k] != "img2movie" && w[k] != "./build/img2movie") k++; if (k + 1 >= w.size()) continue;
            const std::string c = w[k + 1]; if (c == "指令" || c == "-h" || c[0] == '-') continue; n++; CHECK(cmds.count(c), "%s：沒有「%s」這個指令", at.c_str(), c.c_str()); if (!cmds.count(c)) continue;
            for (size_t q = k + 2; q < w.size(); q++) { std::string o = w[q]; while (!o.empty() && (o[0] == '[' || o[0] == '(')) o = o.substr(1); if (o.rfind("--", 0) != 0) continue; o = o.substr(2); o = o.substr(0, o.find_first_of("=])")); CHECK(cmds[c].count(o), "%s：%s 沒有 --%s", at.c_str(), c.c_str(), o.c_str()); }
        }
    }
    CHECK(n > 15, "只找到 %d 行", n);
}
TEST(manual_links, "手冊 連結和提到的檔案都在") {
    const std::string root = I2M_ROOT; int n = 0;
    for (auto& f : manuals()) {
        std::string t; readFile(f, t); const std::string dir = f.substr(0, f.rfind('/'));
        for (size_t i = 0; (i = t.find("](", i)) != std::string::npos;) { i += 2; size_t e = t.find(')', i); std::string u = t.substr(i, e - i); u = u.substr(0, u.find('#')); if (u.empty() || u.find("://") != std::string::npos) continue; n++; CHECK(std::filesystem::exists(joinPath(dir, u)), "%s：連結 %s 不存在", shortName(f).c_str(), u.c_str()); }
        // `examples/…`、`docs/…` 這些用反引號寫的路徑（films/ 只有 ruins 是真的，其他是舉例）
        for (size_t i = 0; (i = t.find('`', i)) != std::string::npos;) { size_t e = t.find('`', i + 1); if (e == std::string::npos) break; std::string u = t.substr(i + 1, e - i - 1); i = e + 1; bool ours = false; for (auto p : {"examples/", "docs/", "assets/", "engine/", "cli/", "web/", "tools/", "tests/", "films/ruins"}) ours |= u.rfind(p, 0) == 0; if (!ours || u.find_first_of(" \n*<…{") != std::string::npos || u.find("名字") != std::string::npos) continue; n++; CHECK(std::filesystem::exists(joinPath(root, u)), "%s：沒有 %s", shortName(f).c_str(), u.c_str()); }
    }
    CHECK(n > 20, "只找到 %d 個", n);
}
TEST(manual_heads, "手冊 每份 skill 開頭都有名字和什麼時候用") {
    std::error_code ec; int n = 0; for (auto& e : std::filesystem::directory_iterator(joinPath(I2M_ROOT, "docs/skills"), ec)) {
        if (!e.is_directory()) continue; const std::string f = (e.path() / "SKILL.md").string(), nm = e.path().filename().string(); std::string t; CHECK(readFile(f, t), "%s 沒有 SKILL.md", nm.c_str()); n++; const size_t z = t.find("\n---", 4); const std::string h = t.substr(0, mmin(z, t.size()));
        CHECK(t.rfind("---\n", 0) == 0 && z != std::string::npos, "%s 開頭沒有 --- 區塊", nm.c_str()); CHECK(h.find("\nname: " + nm + "\n") != std::string::npos, "%s 的 name 要和資料夾一樣", nm.c_str()); const size_t d = h.find("\ndescription: "); CHECK(d != std::string::npos && h.size() - d > 80, "%s 的 description 太短", nm.c_str()); CHECK(t.size() < 24000, "%s 太長了（%zu 位元組）：細節放到另一個檔案", nm.c_str(), t.size());
    }
    CHECK(n >= 1);
}

TEST(camera_solve, "對鏡頭 圖上量幾樣東西就算得出鏡頭；量到的決定不了視角時會說") {
    struct T { f32 h, p, f; }; for (auto t : {T{1.62f, 2, 38}, T{2.6f, 16, 33}, T{1.2f, -4, 55}, T{9, 35, 45}}) for (int mode = 0; mode < 4; mode++) {
        MeasuredCam c, o; c.high = t.h; c.pitch = t.p; c.fov = t.f; Measure q; q.w = 1280; q.h = 970; const f32 z0 = t.h / tanf((t.p + t.f * 0.42f) * DEG); auto px = [&](Vec3 v, f32* x, f32* y) { CHECK(project(c, q.w, q.h, v, x, y)); };
        for (auto v : {Vec3(-0.3f, 1.2f, 1.7f), Vec3(0.4f, t.p > 20 ? 1.6f : 3, 1.7f), Vec3(0.9f, 2, 2.05f)}) { Measure::Thing a; a.tall = v.z; f32 d; px(Vec3(v.x * t.h, 0, -v.y * z0), &a.x, &a.foot); px(Vec3(v.x * t.h, v.z, -v.y * z0), &d, &a.top); q.things.push_back(a); }
        if (mode == 1 || mode == 2) { Measure::Quad s; s.square = mode == 1; const f32 a = 0.5f * t.h; const Vec3 u(1.6f * a, 0, -0.4f * a), n = Vec3(u.z, 0, -u.x) * (mode == 1 ? 1 : 1.5f), v0(-a, 0, -z0 * 1.3f); int i = 0; for (auto v : {v0, v0 + u, v0 + u + n, v0 + n}) px(v, &s.x[i], &s.y[i]), i++; q.quads.push_back(s); }
        if (mode == 3) { Measure::Gap g; g.len = z0; px(Vec3(0, 0, -z0 * 1.2f), &g.x0, &g.y0); px(Vec3(0, 0, -z0 * 2.2f), &g.x1, &g.y1); q.gaps.push_back(g); }
        std::string e; CHECK(solveCamera(q, &o, &e), "%s", e.c_str()); const std::string at = strf("高 %.1f 低頭 %.0f fov %.0f、第 %d 種量法", t.h, t.p, t.f, mode);
        if (mode == 0) { CHECK(o.dFov > 5, "%s：只有站直的東西，應該要說視角不準（說 ±%.1f）", at.c_str(), o.dFov); continue; }      // 站直的東西：多高只跟鏡頭高度和地平線有關，視角怎麼寫都對得上
        CHECK(fabsf(o.high / t.h - 1) < 0.03f && fabsf(o.pitch - t.p) < 0.4f && fabsf(o.fov - t.f) < 1.2f, "%s：算成 高 %.2f 低頭 %.1f fov %.1f", at.c_str(), o.high, o.pitch, o.fov); Vec3 g; CHECK(groundAt(o, q.w, q.h, q.things[0].x, q.things[0].foot, &g) && len(g - Vec3(-0.3f * t.h, 0, -1.2f * z0)) < 0.04f * z0 && fabsf(tallAt(o, q.w, q.h, q.things[2]) - 2.05f) < 0.05f, "%s：東西的位置或高度不對", at.c_str());
    }
}

// 內建片段兩兩接起來：腳站的地方不一樣時，要抬起來跨過去，不是貼著地滑過去
TEST(take_steps, "動作 兩段接起來，腳是跨過去的；走路的片段停在正前方") {
    GenCtx c; BodyShape b; b.build(c, J(R"({"height":1.72,"seed":5,"body":{"sex":"male"}})"), "p"); Skeleton sk; b.skeleton(sk); World w; const f32 TOE = sk.b[HB_TOEL].at.y; int far_ = 0, n = 0; f32 worst = 0;
    auto toes = [&](const Take& T, f32 t, Vec3* o) { Take::Frame s; T.at(t, s); Xf x[30]; for (int j = 0; j < 30; j++) { const int p = sk.b[(size_t)j].parent; x[j] = p < 0 ? Xf(s.hip, s.q[0]) : Xf(x[p].pt(sk.b[(size_t)j].at - sk.b[(size_t)p].at), norm(x[p].q * s.q[j])); } o[0] = x[HB_TOEL].p + s.fix[0]; o[1] = x[HB_TOER].p + s.fix[1]; };
    struct C { const char* n; f32 L; }; for (auto p : {C{"idle", 8}, C{"talk", 8}, C{"wave", 5}, C{"clap", 5}, C{"dance", 8}, C{"pickup", 6}, C{"stroll", 8}, C{"walk", 8}}) for (auto q : {"idle", "talk", "wave", "bow", "pickup", "stroll", "walk"}) {
        w.duration = p.L + 2; const f32 t0 = p.L - 0.4f; Take T; CHECK(T.load(c, J(strf("{\"motion\":[{\"t\":0,\"clip\":\"%s\"},{\"t\":%g,\"clip\":\"%s\"}]}", p.n, t0, q).c_str()), w, sk, "x")); f32 run[2] = {}, best = 0; Vec3 a[2]; toes(T, t0 - 0.2f, a);
        for (int i = 1; i <= 34; i++) { Vec3 e[2]; toes(T, t0 - 0.2f + (f32)i / 24, e); for (int m = 0; m < 2; m++) { const f32 v = len(xz(e[m] - a[m])); run[m] = e[m].y < TOE + 0.03f && v * 24 > 0.12f && v * 24 < 1.5f ? run[m] + v : 0; best = mmax(best, run[m]); a[m] = e[m]; } } n++; far_ += best > 0.09f; worst = mmax(worst, best); CHECK(best < 0.14f, "%s → %s：腳貼著地滑了 %.0f 公分", p.n, q, best * 100);
    }
    CHECK(far_ <= 2, "%d 對裡有 %d 對滑超過 9 公分（最多 %.0f 公分）", n, far_, worst * 100);
    for (auto p : {C{"stroll", 8}, C{"walk", 8}, C{"run", 5}}) { w.duration = p.L; Take T; CHECK(T.load(c, J(strf("{\"motion\":\"%s\"}", p.n).c_str()), w, sk, "x")); Take::Frame a, e; T.at(0, a); T.at(p.L, e); CHECK(fabsf(e.mid.x - a.mid.x) < 0.1f && a.mid.z - e.mid.z > 5, "%s 停在 右 %.2f、前 %.2f", p.n, e.mid.x - a.mid.x, a.mid.z - e.mid.z); }
}

// 從走到一半開始、走到某個地方停、停下來轉個方向
TEST(take_place, "動作 往 turn 的方向走；arrive 停在 at；只寫 turn 就在原地轉過去") {
    GenCtx c; BodyShape b; b.build(c, J(R"({"height":1.5,"seed":5})"), "p"); Skeleton sk; b.skeleton(sk); World w; w.duration = 12; auto yaw = [](const Take::Frame& s) { return s.yaw / DEG; };
    for (const char* n : {"walk", "stroll"}) for (f32 from : {0.f, 2.f, 3.f, 4.f, 5.f, 6.f, 6.5f}) {
        Take T; CHECK(T.load(c, J(strf("{\"motion\":[{\"clip\":\"%s\",\"from\":%g}]}", n, from).c_str()), w, sk, "x")); Take::Frame a, e; T.at(0, a); T.at(8 - from, e); const f32 side = e.mid.x - a.mid.x, go = a.mid.z - e.mid.z; CHECK(go > 0.35f && fabsf(side) < go * 0.12f + 0.05f, "%s 從第 %g 秒：往前 %.2f、歪了 %.2f 公尺", n, from, go, side);
        Take A; CHECK(A.load(c, J(strf("{\"motion\":[{\"clip\":\"%s\",\"from\":%g,\"at\":[2,1],\"turn\":90,\"arrive\":true},{\"t\":%g,\"clip\":\"idle\",\"loop\":true}]}", n, from, 8 - from).c_str()), w, sk, "x")); A.at(0, a); A.at(11, e); CHECK(len(xz(e.mid) - Vec3(2, 0, -1)) < 0.18f, "%s 從第 %g 秒：應該停在 [2, 1]，停在 [%.2f, %.2f]", n, from, e.mid.x, -e.mid.z); CHECK(fabsf(len(xz(e.mid - a.mid)) - hypotf(side, go)) < 0.15f, "走的長度不變");
    }
    Take T; CHECK(T.load(c, J(R"({"motion":[{"clip":"walk","from":5},{"t":3.2,"clip":"idle","turn":70,"loop":true}]})"), w, sk, "x")); Take::Frame a, e; T.at(3, a); T.at(8, e); const f32 d = yaw(e) - yaw(a); CHECK(len(xz(e.mid - a.mid)) < 0.2f, "轉身的時候整個人移動了 %.2f 公尺", len(xz(e.mid - a.mid))); CHECK(d > 50 && d < 85, "應該轉 70 度左右，轉了 %.0f 度", d);
    const size_t bad = c.errors.size(); Take Q; Q.load(c, J(R"({"motion":[{"clip":"idle"},{"t":3,"clip":"walk","arrive":true}]})"), w, sk, "x"); CHECK(c.errors.size() == bad + 1 && c.errors.back().find("一起寫 at") != std::string::npos, "少寫 at 要說");
}

// 一整段照影片的座標做的動作：rig.py 的 placing 算出來的 turn，要和引擎擺正的規則一致，不然走到底會差幾十公分（餐廳的媽媽曾經因此站在妹妹身上）
TEST(take_placing, "動作 餐廳四個人的片段：照 placing.json 放，走到哪裡和片段自己的座標一樣") {
    GenCtx c; BodyShape b; b.build(c, J(R"({"height":1.7})"), "p"); Skeleton sk; b.skeleton(sk); World w; w.duration = 13; w.dir = joinPath(I2M_ROOT, "films/restaurant"); std::string s, e; CHECK(readFile(joinPath(w.dir, "motion/placing.json"), s), "讀不到 placing.json"); const Json P = Json::parse(s.c_str(), &e);
    const f32 LR = (sk.b[0].at.y - HUMAN_SOLE) / 1.010f;
    for (const char* n : {"girl", "mom", "grandpa", "dad"}) {
        std::string raw; CHECK(readFile(joinPath(w.dir, std::string("motion/") + n + "/root_positions.f32"), raw), "讀不到 %s", n); const f32* r = (const f32*)raw.data(); auto at = [&](f32 t) { const size_t i = (size_t)(t * 30) * 3; return Vec3(-r[i], 0, -r[i + 2]) * LR; };
        Take T; CHECK(T.load(c, J(strf("{\"motion\":\"motion/%s\"}", n).c_str()), w, sk, "x")); const Quat turn = qy(P[n].f("turn", 0) * DEG); Take::Frame a, f; T.at(1, a);
        for (f32 t : {3.f, 6.f, 9.f, 12.5f}) { T.at(t, f); const f32 off = dist(xz(rot(turn, f.hip - a.hip)), at(t) - at(1)); CHECK(off < 0.06f, "%s 第 %g 秒：差 %.0f 公分", n, t, off * 100); }
    }
}

// ── check --motion：該抓的抓得到，好的動作不亂報
static std::string moves(const char* s) { Film F; F.world.simFrom = 0; F.world.simTo = 0.1f; CHECK(F.open(J(s), joinPath(tmpDir(), "moves.json")), "%s", F.ctx.errors.empty() ? "?" : F.ctx.errors[0].c_str()); int n = 0; std::string a; for (auto& x : checkMoves(F, &n)) a += x + "\n"; CHECK(n >= 1, "沒有量到人"); return a; }
#define HAS(txt, w) do { const std::string q = txt; CHECK(q.find(w) != std::string::npos, "應該要說「%s」，結果：%s", w, q.empty() ? "什麼都沒說" : q.c_str()); } while (0)
TEST(moves_good, "動作檢查 好的動作不亂報") {
    for (auto s : {R"("at":[0,0],"motion":[{"t":0,"clip":"walk","from":3},{"t":5,"clip":"wave"},{"t":9.5,"clip":"idle","loop":true}])", R"("path":"p","motion":"stroll","speed":1.1)", R"("at":[0,0],"motion":"dance")", R"("at":[0,0],"motion":"clap")", R"("at":[0,0],"pose":"sit")"}) {
        const std::string q = moves(strf(R"({"duration":11,"ground":{},"paths":{"p":[[0,0],[2,-5],[-1,-10],[0,-18]]},"actors":[{"id":"a","make":"human","height":1.7,"hairStyle":"none",%s}]})", s).c_str()); CHECK(q.empty(), "%s → %s", s, q.c_str());
    }
}
TEST(moves_bad, "動作檢查 跳一下、打滑、懸空、穿過去都抓得到") {
    auto one = [](const char* s, const char* more = "") { return moves(strf(R"({"duration":8,"ground":{"noise":0},"paths":{"p":[[0,0],[0,-20]]},"actors":[{"id":"a","make":"human","height":1.7,"hairStyle":"none",%s}]%s})", s, more).c_str()); };
    HAS(one(R"("at":[0,0],"motion":[{"t":0,"clip":"idle"},{"t":3,"clip":"dance","from":4,"blend":0}])"), "第 3.0 秒左手突然跳了");
    HAS(one(R"("at":[0,0],"motion":[{"t":0,"clip":"idle"},{"t":3,"clip":"idle","at":[3,0]}])"), "整個人用每秒");
    HAS(one(R"("at":[0,0],"pose":[{"t":0,"base":"stand"},{"t":3,"base":"stand","move":[0,0,0.9]}])"), "貼著地滑了");
    HAS(one(R"("at":[0,0.8,0],"motion":"idle")"), "兩隻腳都懸空");
    HAS(one(R"("at":[0,0],"motion":"idle","hands":{"right":{"at":[0.02,1.05,0.02]}})"), "右手穿進身體");
    HAS(one(R"("at":[-6,0],"turn":-90,"motion":"run")"), "還離地");                                     // 跑的片段第 5 秒播完，一隻腳還在空中
    HAS(one(R"("path":"p","motion":"walk","speed":1.3)", R"(,"models":{"箱子":{"make":"shape","parts":[{"box":[2,2,0.5],"at":[0,1,0]}]}},"place":[{"model":"箱子","at":[0,-5]}])"), "從「箱子」裡面穿過去");
    HAS(moves(R"({"duration":3,"ground":{},"actors":[{"id":"a","make":"human","hairStyle":"none","at":[0,0],"motion":"idle"},{"id":"b","make":"human","hairStyle":"none","at":[0.1,0],"motion":"idle"}]})"), "疊在一起");
}

// 兩個人的身體疊在一起：單張圖上常常被擋住看不出來，走進去就很明顯。手碰到對方不算（牽手、搭肩、擁抱、扶著）
static std::string crowd(std::initializer_list<std::pair<const char*, const char*>> all) {      // 一部小片子裡放好幾組，一組離一組 10 公尺
    std::string s = R"({"duration":4,"ground":{"noise":0},"paths":{"直":[[0,0],[0,-20]],"橫":[[4,0],[16,0]],"牽":[[-10,0],[-10,-20]],"騎":[[-20,0],[-20,-20]]},"actors":[)"; int n = 0;
    for (auto& a : all) s += std::string(n++ ? "," : "") + "{\"id\":\"" + a.first + "\"," + a.second + "}"; return moves((s + "]}").c_str());
}
#define MAN R"("make":"human","height":1.75,"body":{"sex":"male"},"hairStyle":"none","motion":"idle",)"
#define WOMAN R"("make":"human","height":1.62,"hairStyle":"none","motion":"idle",)"
#define KID R"("make":"human","hairStyle":"none","motion":"idle",)"
TEST(moves_overlap, "動作檢查 兩個人、人和馬的身體疊在一起要說，寫出是誰、第幾秒、幾公分") {
    const std::string said = crowd({{"前", MAN R"("at":[0,10])"}, {"後", WOMAN R"("at":[0,10.24])"}, {"左", MAN R"("at":[10,10])"}, {"右", WOMAN R"("at":[10.24,10])"}, {"斜一", MAN R"("at":[20,10])"}, {"斜二", WOMAN R"("at":[19.83,9.83],"turn":90)"},
        {"面對", MAN R"("at":[30,10])"}, {"對面", WOMAN R"("at":[30,9.86],"turn":180)"}, {"爸爸", MAN R"("at":[40,10])"}, {"孩子", KID R"("body":{"age":6},"at":[40.03,9.98])"},      // 差 24 公分的三種站法、面對面差 14 公分；小孩站在大人的兩腿中間
        {"站著", MAN R"("at":[10,0])"}, {"路人", R"("make":"human","height":1.7,"hairStyle":"none","path":"橫","start":4,"speed":1,"motion":"walk")"}, {"肚子裡", WOMAN R"("at":[0.05,-5.1])"}, {"馬", R"("make":"horse","path":"直","start":5,"speed":0.01)"}});
    for (const char* w : {"前、後：第 0.0–4.0 秒", "左、右：第 0.0–4.0 秒", "斜一、斜二：第 0.0–4.0 秒", "面對、對面：第 0.0–4.0 秒", "爸爸、孩子：第 0.0", "站著、路人：第 1.", "肚子裡、馬：第 0.0", "疊在一起", "中心只離 24 公分"}) HAS(said, w);
}
TEST(moves_close, "動作檢查 擁抱、並肩、扶著、小孩靠著大人、騎馬、牽馬：本來就靠得近，不亂報") {
    const std::string said = crowd({{"擁抱一", MAN R"("at":[0,10])"}, {"擁抱二", WOMAN R"("at":[0,9.74],"turn":180)"}, {"並肩一", MAN R"("at":[10,10])"}, {"並肩二", WOMAN R"("at":[10.4,10])"}, {"扶著一", MAN R"("at":[20,10])"}, {"扶著二", WOMAN R"("at":[20.33,10.1])"},
        {"大人", MAN R"("at":[30,10])"}, {"抱著腿的小孩", KID R"("body":{"age":4},"at":[30,9.76],"turn":180)"}, {"牽馬的", R"("make":"human","height":1.7,"hairStyle":"none","path":"牽","side":-0.55,"start":5.3,"speed":1.1,"motion":"walk")"}, {"馬一", R"("make":"horse","path":"牽","start":5,"speed":1.1)"},
        {"馬二", R"("make":"horse","path":"騎","start":5,"speed":1.1)"}, {"騎馬的", R"("make":"human","height":1.7,"hairStyle":"none","on":"馬二","at":[0,0,0.02],"seat":1.44,"pose":{"base":"sit","RightLeg":[26,0,20],"LeftLeg":[26,0,-20]})"}});
    CHECK(said.find("疊在一起") == std::string::npos, "%s", said.c_str());
}
#undef MAN
#undef WOMAN
#undef KID

TEST(cloth_color, "材質 布料只寫 color，織紋的第二個顏色跟著變") {
    const auto M = stdMaterials(); auto get = [&](const char* j, const char* from) { return parseMaterial(Json::parse(j), M.at(from)); };
    for (const char* c : {"cotton", "denim", "knit", "felt", "silk", "cloth"}) { const Material m = get(R"({"color":[0.2,0.1,0.05]})", c); CHECK(m.base2.x <= 0.2f && m.base2.x > 0.08f && fabsf(m.base2.y / m.base2.x - 0.5f * M.at(c).base2.y / M.at(c).base2.x) < 1e-3f, "%s：第二個顏色 %.3f %.3f %.3f", c, m.base2.x, m.base2.y, m.base2.z); }
    CHECK(get(R"({"color":[0.2,0.1,0.05],"color2":[0.5,0.5,0.5]})", "cotton").base2.x == 0.5f, "自己寫了 color2 就照寫的"); CHECK(get(R"({"color":[0.2,0.1,0.05]})", "wood").base2.x == M.at("wood").base2.x, "本來就有顏色的材質不動");
}

TEST(ground_none, "地面 影片沒寫 ground：腳踩在看得到的地板上，不會被沒畫出來的地形墊高") {
    Film F; F.world.useCache = false; F.world.simTo = 0.1f; const char* film = R"({"duration":1,"place":[{"id":"地","model":{"make":"shape","parts":[{"box":[300,0.2,300]}]},"at":[0,-0.1,0],"floor":true}]%s})";
    CHECK(F.open(Json::parse(strf(film, "")), I2M_ROOT), "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來"); f32 top = 0; for (f32 r = 0; r < 120; r += 3) for (int k = 0; k < 8; k++) top = mmax(top, F.world.floor(r * cosf(k * PI / 4), r * sinf(k * PI / 4), 0.15f)); CHECK(top < 1e-3f, "板子在 0 公尺，腳踩到 %.3f 公尺高", top);
    Film H; H.world.useCache = false; H.world.simTo = 0.1f; CHECK(H.open(Json::parse(strf(film, ",\"ground\":{}")), I2M_ROOT), "讀不進來"); CHECK(H.world.floor(60, 0, 3) > 1, "自己寫了 ground 的，遠處照樣有小丘");
}

TEST(place_repeat, "擺放 place 的 repeat：排成一片、一圈，貼著地面，每一份是獨立的一件") {
    Film F; F.world.useCache = false; F.world.simTo = 0.1f;
    CHECK(F.open(Json::parse(R"({"duration":1,"ground":{"noise":0.3,"hillHeight":0},"models":{"箱":{"make":"shape","parts":[{"box":[0.4,0.2,0.4]}]}},"place":[
        {"id":"磚","model":"箱","at":[-3,-4],"turn":10,"repeat":{"count":4,"step":[0.5,0,0],"rows":3,"rowStep":[0,0,0.6]}}, {"id":"椅","model":"箱","at":[2,0.5,0],"turn":0,"repeat":{"ring":4,"radius":1}}, {"id":"一個","model":"箱","at":[0,0,3]}]})"), I2M_ROOT), "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來");
    CHECK(F.warnings.empty(), "有沒用到的欄位：%s", F.warnings.size() ? F.warnings[0].c_str() : ""); std::vector<const Film::Item*> a, b; for (auto& i : F.items) { if (i.id == "磚") a.push_back(&i); if (i.id == "椅") b.push_back(&i); }
    CHECK(a.size() == 12 && b.size() == 4 && F.items.size() == 1 + 12 + 4 + 1, "%zu %zu %zu", a.size(), b.size(), F.items.size()); if (a.size() != 12 || b.size() != 4) return;
    for (int w = 0; w < 3; w++) for (int k = 0; k < 4; k++) { const auto& i = *a[(size_t)(w * 4 + k)]; const Vec3 p = i.xf.col(3); CHECK(len(xz(p) - Vec3(-3 + 0.5f * (f32)k, 0, -4 + 0.6f * (f32)w)) < 1e-4f && fabsf(p.y - F.ground.height(p.x, p.z)) < 1e-4f && i.model == a[0]->model, "第 %d 排第 %d 個在 %.2f %.2f %.2f", w, k, p.x, p.y, p.z); }
    CHECK(a[0]->seed != a[5]->seed && a[1]->seed != a[4]->seed, "每一份的紋路要不一樣"); for (int k = 0; k < 4; k++) { const Vec3 p = b[(size_t)k]->xf.col(3), f = b[(size_t)k]->xf.dir(Vec3(0, 0, -1)); CHECK(fabsf(len(p - Vec3(2, 0.5f, 0)) - 1) < 1e-4f && len(norm(p - Vec3(2, 0.5f, 0)) - f) < 1e-3f, "一圈的第 %d 個：正面朝外", k); }
    CHECK(F.items.back().xf.col(3).z == 3, "沒寫 repeat 的還是一個");
}

TEST(bake_front, "顯示卡 烘光 空曠的平地上、箱子裡的光點：知道自己在外面還是在實心的東西裡面") {
    Film F; F.world.useCache = false; F.world.simTo = 0.1f;
    CHECK(F.open(Json::parse(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":60,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"箱":{"make":"shape","material":"灰","parts":[{"box":[2,2,2]}]}},"place":[{"model":"箱","at":[8,1.5,0],"turn":30}],"shots":[{"from":0,"to":1,"at":[0,1,5],"look":[0,1,0],"fov":40}]})"), I2M_ROOT), "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來");
    Renderer R; std::string e; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return; } Stage S; if (!S.attach(R, F, &e)) { CHECK(false, "%s", e.c_str()); return; } R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); S.frame(0); RenderOpt ro; ro.bounces = 3;
    std::vector<BakePoint> p(3); p[0].mode = 1; p[0].p = Vec3(0, 1, 0); p[1].mode = 1; p[1].p = Vec3(8, 1.5f, 0); p[2].p = Vec3(0, 1, 0); p[2].n = Vec3(1, 0, 0); std::vector<BakeLight> b; R.bake(p, 256, b, ro);
    auto lum = [](Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }; const f32 all = lum(b[0].c[0]), up = lum(b[0].c[2]) / all;      // 上半球是天空（1）、下半球是地面反上來的（反照率 0.5 上下）
    CHECK(b[0].inside < 0.02f && b[2].inside < 0.02f, "空曠的地方：%.0f%%、%.0f%% 的光線以為自己在東西裡面", b[0].inside * 100, b[2].inside * 100); CHECK(b[1].inside > 0.95f, "箱子裡面：只有 %.0f%% 知道", b[1].inside * 100);
    CHECK(all > 0.55f && all < 0.95f && up > 0.1f && up < 1.0f, "空曠的地方平均 %.2f（該在 0.55–0.95）、偏上 %.2f（該在 0.1–1.0）", all, up);
}
// 放很多次的東西不存自己的光，查空間裡的光點再乘校正。這些點上，瀏覽器的亮度是影片的幾成（由小排到大）
static std::vector<f32> gridVsFilm(Film& F, const LiveSrc& S, const std::vector<BakePoint>& p, const std::vector<f32>& cal) {
    Renderer R; Stage St; std::string e; if (!R.init(&e) || !St.attach(R, F, &e)) return {}; R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = 3; std::vector<BakeLight> b; R.bake(p, 256, b, ro);
    auto lum = [](Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }; std::vector<f32> q; for (size_t i = 0; i < p.size(); i++) { Vec3 l[4]; S.sample(p[i].p, l); q.push_back(lum(liveIrr(l, p[i].n)) * cal[i] / lum(b[i].c[0])); } std::sort(q.begin(), q.end()); return q;
}
static bool bakeScene(const char* json, Film& F, LiveSrc& S) {      // false：這台沒有顯示卡，跳過
    F.world.useCache = false; F.world.simTo = 0.1f; CHECK(F.open(Json::parse(json), I2M_ROOT), "%s", F.ctx.errors.size() ? F.ctx.errors[0].c_str() : "讀不進來"); LiveGather o; o.rays = 128; std::string e; { Renderer R; if (!R.init(&e)) { LOG("  （跳過：%s）", e.c_str()); return false; } }
    viewLive(F, S); gatherLive(F, S, o); const WalkMap W = walkLive(F, S); focusLive(F, S, W, o); const bool ok = bakeLive(F, S, o, &e); CHECK(ok, "%s", e.c_str()); return ok;
}
TEST(bake_paving, "顯示卡 擺很多份的鋪面：看得到的那一面在瀏覽器裡和影片一樣亮，不會被石縫裡的暗處拖下去，也沒有一塊一塊的暗") {
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":60,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"石塊":{"make":"shape","material":"灰","parts":[{"box":[0.46,0.16,0.26],"round":0.03}]}},"place":[{"model":"石塊","at":[-2.64,0.05,-2.66],"repeat":{"count":12,"step":[0.48,0,0],"rows":20,"rowStep":[0,0,0.28]}}],"shots":[{"from":0,"to":1,"at":[0,1.6,4],"look":[0,0,0],"fov":40}]})", F, S)) return;
    std::vector<BakePoint> p; std::vector<f32> cal; Rng r(5); for (auto& i : S.items) if (const Vec3 c = i.xf.col(3); S.models[i.model].name == "石塊" && fabsf(c.x) < 2 && fabsf(c.z) < 2) for (int k = 0; k < 4; k++) { BakePoint b; b.p = c + Vec3(r.range(-0.19f, 0.19f), 0.082f, r.range(-0.09f, 0.09f)); b.n = Vec3(0, 1, 0); p.push_back(b); cal.push_back(i.cal); }
    const std::vector<f32> q = gridVsFilm(F, S, p, cal); f32 a = 0; for (f32 v : q) a += v / (f32)q.size(); CHECK(q.size() > 200, "只找到 %zu 個點", q.size()); if (q.empty()) return;
    CHECK(a > 0.93f && a < 1.07f, "石頭朝上的那一面，瀏覽器平均是影片的 %.2f（校正 %.2f）", a, cal[0]); CHECK(q[0] > 0.82f && q.back() < 1.18f, "石頭朝上的那一面，最暗是影片的 %.2f、最亮 %.2f：有一塊一塊的污漬", q[0], q.back());
}
// 又大又少的東西（房子）自己記光。瀏覽器在這一點會畫多亮：找出這一點在哪個三角形上，內插三個頂點；查光點的就查光點
static f32 drawn(const LiveSrc& S, const LiveSrcItem& t, Vec3 p, Vec3 n) {
    auto lum = [](Vec3 c) { return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f; }; const LiveSrcModel& M = S.models[t.model]; if (!M.lit) { Vec3 l[4]; S.sample(p, l); return lum(liveIrr(l, n)) * t.cal; }
    const Mesh& m = M.solid; f32 best = 1e9f, out = 0; for (size_t i = 0; i < m.idx.size(); i += 3) {
        const u32* I = &m.idx[i]; const Vec3 a = t.xf.pt(m.p[I[0]]), b = t.xf.pt(m.p[I[1]]), c = t.xf.pt(m.p[I[2]]), g = cross(b - a, c - a); const f32 A = dot(g, g); if (A <= 0 || dot(g, n) * (dot(t.xf.nrm(m.n[I[0]]), g) < 0 ? -1.0f : 1.0f) < 0.9f * sqrtf(A)) continue;
        const f32 v = dot(cross(p - a, c - a), g) / A, w = dot(cross(b - a, p - a), g) / A, u = 1 - v - w; if (mmin(u, mmin(v, w)) < -1e-3f) continue; const f32 d = fabsf(dot(p - a, g)) / sqrtf(A); if (d < best) { best = d; const Vec3* L = &S.vert[t.light]; out = lum(L[I[0]] * u + L[I[1]] * v + L[I[2]] * w); } }
    return best < 0.02f ? out : -1;
}
// 每一點：瀏覽器的亮度、影片的亮度（只算反射光和天空光）
static std::vector<std::pair<f32, f32>> housesVsFilm(Film& F, const LiveSrc& S, const std::vector<std::pair<const LiveSrcItem*, BakePoint>>& P) {
    Renderer R; Stage St; std::string e; if (!R.init(&e) || !St.attach(R, F, &e)) return {}; R.resize(64, 64); Camera cam; cam.exposure = 1; R.setCamera(cam); St.frame(0); RenderOpt ro; ro.bounces = 3; std::vector<BakePoint> p; for (auto& q : P) p.push_back(q.second); std::vector<BakeLight> b; R.bake(p, 256, b, ro);
    std::vector<std::pair<f32, f32>> o; for (size_t i = 0; i < p.size(); i++) { const Vec3 c = b[i].c[0]; const f32 d = drawn(S, *P[i].first, p[i].p, p[i].n); if (d >= 0) o.push_back({d, c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f}); } return o;
}
static f32 ratio(const std::vector<std::pair<f32, f32>>& q) { f64 a = 0, b = 0; for (auto& e : q) a += e.first, b += e.second; return b > 0 ? (f32)(a / b) : 0; }
TEST(bake_gaps, "顯示卡 一整排一樣的房子：正面和影片一樣亮，兩棟之間的窄縫也一樣暗") {
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":120,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"房子":{"make":"shape","material":"灰","parts":[{"box":[6,6,9],"at":[0,3,0]}]}},"place":[{"model":"房子","at":[-32.5,0,-10],"repeat":{"count":11,"step":[6.5,0,0]}}],"shots":[{"from":0,"to":1,"at":[0,1.6,4],"look":[0,2,-6],"fov":50}]})", F, S)) return;
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> f, g; Rng r(5); for (auto& i : S.items) if (const Vec3 c = i.xf.col(3); S.models[i.model].name == "房子" && fabsf(c.x) < 14) {
        for (int k = 0; k < 60; k++) { BakePoint b; b.p = c + Vec3(r.range(-2.7f, 2.7f), r.range(0.3f, 5.6f), 4.502f); b.n = Vec3(0, 0, 1); f.push_back({&i, b}); }
        for (int k = 0; k < 60; k++) { const f32 s = k & 1 ? 1.0f : -1.0f; BakePoint b; b.p = c + Vec3(3.002f * s, r.range(0.5f, 4.0f), r.range(2.0f, 4.2f)); b.n = Vec3(s, 0, 0); g.push_back({&i, b}); } }
    const auto a = housesVsFilm(F, S, f), b = housesVsFilm(F, S, g); CHECK(a.size() > 200 && b.size() > 200, "只找到 %zu、%zu 個點", a.size(), b.size()); if (a.empty() || b.empty()) return;
    CHECK(ratio(a) > 0.92f && ratio(a) < 1.08f, "房子的正面，瀏覽器平均是影片的 %.2f", ratio(a)); CHECK(ratio(b) > 0.7f && ratio(b) < 1.4f, "兩棟之間的窄縫，瀏覽器平均是影片的 %.2f：看起來沒有深度", ratio(b));
}
TEST(bake_many, "顯示卡 同一棟房子放三十次：看得到的牆和影片一樣亮，不會跟著看不到的內側和窄縫一起變暗") {      // 房子疊著門板和屋頂，一半以上的面是藏在裡面的；光點格子外圍的那幾棟，隨機抽幾百個點只抽得到幾個看得到的
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":120,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"房子":{"make":"shape","material":"灰","parts":[{"box":[3.5,4,3.5],"at":[0,2,0]},{"box":[1,2,0.1],"at":[0,1,1.75]},{"box":[4,0.2,4],"at":[0,4,0]}]}},"place":[{"model":"房子","at":[-10.5,0,-1],"turn":0},{"model":"房子","at":[-6.3,0,-1],"turn":7},{"model":"房子","at":[-2.1,0,-1],"turn":14},{"model":"房子","at":[2.1,0,-1],"turn":21},{"model":"房子","at":[6.3,0,-1],"turn":28},{"model":"房子","at":[10.5,0,-1],"turn":35},{"model":"房子","at":[-10.5,0,-5.2],"turn":42},{"model":"房子","at":[-6.3,0,-5.2],"turn":49},{"model":"房子","at":[-2.1,0,-5.2],"turn":56},{"model":"房子","at":[2.1,0,-5.2],"turn":63},{"model":"房子","at":[6.3,0,-5.2],"turn":70},{"model":"房子","at":[10.5,0,-5.2],"turn":77},{"model":"房子","at":[-10.5,0,-9.4],"turn":84},{"model":"房子","at":[-6.3,0,-9.4],"turn":91},{"model":"房子","at":[-2.1,0,-9.4],"turn":98},{"model":"房子","at":[2.1,0,-9.4],"turn":105},{"model":"房子","at":[6.3,0,-9.4],"turn":112},{"model":"房子","at":[10.5,0,-9.4],"turn":119},{"model":"房子","at":[-10.5,0,-13.6],"turn":126},{"model":"房子","at":[-6.3,0,-13.6],"turn":133},{"model":"房子","at":[-2.1,0,-13.6],"turn":140},{"model":"房子","at":[2.1,0,-13.6],"turn":147},{"model":"房子","at":[6.3,0,-13.6],"turn":154},{"model":"房子","at":[10.5,0,-13.6],"turn":161},{"model":"房子","at":[-10.5,0,-17.8],"turn":168},{"model":"房子","at":[-6.3,0,-17.8],"turn":175},{"model":"房子","at":[-2.1,0,-17.8],"turn":182},{"model":"房子","at":[2.1,0,-17.8],"turn":189},{"model":"房子","at":[6.3,0,-17.8],"turn":196},{"model":"房子","at":[10.5,0,-17.8],"turn":203}],"explore":{"area":[-8,-8,8,8]},"shots":[{"from":0,"to":1,"at":[0,1.5,7],"look":[0,1,0],"fov":50}]})", F, S)) return;
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> f; Rng r(5); for (auto& i : S.items) if (const Vec3 c = i.xf.col(3); S.models[i.model].name == "房子" && fabsf(c.x) > 10) { CHECK(!S.models[i.model].lit, "這個測試要的是查光點的房子"); for (int k = 0; k < 80; k++) { const f32 a = (f32)(k % 4) * TAU / 4; const Vec3 n(sinf(a), 0, cosf(a)), g = i.xf.dir(n); if (g.x * c.x < 0.7f * fabsf(c.x)) continue; BakePoint b; b.p = i.xf.pt(n * 1.752f + Vec3(n.z, 0, -n.x) * r.range(-1.5f, 1.5f) + Vec3(0, r.range(2.2f, 3.6f), 0)); b.n = g; f.push_back({&i, b}); } }
    const auto a = housesVsFilm(F, S, f); CHECK(a.size() > 100, "只找到 %zu 個點", a.size()); if (a.empty()) return; CHECK(ratio(a) > 0.8f && ratio(a) < 1.25f, "最外面兩排朝外的牆，瀏覽器平均是影片的 %.2f", ratio(a)); LOG("    朝外的牆 %zu 個點，瀏覽器平均是影片的 %.2f", a.size(), ratio(a));
}
TEST(bake_shop, "顯示卡 一大片空地上的小店，店裡疊三十個一樣的櫃子：正面和影片一樣亮") {      // 能走的地方有一萬多平方公尺，看得到櫃子的只有店裡那幾平方公尺。挑櫃子上的點、最後算誰看得到，兩次要問同一批眼睛，不然挑到的又變成看不到，退回全部的面一起平均
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":130,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"店":{"make":"shape","material":"灰","parts":[{"box":[5.2,3,0.2],"at":[0,1.5,-2.1]},{"box":[0.2,3,6.4],"at":[-2.5,1.5,1.2]},{"box":[0.2,3,6.4],"at":[2.5,1.5,1.2]},{"box":[2,3,0.2],"at":[-1.6,1.5,4.3]},{"box":[2,3,0.2],"at":[1.6,1.5,4.3]},{"box":[1.2,0.9,0.2],"at":[0,2.55,4.3]},{"box":[3.0,3,0.15],"at":[0,1.5,3.0]}]},"櫃子":{"make":"shape","material":"灰","parts":[{"box":[0.44,0.42,0.40],"at":[0,0.21,0]},{"box":[0.40,0.38,0.02],"at":[0,0.21,0.21]}]}},
        "place":[{"model":"店"},{"model":"櫃子","at":[-2.0,0,-1.79],"repeat":{"count":10,"step":[0.44,0,0]}},{"model":"櫃子","at":[-2.0,0.42,-1.79],"repeat":{"count":10,"step":[0.44,0,0]}},{"model":"櫃子","at":[-2.0,0.84,-1.79],"repeat":{"count":10,"step":[0.44,0,0]}}],"explore":{"area":[-60,-60,60,60]},"shots":[{"from":0,"to":1,"at":[-9,1.7,14],"look":[0,1.4,2],"fov":50}]})", F, S)) return;
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> f; Rng r(5); for (auto& i : S.items) if (S.models[i.model].name == "櫃子") { CHECK(!S.models[i.model].lit, "這個測試要的是查光點的櫃子"); for (int k = 0; k < 12; k++) { BakePoint b; b.p = i.xf.pt(Vec3(r.range(-0.17f, 0.17f), r.range(0.05f, 0.37f), 0.222f)); b.n = Vec3(0, 0, 1); f.push_back({&i, b}); } }
    const auto a = housesVsFilm(F, S, f); CHECK(a.size() == 360, "只找到 %zu 個點", a.size()); if (a.empty()) return; CHECK(ratio(a) > 0.85f && ratio(a) < 1.15f, "櫃子的正面，瀏覽器平均是影片的 %.2f", ratio(a)); LOG("    櫃子正面 %zu 個點，瀏覽器平均是影片的 %.2f", a.size(), ratio(a));
}
TEST(bake_corner, "顯示卡 兩排房子的轉角：屋後曬著夕陽，看得到的這一面牆角不會漏光") {
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"azimuth":20,"elevation":5,"skyPower":1,"clouds":0},"ground":{"size":120,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"房子":{"make":"shape","material":"灰","parts":[{"box":[6,6,6],"at":[0,3,3]}]}},"place":[{"model":"房子","at":[7.5,0,0],"turn":180},{"model":"房子","at":[1.5,0,0],"turn":180},{"model":"房子","at":[-4.5,0,0],"turn":180},{"model":"房子","at":[-12,0,12],"repeat":{"count":5,"step":[6,0,0]}},{"model":"房子","at":[10.5,0,3],"turn":90,"repeat":{"count":2,"step":[0,0,6]}}],"shots":[{"from":0,"to":1,"at":[0,1.6,7],"look":[10,1.6,0],"fov":60}]})", F, S)) return;
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> P; Rng r(5); for (auto& i : S.items) if (const Vec3 c = i.xf.col(3); S.models[i.model].name == "房子" && fabsf(c.x - 7.5f) < 0.1f && fabsf(c.z) < 0.1f) for (int k = 0; k < 400; k++) { BakePoint b; b.p = Vec3(r.range(9.0f, 10.3f), r.range(0.4f, 4.0f), 0.002f); b.n = Vec3(0, 0, 1); P.push_back({&i, b}); }
    const auto q = housesVsFilm(F, S, P); CHECK(q.size() > 200, "只找到 %zu 個點", q.size()); if (q.empty()) return; CHECK(ratio(q) > 0.75f && ratio(q) < 1.3f, "牆角一公尺半以內，瀏覽器平均是影片的 %.2f", ratio(q));
}
TEST(bake_frames, "顯示卡 有燈的場景：窗框旁邊的牆和影片一樣亮，沒有一塊一塊深色的") {      // 《招牌》的房子：窗框嵌在牆裡，牆上的頂點管的那一片有一半在窗框後面
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"azimuth":20,"elevation":5,"skyPower":3},"ground":{"size":120,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#7c7c7c"},"舊牆":{"from":"plaster","color":"#b9ad97","color2":"#8f8470"},"窗":{"from":"paint","color":"#2c3a42","rough":0.12},"亮窗":{"from":"light","color":"#ffc27a","x1":0.5},"鐵門":{"from":"paint","color":"#7f8a86","rough":0.5}},
        "models":{"房子":{"make":"shape","material":"舊牆","parts":[{"box":[6,6.4,6],"at":[0,3.1,3],"round":0},{"box":[5.98,0.14,0.9],"at":[0,3.05,-0.42],"round":0},{"box":[3.3,2.5,0.06],"at":[-1.0,1.25,-0.02],"round":0,"material":"鐵門"},{"box":[1.2,1.5,0.08],"at":[-1.9,4.6,-0.02],"round":0,"color":"#e6dcc8","repeat":{"count":3,"step":[1.9,0,0]}},{"box":[0.48,1.3,0.04],"at":[-2.17,4.6,-0.055],"round":0,"material":"窗","repeat":{"count":3,"step":[1.9,0,0]}},{"box":[0.48,1.3,0.04],"at":[-1.63,4.6,-0.055],"round":0,"material":"窗","repeat":{"count":2,"step":[1.9,0,0]}},{"box":[0.48,1.3,0.04],"at":[2.17,4.6,-0.055],"round":0,"material":"亮窗"}]}},
        "place":[{"model":"房子","at":[-12,0,0],"repeat":{"count":5,"step":[6,0,0]}},{"model":"房子","at":[-9,0,-14],"turn":180,"repeat":{"count":4,"step":[6,0,0]}}],"lights":[{"at":[3,4.4,-6],"color":"#ffbf80","power":20,"radius":0.09}],"shots":[{"from":0,"to":1,"at":[0,1.6,-10],"look":[0,3.6,0],"fov":60}]})", F, S)) return;
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> P; Rng r(5); for (auto& i : S.items) if (const Vec3 c = i.xf.col(3); S.models[i.model].name == "房子" && fabsf(c.z) < 0.1f && fabsf(c.x) < 7) for (int k = 0; k < 400; k++) { BakePoint b; const f32 w = -1.9f + 1.9f * (f32)(k % 3), d = r.range(0.62f, 0.8f) * (k & 1 ? 1.0f : -1.0f); b.p = Vec3(c.x + w + d, r.range(3.95f, 5.25f), -0.002f); b.n = Vec3(0, 0, -1); P.push_back({&i, b}); }
    const auto q = housesVsFilm(F, S, P); CHECK(q.size() > 900, "只找到 %zu 個點", q.size()); if (q.empty()) return; int dark = 0; for (auto& e : q) dark += e.first < e.second * 0.6f; CHECK(ratio(q) > 0.85f && ratio(q) < 1.25f, "窗框旁的牆，瀏覽器平均是影片的 %.2f", ratio(q)); CHECK(dark * 50 < (int)q.size(), "%zu 個點裡有 %d 個不到影片的六成亮", q.size(), dark);
}
TEST(bake_panels, "顯示卡 有燈的場景：牆上貼著一塊一塊的窗板，中間露出來的牆和影片一樣亮，不會一段一段全黑") {
    Film F; LiveSrc S; if (!bakeScene(R"({"duration":1,"sky":{"sunPower":0,"disc":false,"clouds":0,"skyPower":1,"zenith":[1,1,1],"horizon":[1,1,1]},"ground":{"size":120,"noise":0,"hillHeight":0,"material":"灰"},"materials":{"灰":{"from":"concrete","color":"#bcbcbc"}},
        "models":{"店面":{"make":"shape","material":"灰","parts":[{"box":[34,4.8,6],"at":[0,2.4,-3],"round":0},{"box":[2.0,3.4,0.2],"at":[-15.6,1.9,0.05],"round":0,"repeat":{"count":13,"step":[2.6,0,0]}},{"box":[0.03,0.95,0.03],"at":[-16.9,5.3,-0.5],"round":0,"repeat":{"count":212,"step":[0.16,0,0],"rows":2,"rowStep":[0,1.2,0]}}]}},"place":[{"model":"店面"}],"lights":[{"at":[0,3,30],"color":"#ffffff","power":0.01,"radius":0.05}],"shots":[{"from":0,"to":1,"at":[0,1.6,20],"look":[0,1.6,0],"fov":60}]})", F, S)) return;      // 欄杆讓三角形超過四千個，這棟就不會先切成一公尺一格：牆上的頂點多半在窗板後面（《老街》的咖啡館）
    std::vector<std::pair<const LiveSrcItem*, BakePoint>> P; Rng r(5); for (auto& i : S.items) if (S.models[i.model].name == "店面") for (int k = 0; k < 720; k++) { BakePoint b; b.p = Vec3(-14.3f + 2.6f * (f32)(k % 12) + r.range(-0.22f, 0.22f), r.range(0.5f, 3.3f), 0.002f); b.n = Vec3(0, 0, 1); P.push_back({&i, b}); }
    const auto q = housesVsFilm(F, S, P); CHECK(q.size() > 500, "只找到 %zu 個點", q.size()); if (q.empty()) return; int dark = 0; for (auto& e : q) dark += e.first < e.second * 0.6f; CHECK(ratio(q) > 0.85f && ratio(q) < 1.25f, "窗板中間的牆，瀏覽器平均是影片的 %.2f", ratio(q)); CHECK(dark * 50 < (int)q.size(), "%zu 個點裡有 %d 個不到影片的六成亮", q.size(), dark);
}
