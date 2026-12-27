// 小工具：new（新影片）、palette（從參考圖取色）、motion（用 kimodo.cpp 做人的動作）、list（能用的東西）。
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "../engine/core/image.h"
#include "../engine/gen/font.h"
#include "cli.h"

namespace i2m {
static std::string shq(const std::string& s) { std::string o = "'"; for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; } return o + "'"; }

int cmdNew(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie new 資料夾 [--ref 參考圖] [--title 名稱]"); return 2; }
    std::string dir = a.pos[0], file = joinPath(dir, "film.json"), ref = a.str("ref"), rl; if (fileExists(file)) { LOG("%s 已經存在，不覆蓋", file.c_str()); return 1; }
    int w = 1920, h = 1080; if (!ref.empty()) { Image im; std::string e; if (!loadImage(ref, im, &e)) { LOG("%s", e.c_str()); return 1; } f32 k = sqrtf(1920.0f * 1080 / ((f32)im.w * im.h)); w = (int)lroundf(im.w * k / 8) * 8; h = (int)lroundf(im.h * k / 8) * 8; }
    makeDirs(dir); if (!ref.empty()) { size_t d = ref.rfind('.'); std::string nm = "reference" + (d == std::string::npos ? "" : ref.substr(d)), data; if (!readFile(ref, data) || !writeFile(joinPath(dir, nm), data)) { LOG("參考圖複製失敗"); return 1; } rl = "  \"reference\": { \"image\": " + Json(nm).dump() + ", \"time\": 0 },\n"; }
    std::string s = "// 座標：公尺，Y 向上，角色和鏡頭的前方是 −Z。說明見 AGENTS.md\n{\n  \"title\": " + Json(a.str("title", "新影片")).dump() + strf(", \"size\": [%d, %d], \"fps\": 24, \"duration\": 6,\n", w, h) + rl +
        "  \"render\": { \"spp\": 64, \"slices\": 8, \"shutter\": 0.4 },\n  \"sky\": { \"azimuth\": 130, \"elevation\": 35, \"clouds\": 0.4, \"puffy\": 1 },\n  \"grade\": { \"exposure\": 0.6 },\n  \"ground\": { \"size\": 60, \"material\": \"concrete\" },\n"
        "  \"models\": {\n    \"bench\": { \"make\": \"shape\", \"material\": \"planks\", \"parts\": [ { \"box\": [1.6, 0.06, 0.45], \"at\": [0, 0.45, 0] }, { \"box\": [0.08, 0.42, 0.4], \"at\": [0.65, 0.21, 0], \"mirror\": \"x\" } ] }\n  },\n"
        "  \"place\": [ { \"model\": \"bench\", \"at\": [1.4, 0, 0.3], \"turn\": 20 } ],\n"
        "  \"actors\": [ { \"id\": \"person\", \"make\": \"human\", \"at\": [0, 0], \"turn\": 180, \"pose\": \"stand\", \"wear\": [ { \"kind\": \"shirt\", \"color\": \"#dfe6ea\" }, { \"kind\": \"jeans\" }, { \"kind\": \"sneakers\" } ] } ],\n"
        "  \"shots\": [ { \"name\": \"開場\", \"from\": 0, \"to\": 6, \"keys\": [\n      { \"t\": 0, \"at\": [0.6, 1.5, 4.6], \"look\": [0.4, 1.0, 0], \"fov\": 34 },\n      { \"t\": 6, \"at\": [0.3, 1.5, 3.6], \"look\": [0.2, 1.1, 0], \"fov\": 34 } ] } ]\n}\n";
    if (!writeFile(file, s)) { LOG("寫不進 %s", file.c_str()); return 1; } LOG("→ %s\n接下來：img2movie check %s；img2movie look %s --t 1", file.c_str(), file.c_str(), file.c_str()); return 0;
}

// 參考圖的顏色：把畫面切成格子列出每格平均色，再列出主要顏色。--at "x,y …" 看某幾點
int cmdPalette(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie palette 圖 [--at \"x,y x,y\"（0–1 或像素）] [--count 10] [--grid 8x5]"); return 2; }
    Image im; std::string e; if (!loadImage(a.pos[0], im, &e)) { LOG("%s", e.c_str()); return 1; }
    auto hex = [](Vec3 c) { auto q = [](f32 v) { return (int)lroundf(msat(linToSrgb(v)) * 255); }; return strf("#%02x%02x%02x", q(c.x), q(c.y), q(c.z)); };
    auto avg = [&](int x0, int y0, int x1, int y1) { x0 = mclamp(x0, 0, im.w - 1); y0 = mclamp(y0, 0, im.h - 1); x1 = mclamp(x1, x0 + 1, im.w); y1 = mclamp(y1, y0 + 1, im.h); Vec3 s; int n = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { s += im.lin(x, y); n++; } return s / (f32)n; };
    LOG("%s：%d×%d", a.pos[0].c_str(), im.w, im.h);
    if (a.has("at")) { auto p = nums(a.str("at")); int r = mmax(1, im.w / 200); for (size_t i = 0; i + 1 < p.size(); i += 2) { f32 x = p[i], y = p[i + 1]; if (x <= 1 && y <= 1) { x *= im.w; y *= im.h; } LOG("  (%.0f, %.0f) %s", x, y, hex(avg((int)x - r, (int)y - r, (int)x + r + 1, (int)y + r + 1)).c_str()); } return 0; }
    auto g = nums(a.str("grid", "8x5")); int gx = mclamp((int)g[0], 1, 40), gy = g.size() > 1 ? mclamp((int)g[1], 1, 40) : gx; for (int y = 0; y < gy; y++) { std::string l = " "; for (int x = 0; x < gx; x++) l += " " + hex(avg(im.w * x / gx, im.h * y / gy, im.w * (x + 1) / gx, im.h * (y + 1) / gy)); LOG("%s", l.c_str()); }
    std::vector<Vec3> px; size_t N = (size_t)im.w * im.h, st = mmax<size_t>(1, N / 40000); for (size_t i = 0; i < N; i += st) { const u8* q = &im.px[i * 3]; px.push_back(Vec3(q[0], q[1], q[2]) / 255.0f); }
    int K = mclamp((int)a.num("count", 10), 2, 32); std::vector<Vec3> c = {px[px.size() / 2]}; std::vector<f32> d(px.size(), 1e9f);                       // 最遠點起頭的 k-means（結果固定）
    while ((int)c.size() < K) { size_t b = 0; for (size_t i = 0; i < px.size(); i++) { d[i] = mmin(d[i], len2(px[i] - c.back())); if (d[i] > d[b]) b = i; } c.push_back(px[b]); }
    std::vector<size_t> n; for (int it = 0; it < 24; it++) { std::vector<Vec3> s(c.size()); n.assign(c.size(), 0); for (auto& p : px) { size_t b = 0; for (size_t k = 1; k < c.size(); k++) if (len2(p - c[k]) < len2(p - c[b])) b = k; s[b] += p; n[b]++; } for (size_t k = 0; k < c.size(); k++) if (n[k]) c[k] = s[k] / (f32)n[k]; }
    std::vector<size_t> o(c.size()); for (size_t i = 0; i < o.size(); i++) o[i] = i; std::sort(o.begin(), o.end(), [&](size_t x, size_t y) { return n[x] > n[y]; }); LOG("主要顏色："); for (size_t k : o) LOG("  %s  %4.1f%%", strf("#%02x%02x%02x", (int)lroundf(c[k].x * 255), (int)lroundf(c[k].y * 255), (int)lroundf(c[k].z * 255)).c_str(), 100.0 * (f64)n[k] / (f64)px.size());
    LOG("（照片的顏色含光線；材質的顏色通常要比亮部暗、比陰影亮）"); return 0;
}

// kimodo.cpp：英文描述 → 人的骨架動作（只有動作，不生成任何 3D 模型）
int cmdMotion(const Args& a) {
    if (a.pos.size() < 2) { LOG("用法：img2movie motion 影片資料夾 名稱 --prompt \"A person waves with the right hand.\" [--seconds 6] [--seed 1] [--steps 50] [--cpu]\n  kimodo.cpp 的位置用環境變數 I2M_KIMODO 指定（預設 ../kimodo/kimodo.cpp）"); return 2; }
    std::string root = getenv("I2M_KIMODO") ? getenv("I2M_KIMODO") : joinPath(I2M_ROOT, "../kimodo/kimodo.cpp"), exe = joinPath(root, "build/release/kmd-generate"), mdl = joinPath(root, "models/kimodo-soma-rp-v1.1-f32.gguf"), txt = joinPath(root, "Llama-3-Kimodo-Q8_0.gguf");
    for (auto& f : {exe, mdl, txt}) if (!fileExists(f)) { LOG("找不到 %s（用 I2M_KIMODO 指定 kimodo.cpp 的資料夾）", f.c_str()); return 1; }
    std::string name = a.pos[1], prompt = a.str("prompt"); if (name.empty() || name.find('/') != std::string::npos || name[0] == '.') { LOG("名稱不能有 /"); return 2; } if (prompt.empty()) { LOG("要寫 --prompt（英文效果最好）"); return 2; }
    int fr = mclamp((int)lroundf(a.num("seconds", 6) * 30), 30, 300), steps = mclamp((int)a.num("steps", 50), 5, 200); std::string base = joinPath(a.pos[0], "motion"), dir = joinPath(base, name); if (fileExists(joinPath(dir, "root_positions.f32")) && !a.has("force")) { LOG("%s 已經有了（要重做加 --force）", dir.c_str()); return 1; }
    makeDirs(dir); std::string pf = joinPath(base, name + ".txt"); if (!writeFile(pf, prompt)) { LOG("寫不進 %s", pf.c_str()); return 1; }
    std::string gpu = getenv("I2M_GPU") ? getenv("I2M_GPU") : "", env = a.has("cpu") ? "KIMODO_BACKEND=cpu " : (gpu.empty() ? std::string() : "GGML_VK_VISIBLE_DEVICES=" + shq(gpu) + " ") + "KIMODO_TEXT_LAYER_CHUNK=4 ";
    std::string c = env + shq(exe) + " " + shq(mdl) + " " + shq(txt) + " " + shq(pf) + strf(" %d %d %d ", fr, steps, (int)a.num("seed", 1)) + shq(dir) + (gVerbose ? "" : " >/dev/null 2>" + shq(joinPath(dir, "log.txt"))); f64 t0 = nowSec(); int r = system(c.c_str());
    std::string rp, qr; bool ok = r == 0 && readFile(joinPath(dir, "root_positions.f32"), rp) && readFile(joinPath(dir, "local_rotations_xyzw.f32"), qr) && rp.size() >= 24 && qr.size() / (30 * 16) == rp.size() / 12; if (!ok) { LOG("kimodo 失敗（結束代碼 %d），看 %s", WIFEXITED(r) ? WEXITSTATUS(r) : -1, joinPath(dir, "log.txt").c_str()); return 1; }
    size_t n = rp.size() / 12; const f32* p = (const f32*)rp.data(); f32 d = hypotf(p[(n - 1) * 3] - p[0], p[(n - 1) * 3 + 2] - p[2]); LOG("→ %s（%zu 格、%.1f 秒、移動 %.2f 公尺；花了 %.0f 秒）\n用法：\"motion\": \"motion/%s\"", dir.c_str(), n, n / 30.0, d, nowSec() - t0, name.c_str()); return 0;
}

int cmdList(const Args& a) {
    std::string w = a.pos.empty() ? "" : a.pos[0]; if (!w.empty() && w != "make" && w != "actors" && w != "materials" && w != "motion" && w != "fonts") { LOG("可以列：make、actors、materials、motion、fonts"); return 2; }
    if (w.empty() || w == "make") { LOG("── 模型（models 的 make）"); for (auto& g : generators()) LOG("  %-12s %s", g.first.c_str(), g.second.help); }
    if (w.empty() || w == "actors") { LOG("── 角色（actors 的 make）"); for (auto& g : actorKinds()) LOG("  %-12s %s", g.first.c_str(), g.second.help); }
    if (w.empty() || w == "materials") { std::string l; for (auto& m : stdMaterials()) l += (l.empty() ? "  " : "、") + m.first; LOG("── 材質\n%s", l.c_str()); }
    if (w.empty() || w == "motion") { LOG("── 內建動作（motion 直接寫名字）"); std::vector<std::string> v; std::error_code ec; for (auto& e : std::filesystem::directory_iterator(joinPath(I2M_ROOT, "assets/motion"), ec)) if (e.is_directory()) v.push_back(e.path().filename().string()); std::sort(v.begin(), v.end()); for (auto& n : v) { std::string t; readFile(joinPath(I2M_ROOT, "assets/motion/" + n + "/prompt.txt"), t); LOG("  %-12s %s", n.c_str(), t.c_str()); } }
    if (w.empty()) LOG("── 字型（shape 的 text）\n  通稱：黑體、明體、楷體、圓體；全部的名字：img2movie list fonts");
    if (w == "fonts") {                                                       // 一個家族一行：名字、有沒有中文、哪些粗細、檔案
        struct Row { std::string name, styles, path; bool tw, cn; }; std::vector<Row> v; std::vector<FontRef> all = a.pos.size() > 1 ? filmFonts(a.pos[1]) : std::vector<FontRef>(); all.insert(all.end(), systemFonts().begin(), systemFonts().end()); auto has = [](const Font& f, const char* s) { for (u32 c : codesOf(s)) if (!f.glyph(c)) return false; return true; };
        for (auto& f : all) { if (f->family.empty() || f->family[0] == '.') continue; const std::string n = f->family + (f->local.empty() ? "" : "（" + f->local + "）"); auto it = std::find_if(v.begin(), v.end(), [&](const Row& r) { return r.name == n && r.path.substr(0, r.path.rfind('/')) == f->path.substr(0, f->path.rfind('/')); }); if (it == v.end()) v.push_back({n, f->style, f->path, has(*f, "電影院國灣戲"), has(*f, "电国湾戏")}); else if ((", " + it->styles + ", ").find(", " + f->style + ", ") == std::string::npos) it->styles += ", " + f->style; }
        for (int k = 0; k < 3; k++) { LOG("── %s", k == 0 ? "有繁體中文" : k == 1 ? "只有簡體中文" : "沒有中文"); for (auto& r : v) if ((r.tw ? 0 : r.cn ? 1 : 2) == k) LOG("  %s：%s　%s", r.name.c_str(), r.styles.c_str(), r.path.c_str()); }
        LOG("寫法：\"font\": \"名字\" 或 \"名字 粗細\"（Songti TC Bold），或通稱 黑體、明體、楷體、圓體，或影片資料夾裡的檔案（fonts/店招.ttf；.ttc 裡的第 2 套寫 店招.ttc#2）");
    }
    return 0;
}
}  // namespace i2m
