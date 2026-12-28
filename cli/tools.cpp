// 小工具：new（新影片）、palette（從參考圖取色）、camera（從參考圖反推鏡頭）、motion（用 kimodo.cpp 做人的動作）、list（能用的東西）。
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "../engine/core/image.h"
#include "../engine/gen/face.h"
#include "../engine/gen/facelib.h"
#include "../engine/scene/measure.h"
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
    auto avg = [&](int x0, int y0, int x1, int y1) { x0 = mclamp(x0, 0, im.w - 1); y0 = mclamp(y0, 0, im.h - 1); x1 = mclamp(x1, x0 + 1, im.w); y1 = mclamp(y1, y0 + 1, im.h); Vec3 s; int n = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if (im.alpha(x, y) > 127) { s += im.lin(x, y); n++; } return n * 8 < (x1 - x0) * (y1 - y0) ? std::string("（透明）") : hex(s / (f32)n); };      // 去背的圖：透明的地方不算
    LOG("%s：%d×%d", a.pos[0].c_str(), im.w, im.h);
    if (a.has("at")) { auto p = nums(a.str("at")); int r = mmax(1, im.w / 200); for (size_t i = 0; i + 1 < p.size(); i += 2) { f32 x = p[i], y = p[i + 1]; if (x <= 1 && y <= 1) { x *= im.w; y *= im.h; } LOG("  (%.0f, %.0f) %s", x, y, avg((int)x - r, (int)y - r, (int)x + r + 1, (int)y + r + 1).c_str()); } return 0; }
    auto g = nums(a.str("grid", "8x5")); int gx = mclamp((int)g[0], 1, 40), gy = g.size() > 1 ? mclamp((int)g[1], 1, 40) : gx; for (int y = 0; y < gy; y++) { std::string l = " "; for (int x = 0; x < gx; x++) l += " " + avg(im.w * x / gx, im.h * y / gy, im.w * (x + 1) / gx, im.h * (y + 1) / gy); LOG("%s", l.c_str()); }
    std::vector<Vec3> px; size_t N = (size_t)im.w * im.h, st = mmax<size_t>(1, N / 40000); for (size_t i = 0; i < N; i += st) { if (!im.a.empty() && im.a[i] < 128) continue; const u8* q = &im.px[i * 3]; px.push_back(Vec3(q[0], q[1], q[2]) / 255.0f); }
    if (px.empty()) { LOG("整張都是透明的"); return 1; }
    int K = mclamp((int)a.num("count", 10), 2, 32); std::vector<Vec3> c = {px[px.size() / 2]}; std::vector<f32> d(px.size(), 1e9f);                       // 最遠點起頭的 k-means（結果固定）
    while ((int)c.size() < K) { size_t b = 0; for (size_t i = 0; i < px.size(); i++) { d[i] = mmin(d[i], len2(px[i] - c.back())); if (d[i] > d[b]) b = i; } c.push_back(px[b]); }
    std::vector<size_t> n; for (int it = 0; it < 24; it++) { std::vector<Vec3> s(c.size()); n.assign(c.size(), 0); for (auto& p : px) { size_t b = 0; for (size_t k = 1; k < c.size(); k++) if (len2(p - c[k]) < len2(p - c[b])) b = k; s[b] += p; n[b]++; } for (size_t k = 0; k < c.size(); k++) if (n[k]) c[k] = s[k] / (f32)n[k]; }
    std::vector<size_t> o(c.size()); for (size_t i = 0; i < o.size(); i++) o[i] = i; std::sort(o.begin(), o.end(), [&](size_t x, size_t y) { return n[x] > n[y]; }); LOG("主要顏色："); for (size_t k : o) LOG("  %s  %4.1f%%", strf("#%02x%02x%02x", (int)lroundf(c[k].x * 255), (int)lroundf(c[k].y * 255), (int)lroundf(c[k].z * 255)).c_str(), 100.0 * (f64)n[k] / (f64)px.size());
    LOG("（照片的顏色含光線；材質的顏色通常要比亮部暗、比陰影亮）"); return 0;
}

// 對鏡頭：在參考圖上量幾樣站在地上的東西 → 鏡頭離地多高、低頭幾度、視角多大，以及每樣東西該放在哪裡
int cmdCamera(const Args& a) {
    if (a.pos.empty() || (!a.has("tall") && !a.has("ground") && !a.has("square") && !a.has("rect") && !a.has("horizon"))) { LOG("用法：img2movie camera 圖 --tall \"x,腳底y,頂端y,幾公尺; …\" [--square \"四個角的 x,y; …\"] [--rect \"四個角的 x,y,寬,深; …\"] [--ground \"x,y,x,y,幾公尺; …\"] [--horizon y] [--fov 度] [--height 公尺] [--out 檔案.png]\n  圖上的位置寫像素，或 0–1 的比例；好幾樣用 ; 隔開。\n  --tall：站在地上的東西（人、門、桌子）→ 決定鏡頭多高。不知道多高的，第四個數字不寫（會算給你）；只想知道在哪裡的，寫 x,腳底y；站在台階、人行道、桌上的，第五個數字寫那裡離地多高\n  --square、--rect：地上的正方形、長方形（地磚、地毯、停車格），四個角繞一圈 → 決定視角。不知道多大也可以；知道的話在 --rect 後面加 寬,深（公尺）\n  --ground：地上兩點實際相距多遠"); return 2; }
    Image im; std::string e; if (!loadImage(a.pos[0], im, &e)) { LOG("%s", e.c_str()); return 1; } Measure q; q.w = im.w; q.h = im.h;
    auto px = [&](f32 v, int n) { return v <= 1 ? v * (f32)n : v; }; auto each = [](const std::string& s, auto fn) { for (size_t i = 0; i < s.size();) { const size_t z = mmin(s.find(';', i), s.size()); auto v = nums(s.substr(i, z - i)); if (!v.empty()) fn(v); i = z + 1; } }; bool ok = true;
    each(a.str("tall"), [&](const std::vector<f32>& v) { if (v.size() < 2) { LOG("--tall 每一樣要寫 x,腳底y,頂端y,幾公尺[,站在離地多高的地方]"); ok = false; return; } Measure::Thing t; t.x = px(v[0], im.w); t.foot = px(v[1], im.h); if (v.size() > 2) t.top = px(v[2], im.h); if (v.size() > 3) t.tall = v[3]; if (v.size() > 4) t.base = v[4]; q.things.push_back(t); });
    each(a.str("ground"), [&](const std::vector<f32>& v) { if (v.size() < 5 || v[4] <= 0) { LOG("--ground 每一段要寫 x,y,x,y,幾公尺"); ok = false; return; } q.gaps.push_back({px(v[0], im.w), px(v[1], im.h), px(v[2], im.w), px(v[3], im.h), v[4]}); });
    for (const char* k : {"square", "rect"}) each(a.str(k), [&](const std::vector<f32>& v) { if (v.size() < 8) { LOG("--%s 要寫四個角：x,y,x,y,x,y,x,y", k); ok = false; return; } Measure::Quad t; for (int c = 0; c < 4; c++) { t.x[c] = px(v[(size_t)c * 2], im.w); t.y[c] = px(v[(size_t)c * 2 + 1], im.h); } t.square = k[0] == 's'; if (v.size() > 8) t.wide = v[8], t.deep = t.square ? v[8] : 0; if (v.size() > 9) t.deep = v[9]; q.quads.push_back(t); });
    if (!ok) return 2; if (a.has("horizon")) q.horizon = px(a.num("horizon", 0), im.h); q.fov = a.num("fov", 0); q.high = a.num("height", 0); MeasuredCam c; if (!solveCamera(q, &c, &e)) { LOG("%s", e.c_str()); return 1; }
    LOG("圖 %d×%d。鏡頭離地 %.2f 公尺（±%.2f）、%s %.1f 度（±%.1f）、視角 fov %.1f（±%.1f）；量到的和算出來的平均差 %.1f 像素", im.w, im.h, c.high, c.dHigh, c.pitch < 0 ? "抬頭" : "低頭", fabsf(c.pitch), c.dPitch, c.fov, c.dFov, c.err);
    if (c.dFov <= 5 && (c.dHigh > c.high * 0.2f || c.dPitch > 4)) LOG("  ⚠ 鏡頭的高度和低頭幾度量不準：再量一個站著的人（或門、桌子），離得愈近愈好，或用 --horizon 寫地平線在哪裡"); if (c.dFov > 5) LOG("  ⚠ 視角量不準：站直的東西只看得出鏡頭多高，看不出視角。再量一塊地上的方形（--square、--rect）或一段往遠處去的長度（--ground）；都沒有的話這是猜的，可以用 --fov 指定：手機橫拍 50–55、直拍 65、相機 25–40、畫 30–45"); if (c.err > (f32)im.h * 0.012f) LOG("  ⚠ 差得有點多：有一樣東西的高度猜錯了，或腳底沒有站在同一個平面上。拿掉一樣再算，看哪一樣讓它變差");
    LOG("  \"at\": [0, %.2f, 0], \"look\": [0, %.2f, -10], \"fov\": %.1f", c.high, c.high - 10 * tanf(c.pitch * DEG), c.fov); int n = 0;
    for (auto& t : q.things) { Vec3 g; n++; if (!groundAt(c, im.w, im.h, t.x, t.foot, &g, t.base)) { LOG("  第 %d 樣 (%.0f, %.0f)：腳底在地平線上面，不在地上", n, t.x, t.foot); continue; } const f32 T = tallAt(c, im.w, im.h, t); LOG("  第 %d 樣 (%.0f, %.0f)：\"at\": [%.2f, %s%.2f]%s%s", n, t.x, t.foot, g.x, t.base != 0 ? strf("%.2f, ", t.base).c_str() : "", g.z, T > 0 ? strf("，算出來高 %.2f 公尺", T).c_str() : "", t.tall > 0 && t.top >= 0 ? strf("（你說 %.2f）", t.tall).c_str() : ""); }
    for (size_t i = 0; i < q.quads.size(); i++) { Vec3 p[4]; bool on = true; for (int k = 0; k < 4; k++) on &= groundAt(c, im.w, im.h, q.quads[i].x[k], q.quads[i].y[k], &p[k]); if (on) LOG("  地上第 %zu 塊：四個角 [%.2f, %.2f] [%.2f, %.2f] [%.2f, %.2f] [%.2f, %.2f]，寬 %.2f、深 %.2f 公尺", i + 1, p[0].x, p[0].z, p[1].x, p[1].z, p[2].x, p[2].z, p[3].x, p[3].z, dist(p[0], p[1]), dist(p[1], p[2])); }
    for (size_t i = 0; i < q.gaps.size(); i++) { Vec3 u, w; if (groundAt(c, im.w, im.h, q.gaps[i].x0, q.gaps[i].y0, &u) && groundAt(c, im.w, im.h, q.gaps[i].x1, q.gaps[i].y1, &w)) LOG("  地上第 %zu 段：[%.2f, %.2f] 到 [%.2f, %.2f]，算出來 %.2f 公尺（你說 %.2f）", i + 1, u.x, u.z, w.x, w.z, dist(u, w), q.gaps[i].len); }
    const std::string out = a.str("out", "out/camera.png"); drawMeasure(q, c, im); if (!save(out, im)) return 1; LOG("→ %s：黃線是地平線，藍線是地上每公尺一格（每 5 公尺一條粗的），紅框是你量的東西。打開看格子有沒有貼著地面", out.c_str()); return 0;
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
    std::string w = a.pos.empty() ? "" : a.pos[0]; if (!w.empty() && w != "make" && w != "actors" && w != "materials" && w != "motion" && w != "faces" && w != "expressions" && w != "fonts") { LOG("可以列：make、actors、faces、expressions、materials、motion、fonts"); return 2; }
    if (w.empty() || w == "make") { LOG("── 模型（models 的 make）"); for (auto& g : generators()) LOG("  %-12s %s", g.first.c_str(), g.second.help); }
    if (w.empty() || w == "actors") { LOG("── 角色（actors 的 make）"); for (auto& g : actorKinds()) LOG("  %-12s %s", g.first.c_str(), g.second.help); }
    if (w.empty() || w == "faces") { std::string e; const FaceLib* L = FaceLib::get(&e); LOG("── 預設臉（\"face\": { \"from\": 名字 }，中英文都可以；或 { 名字: 比例 }；看樣子：img2movie person '{\"make\":\"human\"}' --show faces）"); if (!L) LOG("✗ %s", e.c_str()); else for (auto& f : L->face) LOG("  %-12s %s　%.0f 歲　膚色 %s　眼睛 %s", f.name.c_str(), f.zh.c_str(), f.age, hexOf(f.skin).c_str(), hexOf(f.iris).c_str()); }
    if (w.empty() || w == "expressions") {
        LOG("── 表情（actors 的 expression，0–1，可以一次寫好幾個；看樣子：img2movie person 影片.json 角色 --show mood）"); std::string l; for (auto& m : FaceState::mixes()) l += (l.empty() ? "  " : "、") + m.first + "（" + m.second + "）"; LOG("%s", l.c_str());
        if (w.empty()) LOG("  另外有 %zu 個基本表情，左右眼、嘴角、舌頭分開動：img2movie list expressions", FaceState::basic().size());
        else { LOG("── 基本表情（_l、_r 是他自己的左邊、右邊；看樣子：--show basic）"); l.clear(); int n = 0; for (auto& b : FaceState::basic()) { l += (l.empty() ? "  " : "、") + b; if (++n % 6 == 0) { LOG("%s", l.c_str()); l.clear(); } } if (!l.empty()) LOG("%s", l.c_str()); }
    }
    if (w.empty() || w == "materials") { std::string l; for (auto& m : stdMaterials()) l += (l.empty() ? "  " : "、") + m.first; LOG("── 材質\n%s", l.c_str()); }
    if (w.empty() || w == "motion") { LOG("── 內建動作（motion 直接寫名字）"); std::vector<std::string> v; std::error_code ec; for (auto& e : std::filesystem::directory_iterator(joinPath(I2M_ROOT, "assets/motion"), ec)) if (e.is_directory()) v.push_back(e.path().filename().string()); std::sort(v.begin(), v.end()); for (auto& n : v) { std::string t; readFile(joinPath(I2M_ROOT, "assets/motion/" + n + "/prompt.txt"), t); LOG("  %-12s %s", n.c_str(), t.c_str()); } }
    if (w.empty()) LOG("── 字型（shape 的 text）\n  通稱：黑體、明體、楷體、圓體；全部的名字：img2movie list fonts");
    if (w == "fonts") {                                                       // 一個家族一行：名字、有沒有中文、哪些粗細、檔案
        struct Row { std::string name, styles, path; bool tw, cn; }; std::vector<Row> v; std::vector<FontRef> all = a.pos.size() > 1 ? filmFonts(a.pos[1]) : std::vector<FontRef>(); all.insert(all.end(), systemFonts().begin(), systemFonts().end()); auto has = [](const Font& f, const char* s) { for (u32 c : codesOf(s)) if (!f.glyph(c)) return false; return true; };
        for (auto& f : all) { if (f->family.empty() || f->family[0] == '.') continue; const std::string n = f->family + (f->local.empty() ? "" : "（" + f->local + "）"); auto it = std::find_if(v.begin(), v.end(), [&](const Row& r) { return r.name == n && r.path.substr(0, r.path.rfind('/')) == f->path.substr(0, f->path.rfind('/')); }); if (it == v.end()) v.push_back({n, f->style, f->path, has(*f, "電影院國灣戲"), has(*f, "电国湾戏")}); else if ((", " + it->styles + ", ").find(", " + f->style + ", ") == std::string::npos) it->styles += ", " + f->style; }
        for (int k = 0; k < 3; k++) { LOG("── %s", k == 0 ? "有繁體中文" : k == 1 ? "只有簡體中文" : "沒有中文"); for (auto& r : v) if ((r.tw ? 0 : r.cn ? 1 : 2) == k) LOG("  %s：%s　%s", r.name.c_str(), r.styles.c_str(), r.path.c_str()); }
        LOG("寫法：\"font\": \"名字\" 或 \"名字 粗細\"（Songti TC Bold），或通稱 黑體、明體、楷體、圓體，或影片資料夾裡的檔案（fonts/店招.ttf；.ttc 裡的第 2 套寫 店招.ttc#2）。別的電腦不一定有的，用 | 接備用的：\"Bradley Hand|黑體\"");
    }
    return 0;
}
}  // namespace i2m
