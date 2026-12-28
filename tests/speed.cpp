// 快：算得比較省的地方，結果要和老實算的一樣
#include <time.h>

#include <chrono>
#include <filesystem>

#include "../engine/gfx/sky.h"
#include "../engine/live/bundle.h"
#include "../engine/live/keep.h"
#include "../engine/web/pace.h"
#include "test.h"

namespace {
std::string glsl(const char* n) { std::string s, o; CHECK(readFile(joinPath(I2M_ROOT, std::string("web/live/glsl/") + n), s), "讀不到 %s", n); for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); const std::string l = s.substr(i, e - i); o += l.substr(0, l.find("//")) + "\n"; i = e + 1; } return o; }      // 著色器，去掉註解
size_t times(const std::string& s, const std::string& k) { size_t n = 0; for (size_t i = 0; (i = s.find(k, i)) != std::string::npos; i += k.size()) n++; return n; }
f64 spent() { return (f64)clock() / CLOCKS_PER_SEC; }                         // 這個行程用掉的處理器時間（別人在忙也準）
// 假的裝置：一格要 a + b·百萬像素 毫秒，畫粗一級省 g 成；處理器自己要 c 毫秒；螢幕一秒 hz 格，趕不上就等下一次
struct Device {
    f64 a, b, g, c, hz; Pacer p; f64 t = 0, owe = 0; int turns = 0, frames = 0; std::vector<f64> sizes;
    f64 cost() const { const f64 k = pow(1 - g, p.lean); return fmax(c * k, a * k + b * p.area / 1e6); }
    f64 run(f64 sec, bool loading = false) {                                  // 跑這麼多秒，回傳平均一秒幾格
        const f64 v = 1000 / hz, from = t; int n = 0; while (t - from < sec * 1000) { f64 dt = v; if (const f64 x = cost(); x > v) { owe += x; dt = 0; while (owe >= v * 0.999) { owe -= v; dt += v; } if (dt == 0) { dt = v; owe -= v; } } else owe = 0; t += dt; n++; frames++; if (p.step(dt, c * pow(1 - g, p.lean), loading)) { turns++; sizes.push_back(p.area); } } return n / ((t - from) / 1000);
    }
};
// 天空老實算的樣子：沿著視線分 24 段，每一段再往太陽看一次
struct Slow {
    const f32 RG = 6360e3f, RT = 6440e3f; const Vec3 BR{5.802e-6f, 13.558e-6f, 33.1e-6f}, BO{0.65e-6f, 1.881e-6f, 0.085e-6f}, E0 = Vec3(1.0f, 0.95f, 0.88f) * 20.0f, eye{0, 6360e3f + 50, 0}; Vec3 S, BM, ms;
    Slow(const SkyDesc& D) : S(sunDirection(D.azimuth, D.elevation)), BM(Vec3(3.996e-6f) * (3.0f * D.haze)), ms(Vec3(0.30f, 0.42f, 0.62f) * (0.055f * powf(mmax(S.y, 0.0f) + 0.02f, 0.6f))) {}
    static bool hit(Vec3 o, Vec3 d, f32 R, f32& a, f32& b) { const f32 h = dot(o, d), c = dot(o, o) - R * R, D = h * h - c; if (D < 0) return false; a = -h - sqrtf(D); b = -h + sqrtf(D); return b > 0; }
    Vec3 thick(Vec3 p) const { const f32 h = len(p) - RG; return BR * expf(-h / 8000) + BM * 1.11f * expf(-h / 1200) + BO * mmax(0.0f, 1 - fabsf(h - 25e3f) / 15e3f); }
    Vec3 od(Vec3 o, Vec3 d) const { f32 a, b, c, e; if (!hit(o, d, RT, a, b)) return Vec3(); if (hit(o, d, RG * 0.9999f, c, e) && c > 0) return Vec3(1e3f); Vec3 s; for (int i = 0; i < 8; i++) s += thick(o + d * (b / 8 * (i + 0.5f))) * (b / 8); return s; }
    Vec3 at(Vec3 d) const {
        Vec3 v = d.y < 0.004f ? norm(Vec3(d.x, 0.004f, d.z)) : d, t, r, m, mm; f32 a, b, was = 0; hit(eye, v, RT, a, b);
        for (int i = 0; i < 24; i++) { const f32 x = b * sq((i + 1.0f) / 24), ds = x - was; const Vec3 p = eye + v * ((x + was) * 0.5f); was = x; const f32 h = len(p) - RG; t += thick(p) * ds; const Vec3 T = vexp(-(t + od(p, S))); r += T * (expf(-h / 8000) * ds); m += T * (expf(-h / 1200) * ds); mm += vexp(-t) * (expf(-h / 8000) * ds); }
        const f32 c = dot(v, S), g = 0.76f, pr = 3 / (16 * PI) * (1 + c * c), pm = 3 / (8 * PI) * ((1 - g * g) * (1 + c * c)) / ((2 + g * g) * powf(1 + g * g - 2 * g * c, 1.5f)); return ((r * BR * pr + m * BM * pm) * E0 + mm * BR * ms * E0 * 0.8f) * (d.y < 0 ? mlerp(1.0f, 0.35f, msat(-d.y * 6)) : 1);
    }
};
}  // namespace

TEST(s_sky, "快 天空：一列只積分十個點，和一點一點積分看不出差別，而且快得多") {
    for (const auto& [az, el, haze] : {std::array<f32, 3>{210, 38, 1}, {40, 12, 3}, {300, 4, 1}, {90, 0.5f, 1}, {0, 90, 1}, {120, -5, 1}}) {
        SkyDesc D; D.azimuth = az; D.elevation = el; D.haze = haze; SkyMap M; f64 a = spent(); bakeSky(D, M); const f64 fast = spent() - a; const Slow Z(D); f64 worst = 0; size_t n = 0; a = spent();
        for (int y = 1; y < M.h; y += 6) for (int x = y % 11; x < M.w; x += 11) { const f32 th = PI * (y + 0.5f) / M.h, ph = TAU * ((x + 0.5f) / M.w - 0.5f); const Vec3 b = Z.at(Vec3(sinf(ph) * sinf(th), cosf(th), -cosf(ph) * sinf(th))), c = M.px[(size_t)(y * M.w + x)].xyz(); worst = fmax(worst, len(b - c) / fmax(1e-6, len(b))); n++; }
        const f64 slow = (spent() - a) * (f64)M.px.size() / (f64)n; CHECK(worst < 2e-3, "太陽在 %.1f 度：最多差千分之 %.2f", el, worst * 1e3); if (el > 0) CHECK(fast * 4 < slow, "太陽在 %.1f 度：%.0f ms，一點一點算要 %.0f ms", el, fast * 1e3, slow * 1e3);
    }
}
TEST(s_clouds, "快 有雲的天空：雜訊一次算四點，雲在原來的地方") {
    SkyDesc D; D.clouds = 0.45f; D.puffy = 0; D.seed = 3; D.cloudScale = 1.3f; SkyMap M; bakeSky(D, M); CHECK(M.w == 2048 && M.h == 1024); f64 worst = 0, some = 0;
    for (int y = 3; y < M.h / 2 - 4; y += 7) for (int x = y % 13; x < M.w; x += 13) {
        const f32 th = PI * (y + 0.5f) / M.h, ph = TAU * ((x + 0.5f) / M.w - 0.5f); const Vec3 d(sinf(ph) * sinf(th), cosf(th), -cosf(ph) * sinf(th)), q = d * (1.0f / (d.y + 0.12f)) * D.cloudScale; if (d.y <= 0.005f) continue;
        const f32 n = fbm(Vec3(q.x * 1.3f, D.seed * 3.7f, q.z * 1.3f), 6, D.seed) * 1.5f + 0.5f, w = 1 - msmooth(1 - D.clouds, 1.25f - D.clouds * 0.6f, n) * msmooth(0.0f, 0.15f, d.y) * 0.85f; worst = fmax(worst, fabs(w - M.px[(size_t)(y * M.w + x)].w)); some += w < 0.7f;
    }
    CHECK(worst < 1e-3 && some > 100, "雲的濃淡最多差 %.4f；有雲的點 %.0f 個", worst, some);
}
TEST(s_9995, "快 顏色壓成 9995：直接看浮點數的位元，和用對數算的一樣") {
    auto slow = [](Vec3 c) { const f32 m = mmin(65408.0f, mmax(mmax(c.x, c.y), mmax(c.z, 0.0f))); if (!(m >= 1e-7f)) return 0u; int e = mmax(0, (int)floorf(log2f(m)) + 16); f32 d = exp2f((f32)e - 24); if ((int)floorf(m / d + 0.5f) >= 512) { d *= 2; e++; } auto q = [&](f32 x) { return (u32)mclamp(floorf(mmax(0.0f, x) / d + 0.5f), 0.0f, 511.0f); }; return q(c.x) | q(c.y) << 9 | q(c.z) << 18 | (u32)e << 27; };
    size_t bad = 0; for (u32 i = 0; i < 200000; i++) { const f32 k = exp2f(hashf(hash2(i, 1)) * 44 - 26); const Vec3 c = Vec3(hashf(hash2(i, 2)), hashf(hash2(i, 3)) - (i % 7 == 0 ? 0.5f : 0), hashf(hash2(i, 4))) * k; bad += rgb9e5(c) != slow(c); } for (int e = -24; e < 17; e++) for (f32 x : {0.99999994f, 1.0f, 1.0000001f, 1.9980469f, 1.9990234f, 1.9999999f}) { const Vec3 c(ldexpf(x, e), 0, ldexpf(x, e - 3)); bad += rgb9e5(c) != slow(c); }
    CHECK(!bad, "%zu 個不一樣", bad); CHECK(rgb9e5(Vec3(NAN, 0, 0)) == 0 && rgb9e5(Vec3(-1)) == 0 && rgb9e5(Vec3(1e9f)) == rgb9e5(Vec3(65408)));
}
TEST(s_first, "快 人物先畫一遍深度：不畫的地方和上色的那一遍一模一樣，位置一個位元都不差") {
    // 兩邊丟掉的點不一樣，就會破洞（深度有、顏色沒有）或多畫幾層。改了 cast.frag.glsl 的 discard，castz.frag.glsl 要一起改
    const std::string a = glsl("cast.frag.glsl"), z = glsl("castz.frag.glsl"), v = glsl("cast.vert.glsl"); const std::string front = "dot(Ng, V) > 0.0 || dot(n, V) > 0.05", inside = "vF.x < 0.0 && ", shell = "k.y > 0.5";
    CHECK(times(a, "bool front = " + front) == 1 && times(z, "bool front = " + front) == 1 && times(a, "s.front = front;") == 1, "哪一面朝著鏡頭，兩邊算法不同"); CHECK(times(a, "if (" + inside + "m.k.y > 1.5 && gl_FrontFacing) { front = true;") == 1 && times(z, "float shell = matOf(vM.x).k.y; if (" + inside + "shell > 1.5 && gl_FrontFacing) front = true;") == 1, "封閉的殼照繞的方向分裡外，兩邊要一起"); for (const char* k : {"normalize(uCam.xyz - vP)", "if (dot(n, Ng) < 0.0) Ng = -Ng;", "normalize(vN)"}) CHECK(times(a, k) == 1 && times(z, k) == 1, "%s", k);
    CHECK(times(a, "discard") == 3 && times(a, "if (!s.front && !throat(vP)) discard;") == 1 && times(a, "bool inside = !s.front && " + inside + "m." + shell) == 1 && times(a, "if (inside) discard;") == 1 && times(a, "if (!inside) discard;") == 1, "cast.frag.glsl 的 discard 變了"); CHECK(times(z, "discard") == 2 && times(z, "if (!front && !throat(vP)) discard;") == 1 && times(z, "if (!front && " + inside + "shell > 0.5) discard;") == 1);
    CHECK(times(v, "invariant gl_Position;") == 1); std::string r; CHECK(readFile(joinPath(I2M_ROOT, "engine/web/render.cpp"), r)); CHECK(times(r, "x == 6 || x == 9") == 1 && times(a, "#if KIND == 6") == 1 && times(a, "#elif KIND == 9") == 1 && times(z, "#if KIND == 6 || KIND == 9") == 1, "哪幾種材質有 discard，三個地方要一樣");
}
TEST(s_read, "快 小張的圖先讀好再算：讀貼圖的迴圈裡，判斷完不再讀；也不拿算出來的編號讀寫陣列") {
    // 讀一格、判斷、再讀下一格，顯示卡就會讀一格等一格：改掉以後 under、ao、taa 各省兩成，far 只剩三分之一。畫面一樣，只有量時間才看得出來，所以用看的
    for (const char* n : {"far.frag.glsl", "fill.frag.glsl", "under.frag.glsl", "ao.frag.glsl", "taa.frag.glsl", "dofa.frag.glsl", "doft.frag.glsl", "fog.frag.glsl", "shadow.glsl"}) {
        const std::string t = glsl(n); size_t loops = 0;
        for (size_t i = 0; (i = t.find("for (", i)) != std::string::npos; i++) {
            size_t e = i + 4; int d = 0; do { d += t[e] == '(' ? 1 : t[e] == ')' ? -1 : 0; e++; } while (d && e < t.size()); while (e < t.size() && isspace((unsigned char)t[e])) e++; const size_t b = e;      // 迴圈的身體：一整塊大括號，或到分號為止
            if (t[e] == '{') { d = 0; do { d += t[e] == '{' ? 1 : t[e] == '}' ? -1 : 0; e++; } while (d && e < t.size()); } else e = t.find(';', e); const std::string in = t.substr(b, e - b); size_t last = 0; for (const char* k : {"textureLod(", "texture(", "texelFetch("}) if (const size_t p = in.rfind(k); p != std::string::npos) last = std::max(last, p + 1); if (!last) continue; loops++;
            bool asked = false; for (size_t p = 0; (p = in.find("if (", p)) != std::string::npos; p++) { size_t q = p + 3; int k = 0; do { k += in[q] == '(' ? 1 : in[q] == ')' ? -1 : 0; q++; } while (k && q < in.size()); asked |= q < last; }      // 讀的那一次就在 if 的括號裡，不算
            const bool outer = times(in, "for (") > 0, lamp = times(in, "uLamp") > 0; CHECK(outer || lamp || (!times(in, "continue") && !times(in, "break") && !asked), "%s：讀貼圖的迴圈裡，判斷完又讀：%s", n, in.substr(0, 160).c_str());      // 外面那一圈（一個方向、一盞燈）整個跳過沒有關係
        }
        CHECK(times(t, "[i") == times(t, "SPIRAL[i]") && !times(t, "[n++"), "%s：用算出來的編號讀寫陣列，整個陣列會放到記憶體裡去", n); CHECK(loops < 12, "%s：%zu", n, loops);
    }
    const std::string s = glsl("shadow.glsl"); const size_t a = s.find("float sunFlat("), b = s.find("\n}", a); CHECK(a != std::string::npos && times(s.substr(a, b - a), "for (") == 1, "sunFlat 撒點的那一段要展開");
}
TEST(s_pace, "快 跑不動就畫小一點：慢的裝置維持每秒 50 格，跑得動就慢慢加回來，不會忽大忽小") {
    for (const f64 start : {1.2e6, 0.45e6}) {                                 // 電腦、手機一開始的大小
        Device s{13, 14, 0.1, 4, 60}; s.p.area = start; s.sizes = {start}; s.run(5); const f64 fps = s.run(115), low = *std::min_element(s.sizes.begin(), s.sizes.end()); CHECK(fps >= 50, "慢五倍的顯示卡只有 %.1f 格", fps); CHECK(s.turns <= 14 && s.p.area > 0.3e6 && low > 0.3e6, "兩分鐘換了 %d 次大小，最小 %.0f", s.turns, low); for (size_t i = 1; i < s.sizes.size(); i++) if (i > 2) CHECK(s.sizes[i] < s.sizes[i - 1] * 1.3 && s.sizes[i] > s.sizes[i - 1] * 0.7, "忽然從 %.0f 變成 %.0f", s.sizes[i - 1], s.sizes[i]);
        s.a = 2.6; s.b = 2.8; s.run(200); CHECK(s.p.area == s.p.most, "變快之後要加回來：%.0f", s.p.area); const int n = s.turns; CHECK(s.run(60) > 59 && s.turns == n, "已經最大了還在換");
    }
    Device w{17, 15, 0.15, 4, 60}; w.run(10); CHECK(w.run(60) >= 49 && w.p.area < 0.5e6, "慢八倍：%.0f、粗 %d 級", w.p.area, w.p.lean);
}
TEST(s_pace_vain, "快 跑不動就畫小一點：處理器慢、或是畫面被鎖在 30 格，畫小沒有用就還回去") {
    Device c{3, 3, 0.35, 24, 60}; const f64 was = c.p.area; c.run(6); CHECK(c.p.area == was && c.p.lean > 0, "處理器慢：大小 %.0f、粗 %d 級", c.p.area, c.p.lean); CHECK(c.run(50) > 55);
    Device l{3, 3, 0.1, 3, 30}; l.run(8); CHECK(l.p.area == was && l.p.lean == 0 && l.turns <= 5, "鎖在 30 格：大小 %.0f、粗 %d 級、換了 %d 次", l.p.area, l.p.lean, l.turns); l.run(50); CHECK(l.turns <= 5, "一分鐘裡還一直試：%d 次", l.turns);
}
TEST(s_pace_blip, "快 跑不動就畫小一點：偶爾頓一下、切走分頁、還在收資料的時候慢一下，都不算") {
    Pacer p; auto go = [&](int n, f64 ms, bool loading = false) { int k = 0; for (int i = 0; i < n; i++) k += p.step(ms, 3, loading); return k; }; const f64 was = p.area; p.most = was;
    for (int i = 0; i < 20; i++) CHECK(!go(29, 1000 / 60.0) && !go(1, 120), "每半秒頓一下就變小了"); CHECK(!go(3, 5000) && !go(60, 1000 / 60.0) && p.area == was); CHECK(!go(30, 25, true) && !go(90, 1000 / 60.0, true), "收資料時慢半秒"); CHECK(go(20, 40) == 1 && p.area < was, "真的慢了要降");
}
// 打包到一半按了停：正在寫的那一份叫「名字-雜湊.keep.程序編號.tmp」，沒有人會再用到，一份就幾十 MB
TEST(s_leftover, "打包 被中斷時寫到一半的暫存檔：放了一天以上的，下次存快取時清掉；剛寫的、別人的都不動") {
    namespace fs = std::filesystem; const std::string d = tmpDir() + "/寫到一半", c = d + "/cache", f = d + "/film.json"; fs::create_directories(c); writeFile(f, R"({"title":"t","fps":12,"duration":1,"shots":[{"name":"一","from":0,"to":1,"at":[0,1.6,4],"look":[0,1,0],"fov":40}],"models":{"箱":{"make":"shape","parts":[{"box":[1,1,1]}]}},"place":[{"model":"箱","at":[0,0,0]}]})");
    const struct { const char* name; f64 hours; bool stay; } L[] = {{"scene-0123456789abcdef.keep.123.tmp", 25, false}, {"people-fedcba9876543210.keep.7.tmp", 500, false}, {"scene-0123456789abcdef.keep.124.tmp", 23, true}, {"scene-0123456789abcdef.keep.tmp", 500, true}, {"scene-0123456789abcdef.keep.12a.tmp", 500, true}, {"scene-0123456789abcdef.keep", 500, true}, {"石頭.mdl.123.tmp", 500, true}, {"mine.keep.123.tmp", 500, true}, {"scene-0123456789abcdef.keep.123.tmp.txt", 500, true}};
    Film F; CHECK(F.load(f), "影片檔讀不進來"); CHECK(fs::equivalent(F.world.cacheDir.empty() ? d : F.world.cacheDir, c), "快取在 %s", F.world.cacheDir.c_str()); for (auto& q : L) { const std::string p = c + "/" + q.name; writeFile(p, "半"); fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::minutes((int)(q.hours * 60))); }
    fs::create_directories(d + "/別處"); writeFile(d + "/別處/scene-0123456789abcdef.keep.123.tmp", "半"); const std::string link = c + "/scene-aaaaaaaaaaaaaaaa.keep.5.tmp"; std::error_code ec; fs::remove(link, ec); fs::create_symlink("../別處", link, ec);
    FileLog log; KeptScene K; const std::string k = keyScene(F, LiveSrc(), Box3{Vec3(-1, 0, -1), Vec3(1, 1, 1)}, WalkMap(), LiveGather()); keepSave(F, "scene", k, log, K); CHECK(keepLoad(F, "scene", k, log, K), "這次存的要拿得到");
    for (auto& q : L) CHECK(fileExists(c + "/" + q.name) == q.stay, "%s（放了 %.0f 小時）%s", q.name, q.hours, q.stay ? "不該刪，卻不見了" : "還在"); CHECK(fs::is_symlink(link) && fileExists(d + "/別處/scene-0123456789abcdef.keep.123.tmp"), "捷徑和別的資料夾不能動");
}
