// 瀏覽器裡的引擎（engine/web）：兩邊要對得上的名字和排法、播放和走路、打包要帶的檔案。
// 畫面本身要在瀏覽器裡看；這裡管的是「改了一邊忘了另一邊，不會報錯、只會悄悄畫錯」的那些
#include <map>
#include <set>

#include "../engine/live/comb.h"
#include "../engine/live/packer.h"
#include "../engine/scene/film.h"
#include "../engine/web/names.h"
#include "../engine/web/things.cpp"
#include "../engine/web/player.cpp"                                            // engine/web 只編給瀏覽器；不碰顯示卡的這兩份直接拿進來測
#include "../engine/web/crate.cpp"
#include "test.h"

namespace {
const std::string WEB = joinPath(I2M_ROOT, "web/live");
std::string slurp(const std::string& f) { std::string s; CHECK(readFile(f, s), "讀不到 %s", f.c_str()); return s; }
std::string between(const std::string& s, const std::string& a, const std::string& b) { const size_t i = s.find(a); if (i == std::string::npos) return ""; const size_t j = s.find(b, i + a.size()); return s.substr(i + a.size(), j == std::string::npos ? j : j - i - a.size()); }
bool word(char c) { return isalnum((unsigned char)c) || c == '_'; }
std::vector<std::string> words(const std::string& s) { std::vector<std::string> v; for (size_t i = 0; i < s.size();) { if (!word(s[i])) { i++; continue; } size_t e = i; while (e < s.size() && word(s[e])) e++; v.push_back(s.substr(i, e - i)); i = e; } return v; }
std::string bare(const std::string& s) { std::string o; size_t i = 0; while (i < s.size()) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string l = s.substr(i, e - i); const size_t c = l.find("//"); if (c != std::string::npos) l.resize(c); o += l + "\n"; i = e + 1; } return o; }      // 去掉註解

// 著色器的 #include、#if：只做這裡用得到的那幾種
struct Glsl {
    std::map<std::string, int> def; std::set<std::string> seen; std::string out;
    int value(const std::string& s) { const char* p = s.c_str(); return any(p); }
    void skip(const char*& p) { while (*p == ' ') p++; }
    int any(const char*& p) { int a = both(p); for (skip(p); !strncmp(p, "||", 2); skip(p)) { p += 2; const int b = both(p); a = a || b; } return a; }
    int both(const char*& p) { int a = cmp(p); for (skip(p); !strncmp(p, "&&", 2); skip(p)) { p += 2; const int b = cmp(p); a = a && b; } return a; }
    int cmp(const char*& p) { const int a = one(p); skip(p); for (const char* k : {"==", "!=", ">=", "<=", ">", "<"}) if (!strncmp(p, k, strlen(k))) { p += strlen(k); const int b = one(p); return k[0] == '=' ? a == b : k[0] == '!' ? a != b : k[1] == '=' ? (k[0] == '>' ? a >= b : a <= b) : k[0] == '>' ? a > b : a < b; } return a; }
    int one(const char*& p) {
        skip(p); if (*p == '!') { p++; return !one(p); } if (*p == '(') { p++; const int v = any(p); skip(p); p++; return v; } if (isdigit((unsigned char)*p)) return (int)strtol(p, (char**)&p, 10);
        std::string n; while (word(*p)) n += *p++; if (n != "defined") return def.count(n) ? def[n] : 0; skip(p); const bool b = *p == '('; if (b) p++; skip(p); n.clear(); while (word(*p)) n += *p++; if (b) p++; return (int)def.count(n);
    }
    void add(const std::string& file) {
        const std::string mine = joinPath(WEB, "glsl/" + file); std::string s = slurp(fileExists(mine) ? mine : joinPath(I2M_ROOT, "engine/gfx/shaders/" + file)); if (file == "material.glsl") s.resize(s.find("\nSurf evalSurf(")); s = bare(s);      // build.sh 也是切在這裡
        struct If { bool on, done; }; std::vector<If> st; auto live = [&] { for (auto& i : st) if (!i.on) return false; return true; }; size_t i = 0;
        while (i < s.size()) {
            size_t e = s.find('\n', i); std::string l = s.substr(i, e - i); i = e + 1; const size_t a = l.find_first_not_of(' '); if (a == std::string::npos) continue; if (l[a] != '#') { if (live()) out += l + "\n"; continue; } std::string k, r = l.substr(a + 1); { size_t q = 0; while (q < r.size() && r[q] == ' ') q++; size_t z = q; while (z < r.size() && word(r[z])) z++; k = r.substr(q, z - q); r = z < r.size() ? r.substr(z + 1) : ""; }
            const auto w = words(r); if (k == "if") st.push_back({value(r) != 0, false}); else if (k == "ifdef" || k == "ifndef") st.push_back({(def.count(w[0]) > 0) == (k == "ifdef"), false}); else if (k == "else" || k == "elif") { If& t = st.back(); t.done = t.done || t.on; t.on = !t.done && (k == "else" || value(r)); } else if (k == "endif") st.pop_back();
            else if (!live()) continue; else if (k == "include") { const std::string f = between(r, "\"", "\""); if (seen.insert(f).second) add(f); } else if (k == "define") { def[w[0]] = w.size() > 1 ? atoi(w[1].c_str()) : 0; out += r + "\n"; }
        }
        CHECK(st.empty(), "%s 的 #if 和 #endif 沒有成對", file.c_str());
    }
};
struct Uni1 { std::string type, name; };
std::vector<Uni1> uniforms(const std::string& s) {                            // 宣告而且真的用到的
    std::vector<Uni1> v; std::map<std::string, int> n; for (auto& w : words(s)) n[w]++; for (size_t i = 0; (i = s.find("uniform ", i)) != std::string::npos;) { i += 8; const size_t e = s.find_first_of(";{", i); if (e == std::string::npos || s[e] == '{') continue; std::string t = s.substr(i, e - i); for (size_t b; (b = t.find('[')) != std::string::npos;) t.erase(b, t.find(']') - b + 1); auto w = words(t); if (w[0] == "highp" || w[0] == "mediump" || w[0] == "lowp") w.erase(w.begin()); for (size_t k = 1; k < w.size(); k++) if (n[w[k]] > 1) v.push_back({w[0], w[k]}); } return v;
}
int smp(const std::string& n) { for (auto& s : SMP) if (n == s.name) return s.n; return -1; }
int uni(const std::string& n) { for (auto& u : UNI) if (n == u.name) return u.n; return -1; }
struct Field { std::string name; int bytes; };
std::vector<Field> fields(const std::string& body, std::map<std::string, int> size) {      // 「型別 名字[幾個], 名字;」→ 每一個佔多少
    std::vector<Field> v; for (size_t i = 0; i < body.size();) { const size_t e = body.find(';', i); if (e == std::string::npos) break; const std::string t = body.substr(i, e - i); i = e + 1; const auto w = words(t); if (w.empty()) continue; int one = 0; std::string n; size_t k = t.find(w[0]) + w[0].size(); CHECK(size.count(w[0]), "不認得 %s", w[0].c_str());
        while (k < t.size()) { while (k < t.size() && !word(t[k])) k++; n.clear(); while (k < t.size() && word(t[k])) n += t[k++]; if (n.empty()) break; one = size[w[0]]; while (k < t.size() && t[k] == '[') { one *= atoi(t.c_str() + k + 1); k = t.find(']', k) + 1; } v.push_back({n, one}); } } return v;
}
std::string low(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

// 平的地、一個鏡頭：夠讓播放器動起來
struct Try { Land land; Player P; f64 now = 0; int fine = 0; Try() { land.grid[0] = {{-10, -10}, 1, {0.5, 1.5, 0}, {21, 4, 21}}; land.floor.assign(21 * 21, 0.5f); P.land = &land; P.first = lookAt(D3(0, 2, 5), D3(0, 1, 0), 40, 1); P.first.focus = 5; P.first.lens = 0.01; P.seconds = 10; P.shots = {{0, 4}, {4, 10}}; P.layout(1280, 720, 1, 800); P.begin(0); } int run(int n, f64 ms = 1000 / 60.0) { int r = 0; for (int i = 0; i < n; i++) { now += ms; P.clock(now); r = P.tick(now, fine); fine = P.fine ? fine + r : 0; P.paint(); } return r; } };
Vec3 half(const LiveCluster& c) { return Vec3((f32)(c.box & 255), (f32)(c.box >> 8 & 255), (f32)(c.box >> 16 & 255)) * (c.r / 255); }      // 外接盒往三個方向各伸多少
// 眼睛在原點朝 -Z 看，十公尺外一排樹叢（18 × 4.8 公尺，每一塊 1.2 公尺見方、八千片葉子）；前面有什麼由測試填（一小格八個像素、四個數，和 far.frag.glsl 一樣：最遠的、第 4、13、32 遠的）
struct Leaves {
    LiveScene s; LiveCull c; Cam was, now; std::vector<u8> far = std::vector<u8>(160 * 90 * 4, 255); f32 move = 0; LiveQuality q; f64 FOV = 40 * RAD; M4 P = persp(FOV, 1280 / 720.0, 0.06, 160);
    Leaves() { Foliage f; Rng r(7); for (int i = 0; i < 8192; i++) { LeafRec l; l.p = Vec3(r.range(0, 1.2f), r.range(0, 1.2f), r.range(-1.2f, 0)); l.q = Quat(); l.L = 0.08f; l.W = 0.05f; f.leaf.push_back(l); } const u32 m = s.add(f, nullptr, {}, 0, {0}, {0}, {Vec4()}, 0); for (int y = 0; y < 4; y++) for (int x = 0; x < 15; x++) { Mat34 M; M.m[0][3] = (f32)x * 1.2f - 9; M.m[1][3] = (f32)y * 1.2f - 2.4f; M.m[2][3] = -10; s.place(M, m, Vec3(1), 1, 0, 0, 3); } s.finish(); was = now = lookAt(D3(), D3(0, 0, -1), 40, 1); }
    static u8 code(f32 z) { return (u8)ceilf(log2f(z) * 34); }
    template <class F> void front(F f) { for (int y = 0; y < 90; y++) for (int x = 0; x < 160; x++) { const std::array<u8, 4> v = f(x, y); memcpy(&far[(size_t)(y * 160 + x) * 4], v.data(), 4); } }
    f64 run(bool occ = true) {                                                // 要畫的三角形
        LiveView v; Plane pl[6]; planes(mul(P, viewOf(now.pos, now.R, now.U, now.F)), pl); for (int i = 0; i < 6; i++) for (int k = 0; k < 4; k++) v.pl[i][k] = (f32)pl[i].p[k]; v.eye = now.pos.v3(); v.ppm = (f32)(720 / (2 * tan(FOV / 2))); v.q = q; v.occ = occ; const M4 o = mul(P, viewOf(was.pos, was.R, was.U, was.F)); memcpy(v.ovp, o.m, 64); v.px = P[0]; v.py = P[5]; v.move = move; v.slack = 0.05f;
        for (int i = 0; i < 4; i++) { const D3 d = now.F + now.R * ((i & 1 ? 1 : -1) / (f64)P[0]) + now.U * ((i & 2 ? 1 : -1) / (f64)P[5]); const f64 z = dot(d, was.F), x = dot(d, was.R) / z * P[0], y = dot(d, was.U) / z * P[5]; v.side[0] = mmax(v.side[0], (f32)(-1 - x)); v.side[1] = mmax(v.side[1], (f32)(x - 1)); v.side[2] = mmax(v.side[2], (f32)(-1 - y)); v.side[3] = mmax(v.side[3], (f32)(y - 1)); }
        c.depth(far.data(), 160, 90); c.run(s, v); return c.tris;
    }
    f64 area() const { f64 a = 0; for (auto& i : c.inst) a += (f64)(i.mn >> 16) / 256 * i.s * i.s; return a; }      // 畫出來的葉子一共蓋住多少（幾片原本大小的）
    template <class F> int drawn(F pick, int* all) const {                    // 挑出來的那些小叢裡，有幾叢要畫。pick(左邊到哪裡、右邊到哪裡)：在十公尺外那個平面上（從眼睛看過去）
        std::set<std::pair<u32, u32>> in; for (auto& i : c.inst) in.insert({i.item, i.first & 0xffffff}); int n = 0; *all = 0; for (u32 k = 0; k < s.items.size(); k++) for (auto& q : s.cl) { const Vec3 p(q.c.x + s.items[k].m[3], q.c.y + s.items[k].m[7], q.c.z + s.items[k].m[11]); const f32 z = -10 / p.z; const f32 r = half(q).x; if (pick((p.x - r) * z, (p.x + r) * z)) { ++*all; n += (int)in.count({k, q.first[0]}); } } return n;
    }
};
}  // namespace

TEST(w_hide, "引擎 整個躲在牆後面的不畫，轉頭才露出來的那一條照畫") {
    Leaves L; const u8 near = Leaves::code(5); const f64 all = L.run(false); CHECK(all > 10000 && L.run() == all, "前面空空的，一片都不能少：%.0f、%.0f", L.c.tris, all);
    L.front([&](int, int) { return std::array<u8, 4>{near, near, near, near}; }); CHECK(L.run() == 0, "五公尺外一整面牆，後面還畫了 %.0f 個三角形", L.c.tris);
    // 牆擋住左半邊：整叢在牆後面的不見，碰到右半邊的都在。鏡頭挪了七十公分，靠近牆邊的要多留一些
    int n, all2; L.front([&](int x, int) { const u8 a = x < 80 ? near : 255; return std::array<u8, 4>{a, a, a, a}; }); L.run(); n = L.drawn([](f32 a, f32 b) { return b < -0.4f && a > -6; }, &all2); CHECK(n == 0 && all2 > 30, "牆後面 %d 叢，畫了 %d 叢", all2, n); n = L.drawn([](f32 a, f32 b) { return b > 0 && a < 6; }, &all2); CHECK(n == all2 && n > 30, "露出來的 %d 叢，只畫了 %d 叢", all2, n);
    const auto edge = [](f32, f32 b) { return b < -0.5f && b > -0.62f; }; const int still = L.drawn(edge, &all2); L.move = 0.7f; L.run(); n = L.drawn(edge, &all2); CHECK(all2 > 30 && still < all2 / 10 && n > all2 * 0.4, "牆邊的 %d 叢，沒動的時候留 %d、鏡頭挪了七十公分留 %d", all2, still, n);
    // 往右轉八度：原本在畫面外的那一條，不知道前面有沒有東西
    L.move = 0; L.now = lookAt(D3(), D3(sin(8 * RAD), 0, -cos(8 * RAD)), 40, 1); const f32 at = (f32)(10 / L.P[0]); L.front([&](int, int) { return std::array<u8, 4>{near, near, near, near}; }); L.run(); n = L.drawn([&](f32 a, f32 b) { return a > at + 0.4f && b < 8.6f; }, &all2); CHECK(all2 > 5 && n == all2, "轉頭之後新露出來的 %d 叢，只畫了 %d 叢", all2, n); n = L.drawn([&](f32, f32 b) { return b < at - 0.5f; }, &all2); CHECK(n == 0 && all2 > 100, "其餘 %d 叢都躲著，畫了 %d 叢", all2, n);
}

TEST(w_veil, "引擎 只從小洞露出來的畫粗一點，蓋住的面積一樣；從一整個開口看出去的幾乎照舊") {
    Leaves L; const u8 near = Leaves::code(5); const f64 all = L.run(false), full = L.area(); L.front([&](int, int) { return std::array<u8, 4>{255, near, near, near}; }); const f64 few = L.run(); CHECK(few < all * 0.35 && fabs(L.area() / full - 1) < 0.25, "每一小格只有一兩個洞：三角形剩 %.2f、面積 %.2f", few / all, L.area() / full); LOG("    一兩個洞：三角形剩 %.2f、面積 %.2f", few / all, L.area() / full);
    L.front([&](int, int) { return std::array<u8, 4>{255, 255, near, near}; }); const f64 some = L.run(); CHECK(some > few * 1.3 && some < all * 0.6, "洞多一點就畫細一點：%.2f、%.2f", some / all, few / all);
    L.front([&](int x, int y) { const u8 a = x % 4 < 2 && y % 4 < 2 ? 255 : near; return std::array<u8, 4>{a, a, a, a}; }); const f64 open = L.run(); L.q.win = 9; const f64 none = L.run(); CHECK(open > none * 1.08 && open < all, "整格都看得穿的是開口，畫得比零星的小洞細：三角形剩 %.2f、%.2f", open / all, none / all); LOG("    開口：三角形剩 %.2f（當成零星的小洞是 %.2f）", open / all, none / all);
}

TEST(w_brim, "引擎 從牆頭、牆角露出一點點的樹叢：放大的葉子不會整片伸到牆外面") {
    // 牆的邊切在一小格的中間：那一格只有一兩個點看得過去。以前當成零星的小洞，葉子放大到四五倍，牆外面又沒有東西把它裁掉
    Leaves L; const u8 near = Leaves::code(5); const f64 cell = 720 / (2 * tan(L.FOV / 2)) / 8; std::map<u32, const LiveCluster*> of; for (auto& q : L.s.cl) of[q.first[0]] = &q;
    for (int way = 0; way < 4; way++) for (int at = 40; at < 56; at++) {      // 牆外面是上、下、右、左；at：牆的邊在哪一格
        const int side = way == 0 ? at : way == 1 ? 90 - at : way == 2 ? 30 + at : 130 - at; const bool up = way == 0 || way == 2; auto over = [&](int x, int y) { return up ? (way ? x : y) - side : side - (way == 1 ? y : x); };
        L.front([&](int x, int y) { const int d = over(x, y); const u8 a = d > 0 ? 255 : near; return std::array<u8, 4>{d >= 0 ? (u8)255 : near, a, a, a}; }); L.run(); f64 out = -99, big = 0;
        for (auto& i : L.c.inst) { const LiveCluster& C = *of[i.first & 0xffffff]; const f32* m = L.s.items[i.item].m; const f64 z = -(C.c.z + m[11]), c = way < 2 ? (C.c.y + m[7]) / z * cell + 45 : (C.c.x + m[3]) / z * cell + 80, r = ((way < 2 ? half(C).y : half(C).x) + C.size * (i.s - 1)) / z * cell; if (i.s < 2) continue; const f64 o = up ? c + r - side - 1 : side - c + r; if (o > out) { out = o; big = i.s; } }
        CHECK(L.c.inst.size() > 20 && out < 0.5, "第 %d 種牆，切在第 %d 格：畫了 %zu 叢，放大 %.1f 倍的葉子伸出去 %.1f 格（一格八個像素）", way, at, L.c.inst.size(), big, out); if (out >= 0.5) return; }
    f32 most = 0; L.front([&](int, int) { return std::array<u8, 4>{255, near, near, near}; }); L.run(); for (auto& i : L.c.inst) most = mmax(most, i.s); CHECK(most > 2, "到處都是小洞的照舊畫粗：最多只放大 %.1f 倍", most);
}

TEST(w_mix, "引擎 同一叢裡有小花瓣也有大葉子：遠看時花瓣放大，葉子不會跟著變成一大片") {
    // 傘形花：三百片六公釐的花瓣、十二片五公分的葉子。以前照整叢的平均一起放大，幾株站得遠的就變成一片片大三角形
    Leaves L; L.s = LiveScene(); Foliage f; Rng r(5); auto leaf = [&](f32 l, f32 y0) { LeafRec q; q.p = Vec3(r.range(-0.1f, 0.1f), r.range(y0, 0.6f), r.range(-0.1f, 0.1f)); q.q = Quat(); q.L = l; q.W = l * 0.6f; f.leaf.push_back(q); }; for (int i = 0; i < 300; i++) leaf(0.006f, 0.5f); for (int i = 0; i < 12; i++) leaf(0.05f, 0);
    const u32 m = L.s.add(f, nullptr, {}, 0, {0}, {0}, {Vec4()}, 0); const f32 at[5] = {2, 5, 10, 16, 25}; for (int i = 0; i < 5; i++) { Mat34 M; M.m[0][3] = at[i] * (f32)(i - 2) * 0.12f; M.m[1][3] = -0.3f; M.m[2][3] = -at[i]; L.s.place(M, m, Vec3(1), 1, 0, 0, 3); } L.s.finish(); L.run(false);
    std::map<u32, const LiveCluster*> of; for (auto& q : L.s.cl) of[q.first[0]] = &q; const f32 ppm = (f32)(720 / (2 * tan(L.FOV / 2))); f64 area[5] = {}, full = 0; for (auto& q : f.leaf) full += (f64)q.L * q.L; f32 most = 0;
    for (auto& i : L.c.inst) {
        const LiveCluster& C = *of[i.first & 0xffffff]; const f32 d = -L.s.items[i.item].m[11]; const f64 n = (f64)(i.mn >> 16) / 256; f32 big = 0; f64 sq = 0; for (u32 k = 0; k < C.n[0]; k++) { const f32 l = 0.002f * exp2f((f32)(L.s.leaf[C.first[0] + k].w[1] >> 16 & 255) / 28); big = mmax(big, l); sq += l * l * mclamp((n - k) / mmax(1.0, 0.1 * n), 0.0, 1.0); }      // 最後一成慢慢縮掉，和 plant.vert.glsl 的 keep 一樣
        const f32 was = big * ppm / d, now = was * i.s; if (i.s > 1.01f) most = mmax(most, now); CHECK(i.s <= 1.01f || now < L.q.leafPx * 3, "%.0f 公尺外：原本 %.1f 個像素的葉子，放大 %.1f 倍變成 %.1f 個像素", d, was, i.s, now); for (int k = 0; k < 5; k++) if (fabsf(at[k] - d) < 0.1f) area[k] += i.s * i.s * sq;
    }
    for (int k = 0; k < 5; k++) CHECK(area[k] > full * 0.7 && area[k] < full * 2, "%.0f 公尺外：蓋住的面積是原本的 %.2f 倍（十二片葉子只抽幾片，差一點是運氣；以前是 18 倍）", at[k], area[k] / full); LOG("    放大過的葉子最長 %.1f 個像素；蓋住的面積 %.2f、%.2f、%.2f、%.2f、%.2f 倍", most, area[0] / full, area[1] / full, area[2] / full, area[3] / full, area[4] / full);
}

TEST(w_comb, "引擎 頭髮 分成幾束、只留露得出來的，留下的次序不變") {
    // 半顆頭，兩百根引導髮，兩萬根髮絲
    CastHair h; h.pts = 4; h.segs = 6; h.count = 20000; Rng r(3); for (int i = 0; i < 200; i++) { const f32 y = r.f(), a = r.range(0, TAU), q = sqrtf(1 - y * y); const Vec3 n(q * cosf(a), y, q * sinf(a)); h.n.push_back(n); h.len.push_back(0.1f); for (int k = 0; k < 4; k++) h.rest.push_back(n * (0.1f + 0.03f * (f32)k)); } for (u32 i = 0; i < 200; i++) { u32 b = 0, c = 0; f32 d1 = 9, d2 = 9; for (u32 k = 0; k < 200; k++) { const f32 d = dist(h.rest[i * 4], h.rest[k * 4]); if (k == i) continue; if (d < d1) { d2 = d1; c = b; d1 = d; b = k; } else if (d < d2) { d2 = d; c = k; } } h.tuft.push_back({{i, b, c}, 100, false}); }
    for (int i = 0; i <= 16; i++) { h.q[0][i] = 0.03f * (f32)i; h.q[1][i] = 0.6f; } std::vector<CastStrand> v; h.roll(h.count, v); CHECK(v.size() == 20000); typedef std::pair<f32, f32> Key; auto key = [](const CastStrand& s) { return Key(s.curl, s.tw); }; std::map<Key, u32> was; for (u32 i = 0; i < v.size(); i++) was[key(v[i])] = i; CHECK(was.size() == v.size());
    auto chain = [&](const std::vector<HairLock>& K) { u32 at = 0; bool ok = true; for (auto& l : K) { ok = ok && l.at == at && l.n > 0; at += l.n; u32 last = 0; for (u32 i = l.at; i < l.at + l.n && i < v.size(); i++) { const u32 o = was.count(key(v[i])) ? was[key(v[i])] : 0; ok = ok && (i == l.at || o > last); last = o; } } return ok && at == v.size(); };      // 一束接一束，束裡面還是照原來的先後
    auto K = hairLocks(h, v); std::set<Key> all; f64 wide = 0; for (auto& s : v) all.insert(key(s)); CHECK(K.size() == 8 && all.size() == 20000 && chain(K), "分成 %zu 束", K.size()); for (auto& l : K) { Box3 b; std::set<u32> g(l.g.begin(), l.g.end()); bool ok = true; for (u32 i = l.at; i < l.at + l.n; i++) for (int e = 0; e < 3; e++) if (v[i].w[e] > 0) { ok = ok && g.count(v[i].g[e]); b.add(h.rest[v[i].g[e] * 4]); } CHECK(ok, "束裡的髮絲用到清單以外的引導髮：包住它的球會太小"); wide += len(b.hi - b.lo) / (f64)K.size(); } CHECK(wide < 0.19, "一束的髮根要靠在一起：平均 %.2f 公尺寬（整顆頭 0.3）", wide);
    // 四成露在外面，露多少從一點到一百點都有：露得多的全留；露得少的抽籤，抽中的加寬，加起來蓋住的面積不變
    std::vector<u32> hit(v.size()); std::map<Key, u32> px; f64 total = 0, area = 0; size_t out = 0, big = 0, kept = 0; for (u32 i = 0; i < v.size(); i++) { hit[i] = hash32(i) % 5 < 2 ? 1 + hash32(i + 9) % 100 : 0; px[key(v[i])] = hit[i]; total += hit[i]; out += hit[i] > 0; big += hit[i] > 50; } const size_t n = hairKeep(hit.data(), 0.8f, K, v);
    bool none = false; for (auto& s : v) { const u32 h = px[key(s)]; none = none || !h; kept += h > 50; area += h * (1 + (s.rnd >> 16) / 64.0); } CHECK(n == v.size() && n < out * 0.85 && kept == big && !none && chain(K), "露出來的 %zu 根，留了 %zu 根；露得多的 %zu 根留了 %zu 根", out, n, big, kept); CHECK(fabs(area / total - 1) < 0.015, "蓋住的面積變成 %.3f 倍", area / total);
    hit.assign(v.size(), 0); CHECK(hairKeep(hit.data(), 0.9f, K, v) == n && chain(K), "照片全黑（顯示卡沒畫出來）就全部留著");
}

TEST(w_names, "引擎 著色器裡的名字都接得到，同一個程式的貼圖不會搶同一格") {
    struct Pr { const char *vs, *fs; std::vector<std::vector<const char*>> d; }; std::vector<std::vector<const char*>> kinds, shapes; for (const char* k : {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17"}) kinds.push_back({"KIND", k, "N", ""}); for (const char* k : {"LEAF7", "LEAF13", "LEAF2", "LEAF1", "PINNA", "STEM", "BLADE", "FUZZ"}) { shapes.push_back({k, "1", "N", ""}); shapes.push_back({k, "1", "SHADOW", "1"}); }
    const char *V = "full.vert.glsl", *C = "clear.frag.glsl"; std::vector<Pr> all = {{"solid.vert.glsl", "solid.frag.glsl", kinds}, {"cast.vert.glsl", "cast.frag.glsl", kinds}, {"cast.vert.glsl", "castz.frag.glsl", kinds}, {"cast.vert.glsl", "cast.frag.glsl", {{"KIND", "9", "LINING", "1", "N", ""}}}, {"plant.vert.glsl", "plant.frag.glsl", shapes}, {"cast.vert.glsl", "slab.frag.glsl", {{"SHADOW", "1", "SLAB", "1"}}}, {"hair.vert.glsl", "hair.frag.glsl", {{"N", ""}}}}; for (const char* v : {"solid.vert.glsl", "cast.vert.glsl", "hair.vert.glsl", "plant.vert.glsl"}) all.push_back({v, "none.frag.glsl", {{"SHADOW", "1", "LEAF2", "1"}}}); all.push_back({"hair.vert.glsl", "who.frag.glsl", {{"SHADOW", "1", "WHO", "1"}}}); all.push_back({"hair.vert.glsl", "veil.frag.glsl", {{"SHADOW", "1", "VEIL", "1"}}});
    for (const char* k : {"TINT", "SOLID", "BACK", "ADD"}) { all.push_back({"solid.vert.glsl", C, {{"KIND", "18", "N", "", k, "1"}}}); all.push_back({"cast.vert.glsl", C, {{"MOVING", "1", "N", "", k, "1"}}}); } for (const char* f : {"ao", "far", "fog", "light", "taa", "acc", "dofa", "doft", "dofg", "dofu", "down", "up", "post", "probe", "env", "noise", "fill", "under", "glow", "hairpt"}) all.push_back({V, strdup((std::string(f) + ".frag.glsl").c_str()), {{"N", "", "FOG_DIV", "4", "FOG_N", "16"}}});
    std::set<std::string> have; int programs = 0; size_t most = 0; for (auto& p : all) for (auto& d : p.d) for (int rich = 0; rich < 2; rich++) {
        std::map<std::string, int> def; bool shadow = false; for (size_t i = 0; i < d.size(); i += 2) { if (std::string(d[i]) == "N") { if (rich) { def["GLOSS"] = 1; def["LAMPS"] = 1; def["STEPS"] = 22; def["ENVN"] = 12; } } else def[d[i]] = atoi(d[i + 1]); shadow |= std::string(d[i]) == "SHADOW"; } if (rich && shadow) continue; programs++; std::map<int, std::string> at; std::string what = std::string(p.vs) + "＋" + p.fs; for (auto& q : def) what += " " + q.first + "=" + std::to_string(q.second);
        for (const char* f : {p.vs, p.fs}) { have.insert(f); Glsl g; g.def = def; g.add(f); size_t n = 0; for (auto& u : uniforms(g.out)) { if (u.type.find("sampler") != std::string::npos) { n++; const int s = smp(u.name); CHECK(s >= 0, "%s 用到 %s，names.h 裡沒有：會讀到別張貼圖", what.c_str(), u.name.c_str()); auto& o = at[s]; CHECK(o.empty() || o == u.name, "%s：%s 和 %s 都插在第 %d 格", what.c_str(), o.c_str(), u.name.c_str(), s); o = u.name; } else { static const std::map<std::string, int> N{{"float", 1}, {"vec2", 2}, {"vec3", 3}, {"vec4", 4}}; const int k = uni(u.name), w = N.count(u.type) ? N.at(u.type) : -1; CHECK(k == w || (u.name == "uGlow" && k == 0), "%s 用到 %s %s，names.h 寫的是 %d 個數（-1：沒有這個名字）", what.c_str(), u.type.c_str(), u.name.c_str(), k); } } CHECK(n <= 16, "%s 的 %s 要 %zu 張貼圖：手機最多 16 張", what.c_str(), f, n); most = mmax(most, n); }
    }
    for (auto& e : std::filesystem::directory_iterator(joinPath(WEB, "glsl"))) { const std::string n = e.path().filename().string(); if (n.find(".frag.") != std::string::npos || n.find(".vert.") != std::string::npos) CHECK(have.count(n), "%s 沒有檢查到：把它加進上面的清單", n.c_str()); } LOG("    %d 種程式，一個著色器最多 %zu 張貼圖", programs, most);
}

// 著色器裡每一塊 uniform：名字 → 幾個位元組（std140；這裡的欄位都是 16 的倍數，不必補空隙）
std::map<std::string, int> blocks(const std::string& s, int mats) {
    std::map<std::string, int> o; for (size_t i = 0; (i = s.find("uniform ", i)) != std::string::npos;) { i += 8; const size_t e = s.find_first_of(";{", i); if (e == std::string::npos || s[e] == ';') continue; std::string b = s.substr(e + 1, s.find('}', e) - e - 1); for (size_t k; (k = b.find("[MATS]")) != std::string::npos;) b.replace(k, 6, "[" + std::to_string(mats) + "]"); int n = 0; for (auto& f : fields(b, {{"mat4", 64}, {"vec4", 16}, {"uvec4", 16}, {"LampU", 64}, {"Mat", 96}})) n += f.bytes; o[words(s.substr(i, e - i))[0]] = n; } return o;
}
TEST(w_mats, "引擎 材質很多的場景：表格分成幾塊，每一塊蘋果的顯示卡都放得下") {
    for (int want : {1, 160, 161, 170, 171, 300, 340, 341, 680, 1360, 1530, 1531, 1700}) {
        const int n = (int)matBlocks((size_t)want), M = want > 160 ? n * (int)MATS_BLOCK : 160; Glsl g; g.def = {{"LAMPS", 1}, {"GLOSS", 1}}; if (want > 160) g.def["MATS"] = M; g.add("hair.frag.glsl"); const auto b = blocks(g.out, M); int have = 0, tables = 0; for (auto& q : b) { CHECK(q.second > 0 && q.second <= 16384, "%d 種材質：%s 有 %d 位元組，蘋果的顯示卡一塊只給 16384", want, q.first.c_str(), q.second); if (q.first.rfind("Mats", 0) == 0) { tables++; have += q.second / 96; } }
        CHECK(tables == n && have >= want && b.count("Frame") && b.count("Lamps") && b.size() <= 12, "%d 種材質：分成 %d 塊（應該 %d）、放得下 %d 種，一共用了 %zu 塊 uniform（最多 12）", want, tables, n, have, b.size()); CHECK((g.out.find("Mat matOf(int i)") != std::string::npos) == (want > 170), "%d 種：170 種以內不該多繞一圈", want);
    }
    CHECK(MATS_MOST == (12 - 2) * MATS_BLOCK && MATS_BLOCK * 96 <= 16384 && (MATS_BLOCK + 1) * 96 > 16384);
    // 超過上限：馬上說，不要烘了十幾分鐘的光才發現
    std::string mats, parts; const int over = (int)MATS_MOST + 1; for (int i = 0; i < over; i++) { mats += strf("%s\"m%d\":{\"from\":\"paint\",\"rough\":%g}", i ? "," : "", i, 0.1 + i * 0.0004); } std::string models, place; for (int i = 0; i < over; i += 200) { parts.clear(); for (int k = i; k < mmin(over, i + 200); k++) parts += strf("%s{\"box\":[0.1,0.1,0.1],\"at\":[%d,0,0],\"material\":\"m%d\",\"round\":0}", k > i ? "," : "", k, k); models += strf("%s\"a%d\":{\"make\":\"shape\",\"parts\":[", i ? "," : "", i) + parts + "]}"; place += strf("%s{\"model\":\"a%d\",\"at\":[0,0,0]}", i ? "," : "", i); }
    const std::string f = tmpDir() + "/toomany.json"; writeFile(f, "{\"title\":\"x\",\"duration\":1,\"sky\":{},\"materials\":{" + mats + "},\"models\":{" + models + "},\"place\":[" + place + "],\"shots\":[{\"name\":\"a\",\"from\":0,\"to\":1,\"at\":[0,1,5],\"look\":[0,0,0],\"fov\":40}]}"); LivePack P; std::string err; const f64 t0 = nowSec(); const bool ok = packFilm(f, PackOpt(), P, &err); CHECK(!ok && err.find("1701 種") != std::string::npos && err.find("1700") != std::string::npos, "超過上限沒有說：%d「%s」", ok, err.c_str()); LOG("    超過上限：%.1f 秒就說了", nowSec() - t0);
}

TEST(w_thin, "引擎 植物和頭髮的頂點只帶幾個數：帶得多，顯示卡光是搬資料就慢") {
    auto carry = [](const char* f, const std::map<std::string, int>& def) { Glsl g; g.def = def; g.add(f); const std::string& o = g.out; int n = 0; for (size_t i = 0; (i = o.find("out ", i)) != std::string::npos;) { i += 4; const std::string t = o.substr(i, o.find(';', i) - i); if (t.find_first_of("()") != std::string::npos || word(o[i - 5])) continue; for (auto& w : words(t)) if (w == "highp" || w == "mediump" || w == "lowp") continue; else { const std::string T = w == "ON" ? words(o.substr(o.find("ON ") + 3, 8))[0] : w; const int c = T.find("vec") != std::string::npos ? T.back() - '0' : 1; n += c * (1 + (int)std::count(t.begin(), t.end(), ',')); break; } } return n; };      // 宣告的 out 加起來幾個數（函式的參數不算）
    int most = 0; for (const char* k : {"LEAF7", "LEAF13", "LEAF2", "LEAF1", "PINNA", "STEM", "BLADE", "FUZZ"}) { const int n = carry("plant.vert.glsl", {{k, 1}}); most = mmax(most, n); CHECK(n >= 3 && n <= 5, "%s 每個頂點帶 %d 個數：多出來的請改到像素那裡查（leaf.glsl）", k, n); } const int h = carry("hair.vert.glsl", {{"LAMPS", 1}}); CHECK(h == 2, "髮絲每個頂點帶 %d 個數", h); CHECK(carry("cast.vert.glsl", {}) > 30); LOG("    植物最多 %d 個、髮絲 %d 個", most, h);
}

TEST(w_layout, "引擎 每一格的數值和燈：著色器和 C++ 排得一樣") {
    const std::string h = bare(slurp(joinPath(I2M_ROOT, "engine/web/render.h"))); const std::map<std::string, int> G{{"mat4", 64}, {"vec4", 16}, {"uvec4", 16}, {"LampU", 64}}, C{{"f32", 4}, {"u32", 4}, {"LampRow", 64}};
    const auto a = fields(between(bare(slurp(joinPath(WEB, "glsl/frame.glsl"))), "uniform Frame {", "}"), G), b = fields(between(h, "struct Frame {", "}"), C); CHECK(a.size() == b.size() && a.size() > 20, "Frame：著色器 %zu 個、C++ %zu 個", a.size(), b.size());
    for (size_t i = 0; i < mmin(a.size(), b.size()); i++) CHECK(a[i].bytes == b[i].bytes && low(a[i].name).find(low(b[i].name)) != std::string::npos, "Frame 第 %zu 個：著色器是 %s（%d 位元組），C++ 是 %s（%d）", i, a[i].name.c_str(), a[i].bytes, b[i].name.c_str(), b[i].bytes);
    const std::string l = bare(slurp(joinPath(WEB, "glsl/lamps.glsl"))); const auto c = fields(between(l, "uniform Lamps {", "}"), G), d = fields(between(h, "struct Lights {", "}"), C); CHECK(c.size() == d.size() && c.size() == 5, "Lamps：著色器 %zu 個、C++ %zu 個", c.size(), d.size()); for (size_t i = 0; i < mmin(c.size(), d.size()); i++) CHECK(c[i].bytes == d[i].bytes && (c[i].name == "uLamp" ? d[i].name == "lamp" : tolower(c[i].name.back()) == d[i].name[0]), "Lamps 第 %zu 個：%s（%d）、%s（%d）", i, c[i].name.c_str(), c[i].bytes, d[i].name.c_str(), d[i].bytes);
    const auto e = fields(between(l, "struct LampU {", "}"), G), f = fields(between(h, "struct LampRow {", "}"), C); CHECK(e.size() == 4 && f.size() == 4); for (size_t i = 0; i < mmin(e.size(), f.size()); i++) CHECK(e[i].name == f[i].name && e[i].bytes == f[i].bytes, "一盞燈的第 %zu 個：%s、%s", i, e[i].name.c_str(), f[i].name.c_str());
}

TEST(w_format, "引擎 場景資料是第幾版：C++、網頁、房間的程式寫的是同一個數字") {
    for (const char* f : {"web/live/parcel.mjs", "web/nomen/code.mjs"}) CHECK(slurp(joinPath(I2M_ROOT, f)).find(strf("FORMAT = %d;", LIVE_FORMAT)) != std::string::npos, "%s 的 FORMAT 不是 %d", f, LIVE_FORMAT);
}
TEST(w_lists, "引擎 網頁直接讀的那幾塊記憶體：名字和次序兩邊一樣") {
#define I2M_E(n) #n,
    const std::vector<std::string> want = {I2M_PANEL(I2M_E)};
#undef I2M_E
    CHECK(words(between(slurp(joinPath(WEB, "engine.mjs")), "PANEL = \"", "\"")) == want, "engine.mjs 的 PANEL 和 player.h 的 I2M_PANEL 不一樣"); const std::string p = slurp(joinPath(WEB, "peek.mjs")), h = bare(slurp(joinPath(I2M_ROOT, "engine/web/render.h")));
    std::vector<std::string> k; const std::string s = between(h, "struct Knobs {", "}"); { std::string n; for (size_t i = 0; i < s.size(); i++) if (s[i] == '=') { size_t e = i; while (e && !word(s[e - 1])) e--; size_t b = e; while (b && word(s[b - 1])) b--; k.push_back(s.substr(b, e - b)); } } std::vector<std::string> js = words(between(p, "I = spot(X, kn, \"", "\"")); for (auto& w : words(between(p, "D = spot(X, kn + 48, [", "]"))) js.push_back(w); CHECK(js == k && k.size() == 14, "peek.mjs 讀的開關和 render.h 的 Knobs 不一樣（%zu、%zu 個）", js.size(), k.size());
    CHECK(words(between(p, "me = spot(X, X.me(), \"", "\"")).size() == sizeof(Me) / 8, "peek.mjs 的 me 和 player.h 的 Me 個數不一樣"); CHECK(words(between(p, "CAM = \"", "\"")).size() == 23);
}

TEST(w_along, "引擎 存好的鏡頭連起來播放，和 render --shots 算出來的是同一條路") {
    std::vector<Key> K = {{1, {1, 1.5, 4}, {0, 1, 0}, 40, 0.01, 4, 1.2}, {2.5, {2, 1.2, 3}, {0.4, 1.1, -0.5}, 30, 0.02, 3, 1.4}, {3, {-1, 1.8, 3.5}, {0.2, 0.9, 0.3}, 55, 0, 6, 0.9}, {6, {-3, 0.8, 1}, {0, 1.4, 0}, 24, 0.03, 2.5, 1}}; Json d = Json::obj(), a = Json::arr(), s = Json::obj(), keys = Json::arr();
    for (auto& k : K) { Json q = Json::obj(), at = Json::arr(), lk = Json::arr(); for (int i = 0; i < 3; i++) { at.push(Json(k.at[i])); lk.push(Json(k.look[i])); } q.set("t", Json(k.t)); q.set("at", at); q.set("look", lk); q.set("fov", Json(k.fov)); q.set("lens", Json(k.lens)); q.set("focus", Json(k.focus)); q.set("exposure", Json(k.exposure)); keys.push(q); }
    s.set("name", Json("一")); s.set("from", Json(0.0)); s.set("to", Json(7.0)); s.set("keys", keys); a.push(s); d.set("title", Json("x")); d.set("duration", Json(7.0)); d.set("shots", a); Film F; F.world.useCache = false; if (!F.open(d, "x.json")) { CHECK(false, "%s", F.ctx.errors.empty() ? "" : F.ctx.errors[0].c_str()); return; }
    f64 far = 0, off = 0; for (f64 t = 0.5; t < 6.9; t += 0.13) { const Camera c = F.camera((f32)t); const Cam m = along(K, t); far = fmax(far, len(m.pos - D3(c.pos))); far = fmax(far, len(m.F - D3(c.fwd()))); off = fmax(off, fmax(fabs(m.fov - c.fovy), fmax(fabs(m.lens - c.lens), fmax(fabs(m.focus - c.focus), fabs(m.exposure - c.exposure))))); } CHECK(far < 2e-4 && off < 1e-3, "位置和方向最多差 %.5f、視角光圈對焦曝光最多差 %.5f", far, off);
}

TEST(w_play, "引擎 播放、倒轉、一格一格、拖時間軸、慢動作，播完從頭來") {
    Try q; Player& P = q.P; q.run(60); CHECK(fabs(P.t - 1) < 0.02, "一秒走了 %.3f", P.t); P.nextSpeed(); q.run(60); CHECK(fabs(P.t - 1.5) < 0.03 && P.panel.speed == 0.5, "慢一半：%.3f", P.t); P.nextSpeed(); P.nextSpeed(); P.nextSpeed(); P.turnBack(); q.run(60); CHECK(fabs(P.t - 0.5) < 0.03 && P.panel.back == 1, "倒轉：%.3f", P.t); q.run(40); CHECK(P.t > 9.7 && P.t < 10, "倒過頭要接到最後：%.3f", P.t); P.turnBack(); q.run(30); CHECK(P.t < 0.4, "播完從頭來：%.3f", P.t);
    P.seek(3); P.step(1); CHECK(!P.play && fabs(P.t - 73 / 24.0) < 1e-9, "進一格：%.4f", P.t); P.step(-1); P.step(-1); CHECK(fabs(P.t - 71 / 24.0) < 1e-9, "退兩格：%.4f", P.t); P.toggle(); P.scrub(0, 0.5); CHECK(!P.play); P.scrub(1, 0.8); q.run(5); CHECK(fabs(P.t - 8) < 1e-9, "拖著的時候時間不走：%.3f", P.t); P.scrub(2, 0); q.run(6); CHECK(P.play && P.t > 8.05 && P.panel.shot == 1, "放開接著播：%.3f、第 %.0f 個鏡頭", P.t, P.panel.shot); P.seek(99); CHECK(P.t == 10); { Try n; CHECK(!n.P.touched); n.P.seek(6); CHECK(n.P.touched, "用方向鍵換了時間，人物收齊的時候就不能再跳回開場"); }
}

TEST(w_slow, "引擎 顯示卡慢五倍：兩秒內畫小到每秒 50 格以上，停下來還是算到最大，再播回到剛才的大小") {
    Try q; Player& P = q.P; auto play = [&](f64 sec) { const f64 from = q.now; int n = 0; while (q.now - from < sec * 1000) { q.run(1, fmax(1000 / 60.0, 13 + 14e-6 * P.rw * P.rh)); n++; } return n / sec; }; play(2.5); const f64 fps = play(10); CHECK(fps >= 50, "只有 %.1f 格（%d×%d）", fps, P.rw, P.rh);
    const int w = P.rw; P.toggle(); q.run(200); CHECK(P.fine && (f64)P.rw * P.rh > 1280 * 720 * 0.94, "停下來：%d×%d", P.rw, P.rh); P.toggle(); play(1); CHECK(abs(P.rw - w) < 8, "停一下再播，大小從 %d 變成 %d", w, P.rw);
}
TEST(w_rest, "引擎 停下來會細修到最細然後不再畫；沒有人碰就自己暫停") {
    Try q; Player& P = q.P; P.toggle(); CHECK(q.run(10) == 1 && !P.fine); q.run(400); CHECK(P.fine && q.fine >= 256 && q.fine < 262 && q.run(5) == 0, "細修了 %d 次", q.fine); CHECK((f64)P.rw * P.rh > 1280 * 720 * 0.94, "停下來要算到最大：%d×%d", P.rw, P.rh); P.seek(5); CHECK(q.run(1) == 1 && !P.fine, "一動就要重畫");
    Try r; Player& Q = r.P; Q.rest = 5; r.run(290); CHECK(Q.play); r.run(20); CHECK(!Q.play && Q.say == SAY_REST, "五秒沒有人碰：%s", Q.play ? "還在播" : "停了"); r.run(900); CHECK(Q.say == SAY_REST, "這句話要留到有人回來"); Q.wake(); r.run(400); CHECK(Q.say == SAY_NOTHING && !Q.play); Q.rest = 0; Q.toggle(); r.run(3000); CHECK(Q.play, "0 是不停"); Try s; s.P.rest = 5; for (int i = 0; i < 30; i++) { s.run(30); s.P.wake(); } CHECK(s.P.play, "有人在動就不停");
}

TEST(w_walk, "引擎 走路、飛、拖曳、點一下、鏡頭設定、存好的鏡頭") {
    Try q; Player& P = q.P; q.run(5); CHECK(P.seen.room[3] < 0, "影片的鏡頭，枝葉不讓開"); { const f64 far = P.seen.focus; P.own.focus = 0.8; q.run(1); const f64 a = P.seen.room[3]; P.own.focus = 9; q.run(1); const f64 b = P.seen.room[3]; P.own.focus = 0; q.run(1); CHECK(fabs(a + 0.064) < 1e-6 && fabs(b + 0.3) < 1e-6 && fabs(P.seen.focus - far) < 1e-6, "貼到多近不畫：對焦在 80 公分是 %.3f、9 公尺是 %.3f（要 0.064、0.3）", -a, -b); } P.go(GO_WALK); q.run(1); CHECK(P.seen.room[3] == 0, "走路時貼近眼前的枝葉要讓開"); CHECK(fabs(P.seen.pos.y - 2) < 0.02 && P.say == SAY_WALK, "從影片的高度開始：%.3f", P.seen.pos.y); q.run(60); CHECK(fabs(P.seen.pos.y - (0.5 + EYE)) < 1e-3, "眼睛離地 %.3f", P.seen.pos.y - 0.5); const D3 a = P.seen.pos; P.key(HK_FORTH, true); q.run(60); P.key(HK_FORTH, false); const D3 b = P.seen.pos; CHECK(b.z < a.z - 1.2 && b.z > a.z - 1.6 && fabs(b.x - a.x) < 1e-6, "一秒往前走 %.2f 公尺", a.z - b.z); P.key(HK_FORTH | HK_FAST, true); q.run(60); P.letGo(); CHECK(b.z - P.seen.pos.z > 3, "跑：%.2f", b.z - P.seen.pos.z); q.run(90); const D3 c = P.seen.pos; q.run(10); CHECK(P.seen.pos == c, "放開要停得住");
    P.go(GO_FLY); P.key(HK_UP, true); q.run(60); P.letGo(); CHECK(P.seen.pos.y > c.y + 1.5); P.go(GO_FILM); const f64 no[3] = {}; P.down(1, 100, 100, true, no); P.up(1, true, 0.5, 0.5); CHECK(!P.play && P.mode == GO_FILM, "點一下暫停"); P.down(1, 100, 100, true, no); P.drag(1, 140, 100); CHECK(P.mode == GO_FLY && P.say == SAY_HANDS, "拖曳：鏡頭交給人"); P.up(1, true, 0.5, 0.5); CHECK(!P.play);
    P.go(GO_FILM); q.run(1); P.open(1); P.dial(0, 50); P.dial(1, 0); q.run(1); CHECK(fabs(mmOf(P.seen.fov0) - sqrt(14 * 200.0)) < 0.01 && P.seen.lens == 0 && P.panel.own == 3, "%.1f mm、光圈 %.4f", mmOf(P.seen.fov0), P.seen.lens); P.reset(); q.run(1); CHECK(fabs(P.seen.fov0 - 40) < 1e-9 && P.panel.own == 0); for (f64 mm : {24.0, 50.0, 85.0}) CHECK(fabs(mmOf(fovOf(mm)) - mm) < 1e-9); { Cam l; l.fov = fovOf(50); l.lens = lensOf(50, 2.8); CHECK(fabs(stopOf(l) - 2.8) < 1e-9); }
    P.seek(2); q.run(1); const Key k1 = P.here(); P.go(GO_FLY); P.look(200, 0, 1); P.seek(5); q.run(1); const Key k2 = P.here(); P.run({k1, k2}); q.run(1); CHECK(P.say == SAY_TRACK && P.play && fabs(P.t - 2) < 0.05); q.run(200); CHECK(P.t >= 2 && P.t <= 5, "只在這一段裡繞：%.2f", P.t); P.recall(k2); q.run(1); CHECK(len(P.seen.pos - k2.at) < 1e-9 && len(P.seen.F - norm(k2.look - k2.at)) < 1e-9 && P.t == 5 && !P.play, "回到存好的那一個");
}

// 平的地上擺幾樣東西，中間站一個人：給繞著人看的鏡頭用
struct Room : Try {
    LiveSrc S; LiveCast C; CastFrame now;
    void add(Mesh m, u32 kind, Vec3 at) { LiveSrcModel M; M.solid = std::move(m); for (u32& x : M.solid.aux) x = 0; M.kinds = {kind}; LiveSrcItem t; t.xf = mtrs(at); t.model = (u32)S.models.size(); S.models.push_back(std::move(M)); S.items.push_back(t); }
    void box(Vec3 size, Vec3 at, u32 kind = K_STONE) { add(mkBox(size), kind, at); }
    void person(Vec3 foot, f32 tall) { C.actors.push_back({"人", (i32)now.bone.size(), Vec3(0, tall, 0)}); now.root.push_back(Xf()); now.bone.push_back(Mat34()); P.people.push_back({(int)P.people.size(), false}); put(P.people.size() - 1, foot); }
    void put(size_t i, Vec3 foot) { now.root[i].p = foot; now.bone[i] = mtrs(foot); }
    void open(int m) { land.survey(S); P.cast = &C; P.now = &now; run(1); P.go(m); run(1); }
    D3 head() { return D3(now.bone[0].pt(C.actors[0].at)); } bool sees() { const D3 h = head(), p = P.seen.pos, d = norm(D3(p.z - h.z, 0, h.x - p.x)) * 0.35; auto way = [&](D3 a, D3 b) { return land.clear(a, b) > len(b - a) - 0.01; }; if (way(h, p)) return true; for (f64 s : {1, -1}) if (way(h, h + d * s) && way(h + d * s, p + d * s) && way(p + d * s, p)) return true; return false; } f64 turned() { const D3 d = P.seen.pos - head(); return atan2(d.x, d.z) / RAD; }      // sees：鏡頭和頭中間沒有東西（窄的不算）；turned：鏡頭在他的哪一邊（0：正前方，90：右邊）
    f64 crowded() { const Cam& c = P.seen; const f64 l = len(head() - c.pos) * 0.6, th = tan(c.fov * RAD / 2), tw = th * P.cw / P.ch; int n = 0, hit = 0; for (int y = -6; y <= 6; y++) for (int x = -10; x <= 10; x++) { const D3 e = c.pos + norm(c.F + c.R * (tw * x / 10.5) + c.U * (th * y / 6.5)) * l; n++; hit += e.y > 0.8 && land.clear(c.pos, e) < l - 1e-6; } return (f64)hit / n; }      // 畫面有幾成被比他近很多的東西佔掉（地面不算）
    f64 heading() { const Cam& c = P.seen; const D3 h = c.F + c.U * fmax(0, -c.F.y); return atan2(h.x, h.z) / RAD; }      // 畫面朝哪一邊；往下看的時候，畫面的上面朝哪一邊
    void pull(f64 px) { const f64 no[3] = {}; P.down(1, 0, 0, true, no); const int n = (int)fabs(px) / 10; for (int i = 1; i <= n; i++) { P.drag(1, px * i / n, 0); run(1); if (!sees()) bad++; } P.up(1, true, 0, 0); run(20); } int bad = 0;      // 按住滑鼠往旁邊拖，等鏡頭跟上；bad：有幾格鏡頭被擋住
    f64 spin(f64 px) {                                                        // 一直往同一邊拖；回傳真的轉了幾度。cut：頭或肩膀有幾格不在畫面裡；jump：鏡頭一格最多移多遠；near：離頭最近多少
        jump = 0; near = 99; f64 all = 0, was = turned(); D3 last = P.seen.pos; const f64 no[3] = {}; P.down(1, 0, 0, true, no); const int n = (int)fabs(px) / 10; for (int i = 1; i <= n; i++) {
            P.drag(1, px * i / n, 0); run(1); const D3 p = P.seen.pos, h = head(); bad += !sees(); all += turnTo(was * RAD, turned() * RAD) / RAD; was = turned(); jump = fmax(jump, len(p - last)); last = p; near = fmin(near, len(p - h));
            const f64 th = tan(P.seen.fov * RAD / 2), tw = th * P.cw / P.ch; const D3 s = norm(D3(p.z - h.z, 0, h.x - p.x)) * 0.2; for (const D3& q : {h + D3(0, 0.12, 0), h + s - D3(0, 0.22, 0), h - s - D3(0, 0.22, 0)}) { const D3 d = q - p; const f64 z = dot(d, P.seen.F); if (z < 0.05 || fabs(dot(d, P.seen.R)) > z * tw || fabs(dot(d, P.seen.U)) > z * th) { cut++; break; } } }
        P.up(1, true, 0, 0); return all; } int cut = 0; f64 jump = 0, near = 0;
};
TEST(w_walls, "引擎 哪裡有東西擋著鏡頭：牆、玻璃、樹幹算，葉子和水不算") {
    Room r; r.box(Vec3(9, 3, 0.2f), Vec3(0, 2, -2)); r.box(Vec3(9, 3, 0.02f), Vec3(0, 2, 2), K_GLASS); r.box(Vec3(0.3f, 3, 9), Vec3(-2, 2, 0), K_LEAF); r.box(Vec3(0.3f, 3, 9), Vec3(-3, 2, 0), K_WATER); { LiveSrcModel M; StemRec q; q.p = {Vec3(0, 0, 0), Vec3(0, 4, 0)}; q.r = {0.1f, 0.1f}; M.f.stem = {q}; q.p = {Vec3(0, 1.5f, 0), Vec3(-2, 1.5f, 0)}; q.r = {0.01f, 0.01f}; M.f.stem.push_back(q); LiveSrcItem t; t.xf = mtrs(Vec3(3, 0.5f, 0)); t.model = (u32)r.S.models.size(); r.S.models.push_back(M); r.S.items.push_back(t); } r.land.survey(r.S);
    const D3 h(0, 2, 0); auto far = [&](f64 x, f64 y, f64 z) { return r.land.clear(h, h + D3(x, y, z)); }; CHECK(far(0, 0, -5) > 1.6 && far(0, 0, -5) < 1.95, "牆在 1.9 公尺，量到 %.2f", far(0, 0, -5)); CHECK(far(-1, 0, -1.6) > 1.88, "到牆前面為止都是空的：%.2f", far(-1, 0, -1.6)); CHECK(far(0, 0, 5) > 1.7 && far(0, 0, 5) < 2, "玻璃在 1.99 公尺，量到 %.2f", far(0, 0, 5)); CHECK(far(-5, 0, 0) == 5, "葉子和水過得去：%.2f", far(-5, 0, 0)); CHECK(far(5, 0, 0) > 2.6 && far(5, 0, 0) < 2.95, "樹幹在 2.9 公尺，量到 %.2f", far(5, 0, 0)); CHECK(far(0, 3, -5) > 1.9 && far(0, 3, -5) < 2.5 && far(0, 5, -5) == sqrt(50.0), "牆頂：%.2f、從上面過去 %.2f", far(0, 3, -5), far(0, 5, -5)); CHECK(Land().clear(h, D3(0, 2, 9)) == 9, "還沒量的時候都當成空的");
}
TEST(w_orbit, "引擎 繞著人看：背後是牆也轉得滿一圈，一直看得到頭和肩膀、不會忽然跳；窄柱子跨得過去，椅背和矮牆不擋") {
    { Room r; r.box(Vec3(16, 3.4f, 0.3f), Vec3(0, 2.2f, -0.65f)); r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_ORBIT); CHECK(fabs(r.turned()) < 5 && len(r.P.seen.pos - r.head()) > 3, "一開始在正前方：%.0f 度、%.1f 公尺", r.turned(), len(r.P.seen.pos - r.head()));      // 背後半公尺是牆
      for (f64 way : {-700.0, 1400.0, -1400.0}) { const f64 all = r.spin(way); CHECK(!r.bad && !r.cut, "拖 %.0f 點：%d 格看不到頭或肩膀、%d 格頭跑出畫面", way, r.bad, r.cut); CHECK(fabs(all) > fabs(way) * 0.006 / RAD * 0.97, "一直往同一邊拖，只轉了 %.0f 度（要 %.0f）", all, way * 0.006 / RAD); CHECK(r.jump < 0.75 && r.near > 0.6, "一格最多移 %.2f 公尺、離頭最近 %.2f", r.jump, r.near); r.bad = r.cut = 0; }      // 每一格拖十點，也就是三度半
      { Room q; q.box(Vec3(16, 3.4f, 0.3f), Vec3(0, 2.2f, -0.65f)); q.person(Vec3(0, 0.5f, 0), 1.6f); q.open(GO_ORBIT); q.spin(-520); q.run(60); q.P.play = false; q.run(400); const D3 a = q.P.seen.pos, f = q.P.seen.F; CHECK(a.y > q.head().y + 0.8 && q.sees(), "人的正後方是牆：從牆頭往下看（比頭高 %.2f 公尺）", a.y - q.head().y); const Me me = q.P.me; q.P.go(GO_FILM); q.run(5); q.P.go(GO_ORBIT); q.P.pick(0); q.P.me = me; q.run(1); CHECK(len(q.P.seen.pos - a) < 0.01 && len(q.P.seen.F - f) < 0.01, "重新整理以後要回到同一個地方：差 %.3f 公尺", len(q.P.seen.pos - a)); } }
    { Room r; r.box(Vec3(16, 3.4f, 0.3f), Vec3(0, 2.2f, -0.65f)); r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_ORBIT); const f64 no[3] = {}; f64 far = 0, all = 0, was = r.turned(); const f64 from = r.P.me.turn; D3 last = r.P.seen.pos; r.P.down(1, 0, 0, true, no); for (int i = 1; i <= 130; i++) { if (i <= 60) r.P.drag(1, i * 20, 0); r.run(1); far = fmax(far, len(r.P.seen.pos - last)); last = r.P.seen.pos; all += turnTo(was * RAD, r.turned() * RAD) / RAD; was = r.turned(); r.bad += !r.sees(); } r.P.up(1, true, 0, 0); CHECK(far < 0.8 && !r.bad && fabs(all) > 400 && fabs(all - (r.P.me.turn - from) / RAD) < 1, "一秒甩一圈多：一格最多移 %.2f 公尺、%d 格看不到他，最後轉了 %.0f 度（手轉了 %.0f）", far, r.bad, all, (r.P.me.turn - from) / RAD); }
    for (f32 at : {0.6f, 2.5f}) { Room r; r.box(Vec3(0.12f, 3.4f, 0.12f), Vec3(at, 2.2f, 0)); r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_ORBIT); f64 was = r.turned(), jump = 0, near = 9; for (int i = 0; i < 50; i++) { r.pull(-10); r.pull(0); f64 a = r.turned(); if (a < -90) a += 360; jump = fmax(jump, fabs(a - was)); was = a; near = fmin(near, len(r.P.seen.pos - r.head())); } CHECK(fabs(r.turned()) > 150 && jump < 6 && near > 4.5, "%.1f 公尺外一根細柱子：轉到 %.0f 度，最大一步 %.0f 度，最近 %.1f 公尺", at, r.turned(), jump, near); }
    { Room r; r.box(Vec3(0.4f, 3.4f, 0.4f), Vec3(0.65f, 2.2f, 0)); r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_ORBIT); r.pull(-500); CHECK(fabs(r.turned()) > 150 && !r.bad, "靠著四十公分粗的石柱：跨得到另一邊（%.0f 度），%d 格被擋住", r.turned(), r.bad); }
    { Room r; r.box(Vec3(1.6f, 0.5f, 0.06f), Vec3(0, 1.15f, -0.32f)); r.person(Vec3(0, 0.5f, 0), 1.2f); r.open(GO_ORBIT); r.pull(-500); CHECK(fabs(r.turned()) > 150 && len(r.P.seen.pos - r.head()) > 3, "坐在長椅上，背後看得過去：%.0f 度、%.1f 公尺", r.turned(), len(r.P.seen.pos - r.head())); }
    { Room r; r.box(Vec3(4, 3.4f, 0.3f), Vec3(3, 2.2f, -1.6f)); r.person(Vec3(-3, 0.5f, 0), 1.6f); r.P.first = lookAt(D3(-3, 2, -5), D3(-3, 1, 0), 40, 1); r.open(GO_ORBIT); const D3 a = r.P.seen.pos; CHECK(a.z < -3, "從背後看：%.1f", a.z); f64 near = 9; for (int i = 0; i < 700; i++) { r.put(0, Vec3(-3 + (f32)i * 0.02f, 0.5f, 0)); r.run(1); if (!r.sees()) r.bad++; near = fmin(near, len(r.P.seen.pos - r.head())); } CHECK(r.bad <= 4, "他走過一段牆，%d 格被牆擋住（滑過去要幾格）", r.bad); r.run(200); CHECK(near < 1.7 && near > 0.6 && r.P.seen.pos.z < -3 && fabs(r.turned()) > 175, "離開以後回到原來的角度：最近 %.2f，最後 z = %.1f、%.0f 度", near, r.P.seen.pos.z, r.turned()); }
    { Room r; r.box(Vec3(16, 3.4f, 0.3f), Vec3(0, 2.2f, 0.65f)); r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_ORBIT); CHECK(r.sees() && r.P.seen.pos.z < 0.4 && len(r.P.seen.pos - r.head()) > 1.5, "影片的鏡頭在牆的另一邊：換到看得開的地方（z = %.2f、離他 %.1f 公尺）", r.P.seen.pos.z, len(r.P.seen.pos - r.head())); }
}
TEST(w_through, "引擎 繞著人看：鏡頭滑過去的路上不穿過牆和玻璃，也不從牆頭翻到另一邊，照樣轉得滿一圈") {
    const f32 z = -0.6f; for (f64 way : {1.0, -1.0}) for (int px : {5, 14}) { Room r; r.box(Vec3(7.2f, 3, 0.2f), Vec3(-3, 2, z)); r.box(Vec3(6, 3, 0.2f), Vec3(4.8f, 2, z)); r.box(Vec3(1.2f, 0.9f, 0.2f), Vec3(1.2f, 3.05f, z)); r.box(Vec3(1.2f, 2.1f, 0.03f), Vec3(1.2f, 1.55f, z), K_GLASS); r.person(Vec3(0, 0.5f, 0), 1.3f); r.P.first = lookAt(D3(0.5, 2.1, 4), D3(0, 1.5, 0), 40, 1); r.open(GO_ORBIT);      // 牆高三公尺，右邊有一扇玻璃門
      const f64 no[3] = {}; r.P.down(1, 0, 0, true, no); D3 was = r.P.seen.pos; f64 back = 9, all = 0, turn = r.turned(); int through = 0, cuts = 0, blind = 0; for (int i = 1; i <= 2600 / px; i++) { r.P.drag(1, way * i * px, 0); r.run(1); const D3 p = r.P.seen.pos; if (r.P.seen.cut) cuts++; else { const int n = (int)ceil(len(p - was) / 0.01); for (int k = 0; k <= n; k++) if (r.land.walls.hit(was + (p - was) * ((f64)k / mmax(1, n)))) { through++; break; } } was = p; back = fmin(back, p.z); blind += !r.sees(); const f64 a = r.turned(); all += turnTo(turn * RAD, a * RAD) / RAD; turn = a; }
      CHECK(!through && !cuts && !blind && back > (px < 9 ? -0.45 : -0.55) && fabs(all) > 700, "往%s拖、一格 %d 點：%d 格穿過牆、%d 次換鏡頭、%d 格看不到他，最後面到 z = %.2f（牆的正面是 -0.5），轉了 %.0f 度", way > 0 ? "右" : "左", px, through, cuts, blind, back, all); }
}
TEST(w_late, "引擎 人物還在路上就先按「繞著看」「跟著走」：人到了，和到了才按的第一眼一樣，而且算換了鏡頭") {
    for (int m : {GO_FOLLOW, GO_ORBIT}) for (f32 x : {-3.0f, 0.0f, 4.0f}) { Room a, b; for (Room* r : {&a, &b}) { r->person(Vec3(x, 0.5f, -3), 1.6f); r->land.survey(r->S); r->run(30); } a.P.go(m); a.run(90); const D3 was = a.P.seen.pos; a.P.meet(&a.C, &a.now); const bool cut = a.P.cut; a.run(60); b.P.meet(&b.C, &b.now); b.P.go(m); b.run(60);
        CHECK(cut || len(a.P.seen.pos - was) < 0.1, "人到的那一刻鏡頭移了 %.2f 公尺，卻沒有說換了鏡頭", len(a.P.seen.pos - was)); CHECK(len(a.P.seen.pos - b.P.seen.pos) < 0.05 && a.sees(), "%s、人在 %.0f：先按的和後按的，看的地方差 %.2f 公尺", m == GO_FOLLOW ? "跟著走" : "繞著看", x, len(a.P.seen.pos - b.P.seen.pos)); }
}
TEST(w_fewer, "引擎 目錄寫的人比時間軸裡的多（別人做的檔案）：多出來的不算，選不到，也不會讀到別的記憶體") {
    Room r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.P.people.push_back({1, false}); r.P.people.push_back({50000000, false}); r.land.survey(r.S); r.P.pick(2); r.run(1); r.P.meet(&r.C, &r.now); CHECK(r.P.people.size() == 1 && r.P.who == 0, "時間軸裡只有一個人，名單留了 %zu 個，選到第 %d 個", r.P.people.size(), r.P.who); if (r.P.people.size() != 1) return;
    r.P.go(GO_ORBIT); r.P.pick(2); r.run(30); CHECK(r.P.who == 0 && r.sees(), "還是看著唯一的那個人"); Room n; n.P.people.push_back({3, false}); n.P.go(GO_FOLLOW); n.run(5); n.P.meet(&n.C, &n.now); n.run(30); CHECK(n.P.people.empty() && n.P.seen.pos.x - n.P.seen.pos.x == 0, "一個人也沒有的時候照樣看得到場景");
}
TEST(w_glance, "引擎 剛按「繞著看」「跟著走」的第一眼：看得到他，旁邊的門框、柱子不會佔掉一大塊畫面；站在門框裡拖，畫面一直在轉") {
    for (int m : {GO_FOLLOW, GO_ORBIT}) for (f32 e : {0.9f, 1.4f, 1.9f}) for (f32 side : {-1.0f, 1.0f}) {      // 坐在牆邊的長椅上，旁邊的門往裡面縮四十公分，門框凸出來一點
        Room r; const f32 face = -0.65f; r.box(Vec3(8, 3.4f, 0.3f), Vec3(side * (4 - e), 2.2f, face - 0.15f)); r.box(Vec3(2.2f, 3.4f, 0.3f), Vec3(-side * (e + 1.1f), 2.2f, face - 0.55f)); r.box(Vec3(4, 3.4f, 0.3f), Vec3(-side * (e + 4.2f), 2.2f, face - 0.15f)); for (f32 x : {e + 0.1f, e + 2.1f}) r.box(Vec3(0.2f, 3, 0.2f), Vec3(-side * x, 2, face + 0.05f));
        r.person(Vec3(0, 0.5f, 0), 1.2f); r.now.root[0].q = qaxis(Vec3(0, 1, 0), (f32)PI2 / 2); r.open(m); r.run(60); CHECK(r.sees() && r.crowded() < 0.15, "%s、門在 %.1f 公尺外：第一眼有 %.0f%% 被近處的東西佔掉（轉 %.0f 度）%s", m == GO_FOLLOW ? "跟著走" : "繞著看", -side * e, r.crowded() * 100, r.turned(), r.sees() ? "" : "，也看不到他"); }
    Room r; for (f32 s : {-1.0f, 1.0f}) r.box(Vec3(4, 3.4f, 0.3f), Vec3(s * 2.5f, 2.2f, 0)); r.box(Vec3(1, 1.2f, 0.3f), Vec3(0, 3.2f, 0)); r.person(Vec3(0, 0.5f, 0), 1.7f); r.open(GO_ORBIT); f64 was = r.heading(), all = 0, still = 0, most = 0, dark = 0; const f64 no[3] = {}; r.P.down(1, 0, 0, true, no); f64 part = 0; int hops = 0;
    for (int i = 1; i <= 240; i++) { r.P.drag(1, i * 5, 0); r.run(1); const f64 h = r.heading(), d = turnTo(was * RAD, h * RAD) / RAD; was = h; all += d; part += d; const Cam& c = r.P.seen; if (c.cut) { hops++; CHECK(c.fade < 0.01, "換到門框另一邊的那一格要是黑的：%.2f", c.fade); } else most = fmax(most, fabs(d)); dark = fmax(dark, 1 - c.fade); if (i % 12 == 0) { if (fabs(part) < 6 && dark == 0) still++; part = dark = 0; } } r.P.up(1, true, 0, 0);      // 每十二格手轉了二十度
    CHECK(fabs(all) > 400 && still == 0 && most < 9 && hops < 4, "站在門框裡：拖了 412 度，畫面轉了 %.0f 度，亮著的時候有 %.0f 段幾乎沒動，一格最多轉 %.0f 度，暗下去換到另一邊 %d 次", all, still, most, hops);
    { Room q; q.box(Vec3(9, 3.4f, 0.3f), Vec3(0, 2.2f, 1.6f)); q.person(Vec3(0, 0.5f, 0), 1.6f); q.P.cast = &q.C; q.P.now = &q.now; q.run(1); q.P.go(GO_ORBIT); q.run(90); D3 last = q.P.seen.pos; f64 far = 0; q.land.survey(q.S); for (int i = 0; i < 90; i++) { q.run(1); if (!q.P.seen.cut) far = fmax(far, len(q.P.seen.pos - last)); last = q.P.seen.pos; } CHECK(q.sees() && far < 0.51, "牆比人晚到：鏡頭一格移了 %.2f 公尺%s", far, q.sees() ? "" : "，也看不到他"); }
}
TEST(w_swap, "引擎 換一個人看：第一眼只看新的這個人，不受上一個人走到哪裡影響") {
    int off = 0; f64 most = 0; for (int k = 0; k < 16; k++) { f64 got[2]; for (int still = 0; still < 2; still++) {      // 乙站在兩面牆的角落，丙站在乙前面。先看甲一秒半（一直往右走，或早就站在走到的那個地方），再換成乙：兩次挑的角度要一樣
        Room r; const f32 x = (f32)(k % 4) - 1.5f, z = (f32)(k / 4) - 1.5f; r.box(Vec3(6, 3.4f, 0.3f), Vec3(x + 1, 2.2f, z - 0.8f)); r.box(Vec3(0.3f, 3.4f, 3), Vec3(x + 0.9f, 2.2f, z + 0.5f)); for (Vec3 p : {Vec3(-4, 0.5f, 4), Vec3(x, 0.5f, z), Vec3(x, 0.5f, z + 1.7f)}) r.person(p, 1.6f); r.C.frames = 240; auto at = [&](f64 t) { return Vec3(-4 + (f32)(still ? 1.5 : t) * 1.3f, 0.5f, 4); }; for (int f = 0; f < 240; f++) for (size_t w = 0; w < 3; w++) { Xf q = r.now.root[w]; if (!w) q.p = at(f / 24.0); r.C.path.push_back(q); }
        r.P.first = lookAt(D3(k - 8, 2, 6), D3(0, 1, 0), 40, 1); r.put(0, at(0)); r.open(GO_ORBIT); while (r.P.t < 1.5) { r.put(0, at(r.P.t)); r.run(1); } r.put(0, at(1.5)); r.P.me.turn = k * 0.4; r.P.me.dist = 4; r.P.me.tilt = 0.15; r.P.pick(1); got[still] = r.P.me.turn; }
        const f64 d = fabs(turnTo(got[0], got[1])) / RAD; off += d > 1; most = fmax(most, d); }
    CHECK(!off, "十六個地方有 %d 個挑到不同的角度，最多差 %.0f 度：還記得上一個人正往哪裡走", off, most);
}
TEST(w_short, "引擎 影片只有一格、不到半秒：播放著繞著看，畫面不會一路是黑的") {
    for (f64 sec : {0.04, 0.2, 0.4}) { Room r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.P.seconds = sec; r.open(GO_ORBIT); int black = 0; for (int i = 0; i < 300; i++) { r.run(1); black += r.P.seen.fade < 0.3; } CHECK(!black, "影片 %.2f 秒：五秒裡有 %d／300 格暗到三成以下", sec, black); }
}
TEST(w_hold, "引擎 跟著人走的時候按暫停：鏡頭停在原地，不會自己再轉過去；停著時拖時間軸，才重新站到他背後") {
    Room r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.open(GO_FOLLOW); f64 a = 0; auto face = [&](f64 to) { a = to; r.now.root[0].q = qaxis(Vec3(0, 1, 0), (f32)a); }; const f64 behind = turnTo(0, r.turned() * RAD - a); for (int i = 0; i < 40; i++) { face(a + 0.04); r.run(1); }      // 邊走邊轉身，鏡頭跟得慢一點
    const f64 late = fabs(turnTo(r.turned() * RAD - a, behind)); CHECK(late > 0.1, "鏡頭落後 %.0f 度", late / RAD); const D3 at = r.P.seen.pos; r.P.toggle(); f64 far = 0; for (int i = 0; i < 90; i++) { r.run(1); far = fmax(far, len(r.P.seen.pos - at)); } CHECK(!r.P.play && far < 0.3, "按了暫停，鏡頭自己又移了 %.2f 公尺", far);      // 二十幾公分是慢慢停下來；以前會一口氣繞過去三公尺半
    r.P.seek(r.P.t + 1); face(a + 1); r.run(60); const f64 off = fabs(turnTo(r.turned() * RAD - a, behind)); CHECK(off < 0.1, "停著時拖到下一秒：鏡頭離他背後還差 %.0f 度", off / RAD); r.P.toggle(); face(a + 0.5); r.run(240); CHECK(fabs(turnTo(r.turned() * RAD - a, behind)) < 0.1, "接著播：慢慢跟上");
}
TEST(w_freeze, "引擎 跟著人走、繞著人看時按暫停：鏡頭一公分都不動，旁邊正有人走過去也一樣；重新整理回來是同一個畫面") {
    for (int mode : {GO_FOLLOW, GO_ORBIT}) for (f32 wall : {0.0f, 1.0f}) {      // 甲往右走，乙迎面從鏡頭這邊走過去，路邊有幾根柱子、一段牆：播著的時候鏡頭一直在讓
        auto set = [&](Room& r) { for (f32 x : {-2.0f, 0.5f, 3.0f}) r.box(Vec3(0.4f, 3.4f, 0.4f), Vec3(x, 2.2f, 1.2f)); if (wall > 0) r.box(Vec3(3, 3.4f, 0.2f), Vec3(-1, 2.2f, -1)); r.person(Vec3(-4, 0.5f, 0), 1.6f); r.person(Vec3(5, 0.5f, 2.2f), 1.6f); r.C.frames = 240; for (int f = 0; f < 240; f++) for (size_t w = 0; w < 2; w++) { Xf q = r.now.root[w]; q.p.x += (w ? -1.2f : 1.1f) * (f32)f / 24; r.C.path.push_back(q); } r.P.seconds = 9; r.P.first = lookAt(D3(-3, 2, 5), D3(-4, 1, 0), 40, 1); };
        auto at = [&](Room& r) { for (size_t w = 0; w < 2; w++) r.put(w, Vec3((w ? 5 - 1.2f * (f32)r.P.t : 1.1f * (f32)r.P.t - 4), 0.5f, w ? 2.2f : 0)); };
        Room r; set(r); r.open(mode); f64 far = 0, back = 0, late = 0; int stops = 0, moved = 0; for (int i = 0; i < 480; i++) { at(r); r.run(1); if (i % 24 != 23) continue;
            r.P.toggle(); const D3 p = r.P.seen.pos, f = r.P.seen.F; f64 d = 0; for (int k = 0; k < 90; k++) { r.run(1); d = fmax(d, len(r.P.seen.pos - p) + len(r.P.seen.F - f)); } stops++; moved += d > 1e-6; far = fmax(far, d); const Me me = r.P.me;
            Room q; set(q); q.P.cast = &q.C; q.P.now = &q.now; q.P.play = false; q.P.t = r.P.t; q.now = r.now; q.run(1); q.P.go(mode); q.P.pick(0); q.P.me = me; q.run(1); back = fmax(back, len(q.P.seen.pos - p)); q.land.survey(q.S); q.run(60); late = fmax(late, len(q.P.seen.pos - p)); r.P.toggle(); }      // 重新整理：牆比人晚到
        CHECK(!moved, "%s%s：暫停 %d 次，%d 次鏡頭自己移了，最多 %.2f 公尺", mode == GO_FOLLOW ? "跟著走" : "繞著看", wall > 0 ? "、背後有牆" : "", stops, moved, far); CHECK(back < 1e-6 && late < 1e-6, "重新整理回來差 %.2f 公尺，牆到了以後差 %.2f 公尺", back, late);
    }
}
TEST(w_folk, "引擎 跟著人走、繞著人看：剛開始那一眼不能被旁邊的馬擋住，馬走過來擋住了會換角度") {
    struct Stage : Room {                                                     // 一個人，和一匹身長兩公尺、站在他旁邊的馬（一個方塊就夠了）；馬背上撐一把傘：傘面下是空的
        void beast(Vec3 foot, f32 along, Vec3 size, bool shade = false) { CastPart p; p.actor = (i32)C.actors.size(); auto put = [&](Vec3 z, Vec3 at) { Mesh m = mkBox(z); for (auto& v : m.p) v += at; const u32 n = (u32)p.mesh.p.size(); for (u32 i : m.idx) p.mesh.idx.push_back(i + n); for (auto& v : m.p) { p.mesh.p.push_back(v); Skin4 k; memset(&k, 0, sizeof k); k.j[0] = (u16)now.bone.size(); k.w[0] = 1; p.mesh.skin.push_back(k); } }; if (shade) { put(Vec3(3, 0.05f, 3), Vec3(0, 2.6f, 0)); put(Vec3(0.04f, 2.6f, 0.04f), Vec3(1.4f, 1.3f, 1.4f)); } else put(size, Vec3(0, size.y / 2 + 0.4f, 0)); C.actors.push_back({"馬", (i32)now.bone.size(), Vec3(0, 1.6f, 0)}); now.root.push_back(Xf()); now.bone.push_back(Mat34()); C.bones.resize(now.bone.size()); C.parts.push_back(p); now.root.back().p = foot; now.bone.back() = mtrs(foot, qaxis(Vec3(0, 1, 0), along)); }
        f64 free() const { const D3 h(now.bone[0].pt(C.actors[0].at)); f64 near = 1e9; const D3 p = P.seen.pos; for (size_t b = 1; b < now.bone.size(); b++) { const Mat34& M = now.bone[b]; for (int i = 0; i <= 200; i++) { const D3 q = h + (p - h) * (i / 200.0); const Vec3 x = q.v3() - M.col(3), l(dot(x, M.col(0)), dot(x, M.col(1)), dot(x, M.col(2))); const Vec3 z(size.x / 2, size.y / 2, size.z / 2), c(0, size.y / 2 + 0.4f, 0); const Vec3 d(mmax(0.0f, fabsf(l.x - c.x) - z.x), mmax(0.0f, fabsf(l.y - c.y) - z.y), mmax(0.0f, fabsf(l.z - c.z) - z.z)); near = fmin(near, (f64)len(d)); } } return near; } Vec3 size{0.6f, 1.2f, 2};      // 從頭到鏡頭的這條線，離馬最近多少（0：穿過去了）
    };
    for (int mode : {GO_FOLLOW, GO_ORBIT}) for (f32 x : {0.75f, -0.75f}) { Stage r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.beast(Vec3(x, 0.5f, 0.4f), 0, r.size); r.P.first = lookAt(D3(x * 5, 2.2, 1.5), D3(0, 1.4, 0), 40, 1); r.open(mode); CHECK(r.free() > 0.05 && len(r.P.seen.pos - r.head()) > 1.6, "%s、馬在 %.2f：這條線離馬 %.2f 公尺、鏡頭離他 %.1f 公尺", mode == GO_FOLLOW ? "跟著走" : "繞著看", x, r.free(), len(r.P.seen.pos - r.head())); }
    { Stage r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.beast(Vec3(6, 0.5f, 0), 0, r.size); r.open(GO_FOLLOW); const f64 was = r.turned(); CHECK(r.free() > 0.05); const D3 d = norm(D3(r.P.seen.pos.x, 0, r.P.seen.pos.z)); for (int i = 0; i < 60; i++) { const f64 k = 6 - 4.2 * i / 59; r.now.bone[1] = mtrs(Vec3((f32)(d.x * k), 0.5f, (f32)(d.z * k)), Quat()); r.now.root[1].p = r.now.bone[1].col(3); r.run(1); } CHECK(r.free() < 0.05, "馬走到中間了"); f64 step = 0, last = r.turned(); for (int i = 0; i < 180; i++) { r.run(1); step = fmax(step, fabs(turnTo(last * RAD, r.turned() * RAD)) / RAD); last = r.turned(); } CHECK(r.free() > 0.05 && fabs(r.turned() - was) > 5 && step < 12, "擋住一陣子以後自己換到看得到的角度：離馬 %.2f，從 %.0f 到 %.0f 度，一格最多轉 %.1f 度", r.free(), was, r.turned(), step);
      r.pull(300); r.run(30); const D3 e = norm(D3(r.P.seen.pos.x, 0, r.P.seen.pos.z)); r.now.bone[1] = mtrs(Vec3((f32)e.x * 1.8f, 0.5f, (f32)e.z * 1.8f), Quat()); r.now.root[1].p = r.now.bone[1].col(3); const f64 mine = r.turned(); r.run(300); CHECK(fabs(r.turned() - mine) < 1, "自己拖的角度不要再換掉：%.0f → %.0f 度", mine, r.turned()); }
    { Stage r; r.person(Vec3(0, 0.5f, 0), 1.6f); r.beast(Vec3(0, 0.5f, 0), 0, r.size, true); r.P.first = lookAt(D3(0, 1.6, 4), D3(0, 1.4, 0), 40, 1); r.open(GO_ORBIT); CHECK(fabs(r.turned()) < 3 && len(r.P.seen.pos - r.head()) > 3, "傘底下是空的，不算擋住：%.0f 度、%.1f 公尺", r.turned(), len(r.P.seen.pos - r.head())); }
}
// 一塊有牆、有會動的東西（每樣是一個方塊，原點在腳下）的地，和走得到哪裡的圖
struct Yard : Room {
    Mesh all = mkGrid(12, 12, 24, 24); Yard() { for (Vec3& v : all.p) v.y += 0.5f; for (Vec3 c : {Vec3(0, 0, -5.9f), Vec3(0, 0, 5.9f)}) wall(Vec3(12, 3, 0.2f), c); for (Vec3 c : {Vec3(-5.9f, 0, 0), Vec3(5.9f, 0, 0)}) wall(Vec3(0.2f, 3, 12), c); }
    void wall(Vec3 size, Vec3 foot) { foot.y = 0.5f + size.y / 2; box(size, foot); Mat34 x; x.m[0][3] = foot.x; x.m[1][3] = foot.y; x.m[2][3] = foot.z; all.append(mkBox(size), x); }
    int thing(Vec3 size, Vec3 at, Make k, Vec3 mid = Vec3()) {                // mid：方塊的中間離原點多遠（門的原點在門軸上）
        CastPart p; p.actor = (i32)C.actors.size(); p.mesh = mkBox(size); for (Vec3& v : p.mesh.p) v += mid + Vec3(0, size.y / 2, 0); p.mesh.skin.resize(p.mesh.p.size()); for (auto& q : p.mesh.skin) { memset(&q, 0, sizeof q); q.j[0] = (u16)now.bone.size(); q.w[0] = 1; } C.actors.push_back({"物", (i32)now.bone.size(), Vec3(0, k == MK_HUMAN ? size.y - 0.12f : size.y / 2, 0)}); now.root.push_back(Xf()); now.bone.push_back(Mat34()); C.bones.resize(now.bone.size()); C.parts.push_back(p); P.make.push_back(k); if (k == MK_HUMAN) P.people.push_back({(int)P.make.size() - 1, false}); set((int)P.make.size() - 1, at, 0); return (int)P.make.size() - 1;
    }
    int man(Vec3 at) { return thing(Vec3(0.44f, 1.72f, 0.3f), at, MK_HUMAN); } void set(int i, Vec3 at, f32 deg) { at.y += 0.5f; const Quat q = qaxis(Vec3(0, 1, 0), deg * (f32)RAD); now.root[(size_t)i] = Xf(at, q); now.bone[(size_t)i] = mtrs(at, q); }
    void ready() { Bvh B; B.build(all); P.map = walkMap(B, Box3{Vec3(-6, -1, -6), Vec3(6, 4, 6)}, {Vec3(0, 0.7f, 3), Vec3(0, 0.7f, -3)}); land.survey(S); P.cast = &C; P.now = &now; run(1); P.go(GO_WALK); run(1); }
    void stand(f64 x, f64 z) { P.me.foot = D3(x, 0.5, z); P.me.p = P.me.foot + D3(0, EYE, 0); P.me.v = D3(); P.letGo(); } D3 at() const { return P.me.foot; }
    void walk(f64 deg, f64 sec) { P.me.yaw = deg * RAD; P.key(HK_FORTH, true); D3 was = at(); for (int i = 0; i < sec * 60; i++) { run(1); step = fmax(step, len(at() - was)); was = at(); look(); } P.letGo(); }      // 0 度朝 -Z、180 度朝 +Z
    f64 step = 0; int blind = 0; void look() { for (size_t i = 0; i < P.make.size(); i++) if (!(P.inside >> i & 1)) { const Vec3 q = P.seen.pos.v3() - now.bone[i].col(3), l(dot(q, now.bone[i].col(0)), q.y, dot(q, now.bone[i].col(2))); const Lump& b = P.lumpOf((int)i); if (l.x > b.lo.x && l.x < b.hi.x && l.z > b.lo.z && l.z < b.hi.z && l.y > b.lo.y && l.y < b.hi.y) blind++; } }      // blind：鏡頭在誰的裡面，可是那個人還是照畫，有幾格
    bool leaves(f64 far) { const D3 a = at(); f64 best = 0; for (int w = 0; w < 8 && best < far; w++) { stand(a.x, a.z); walk(w * 45, 3.5); best = fmax(best, len(at() - a)); } stand(a.x, a.z); return best >= far; }      // 從這裡往八個方向走，走不走得開
};
TEST(w_leaf, "引擎 他正推著門，轉到門的另一邊看：整片門板擋住他，三分之一秒後那扇門不畫；從他前面看照樣畫，從高處看他頭上的傘也照樣畫") {
    for (f64 tilt : {0.1, 0.25}) for (f64 dist : {2.6, 4.0}) { Yard y; for (f32 s : {-1.0f, 1.0f}) y.wall(Vec3(4.6f, 6, 0.2f), Vec3(s * 2.8f, 0, 0)); y.box(Vec3(1, 3.8f, 0.2f), Vec3(0, 4.6f, 0)); y.box(Vec3(12, 0.2f, 12), Vec3(0, 2.55f, 0)); const int he = y.man(Vec3(0, 0, 0.6f)), door = y.thing(Vec3(0.94f, 1.9f, 0.05f), Vec3(0, 0, 0), MK_THING); y.ready(); y.P.play = false; y.P.go(GO_ORBIT); y.P.pick(he); y.run(2);      // 天花板很低，不能抬高從上面看
        auto look = [&](f64 deg) { y.P.me.turn = deg * RAD; y.P.me.dist = dist; y.P.me.tilt = tilt; int k = 0; for (int i = 0; i < 90; i++) { y.run(1); k += y.P.inside >> door & 1; } return k; };
        const int front = look(0); CHECK(!front && y.P.seen.pos.z > 0.6, "從他前面看，門在他背後：有 %d 格不畫", front); const int back = look(180); CHECK(y.P.seen.pos.z < -0.2 && back > 40, "站在門後面 (%.1f, %.1f, %.1f) 看他：九十格裡只有 %d 格把門拿掉", y.P.seen.pos.x, y.P.seen.pos.y, y.P.seen.pos.z, back); }
    for (f64 dist : {2.6, 3.6}) for (f64 deg : {130.0, 150.0}) { Yard y; for (f32 s : {-1.0f, 1.0f}) y.wall(Vec3(4.6f, 6, 0.2f), Vec3(s * 2.95f, 0, 0)); y.box(Vec3(1.4f, 4, 0.2f), Vec3(0, 4.17f, 0)); y.box(Vec3(12, 0.2f, 6), Vec3(0, 3.1f, -3)); const int he = y.man(Vec3(-0.6f, 0, 0)), door = y.thing(Vec3(1.2f, 2.12f, 0.05f), Vec3(0.65f, 0, 0), MK_THING, Vec3(-0.6f, 0, 0)); y.ready(); y.set(door, Vec3(0.65f, 0, 0), -24); y.P.play = false; y.P.go(GO_ORBIT); y.P.pick(he); y.run(2);      // 《餐廳門口》8.5 秒：門開了一點，鏡頭從屋裡往下看
        y.P.me.dist = dist; y.P.me.tilt = 0.66; y.P.me.turn = deg * RAD; int k = 0; for (int i = 0; i < 90; i++) { y.run(1); k += y.P.inside >> door & 1; } CHECK(y.P.seen.pos.z < -0.2 && k > 40, "往下看，%.0f 度、%.1f 公尺，站在 (%.1f, %.1f, %.1f)：九十格裡只有 %d 格把門拿掉", deg, dist, y.P.seen.pos.x, y.P.seen.pos.y, y.P.seen.pos.z, k); }
    { Yard y; const int he = y.man(Vec3(0, 0, 0)), shade = y.thing(Vec3(1.2f, 0.05f, 1.2f), Vec3(0, 2.05f, 0), MK_THING); y.ready(); y.P.play = false; y.P.go(GO_ORBIT); y.P.pick(he); y.run(2); y.P.me.dist = 4; y.P.me.tilt = 1.0; int k = 0; for (int i = 0; i < 90; i++) { y.P.me.turn += 0.02; y.run(1); k += y.P.inside >> shade & 1; } CHECK(!k && y.P.seen.pos.y > 3, "站在 %.1f 公尺高往下看：頭上的傘有 %d 格不見", y.P.seen.pos.y, k); }
}
TEST(w_door, "引擎 走路 關著的門過不去、開了才過得去；門在身上關起來、被關在裡面都出得去") {
    auto door = [](Yard& y, f32 deg) { y.set(0, Vec3(-0.5f, 0, 0), deg); }; auto make = [&](Yard& y, bool room) { y.wall(Vec3(5.4f, 3, 0.2f), Vec3(-3.2f, 0, 0)); y.wall(Vec3(5.4f, 3, 0.2f), Vec3(3.2f, 0, 0)); if (room) { y.wall(Vec3(0.2f, 3, 3), Vec3(-1.6f, 0, -1.5f)); y.wall(Vec3(0.2f, 3, 3), Vec3(1.6f, 0, -1.5f)); y.wall(Vec3(3.4f, 3, 0.2f), Vec3(0, 0, -3)); } y.thing(Vec3(1, 2.1f, 0.08f), Vec3(-0.5f, 0, 0), MK_THING, Vec3(0.5f, 0, 0)); door(y, 0); y.ready(); };
    { Yard y; make(y, false); y.P.play = false; for (f64 x : {-0.3, 0.0, 0.3}) { y.stand(x, 2); y.walk(0, 3); CHECK(y.at().z > 0.2 && y.at().z < 0.5, "門關著：從 x = %.1f 直直走，停在 z = %.2f", x, y.at().z); } door(y, 100); y.stand(0, 2); y.walk(0, 3); CHECK(y.at().z < -1.5, "門開了：走到 z = %.2f", y.at().z); CHECK(y.P.map.move(Vec3(0, 0.5f, 2), 0, -4).z < -1.5, "擋住的是門，不是走路的圖"); }
    for (f64 z : {0.0, 0.25, -0.25}) for (int way : {1, -1}) { Yard y; make(y, false); door(y, (f32)(100 * way)); y.stand(0.1, z); f64 step = 0; D3 was = y.at(); for (int i = 0; i <= 90; i++) { door(y, (f32)((100 - i * 100 / 90.0) * way)); y.run(1); y.look(); step = fmax(step, len(y.at() - was)); was = y.at(); } for (int i = 0; i < 90; i++) { y.run(1); y.look(); step = fmax(step, len(y.at() - was)); was = y.at(); }      // 站在門口，門一秒半關起來
        const f64 off = fabs(y.at().z); CHECK(off > 0.2, "門在身上關起來（站在 %.2f、從 %d 邊關）：最後離門 %.2f 公尺", z, way, off); CHECK(step < 0.12 && !y.blind, "一格最多被推 %.2f 公尺，%d 格看到門的裡面", step, y.blind); y.P.play = false; CHECK(y.leaves(1.5), "關起來以後走不開"); }
    { Yard y; make(y, false); door(y, 100); y.P.play = false; y.stand(0, 0); y.run(5); door(y, 0); y.P.seek(6); f64 step = 0; D3 was = y.at(); for (int i = 0; i < 90; i++) { y.run(1); y.look(); step = fmax(step, len(y.at() - was)); was = y.at(); } CHECK(fabs(y.at().z) > 0.2 && step < 0.12 && !y.blind, "拖時間軸，門一下子關在身上：滑到離門 %.2f 公尺，一格最多 %.2f，%d 格看到門的裡面", fabs(y.at().z), step, y.blind); CHECK(y.leaves(1.5), "走不開"); }
    { Yard y; make(y, true); y.P.play = false; y.stand(0, -1.5); y.walk(180, 2.6); CHECK(y.at().z > 0.4 && !y.blind, "被關在三公尺見方的小房間裡、影片停著：推門出得去（z = %.2f）", y.at().z); y.walk(0, 3); CHECK(y.at().z > 0.2, "出來以後門還是擋：z = %.2f", y.at().z); }
}
TEST(w_foyer, "引擎 走路 兩扇門只有左邊那扇會開：關在門廳裡，站在哪裡往外推都是一秒多就出得去；從外面推照樣擋住，也不會穿過牆") {
    auto make = [](Yard& y) { y.wall(Vec3(4.6f, 3, 0.2f), Vec3(-3.3f, 0, 0)); y.wall(Vec3(5.1f, 3, 0.2f), Vec3(3.05f, 0, 0)); y.wall(Vec3(1.0f, 3, 0.08f), Vec3(0.45f, 0, 0)); y.wall(Vec3(0.2f, 3, 3), Vec3(-1.8f, 0, -1.5f)); y.wall(Vec3(0.2f, 3, 3), Vec3(1.8f, 0, -1.5f)); y.wall(Vec3(3.8f, 3, 0.2f), Vec3(0, 0, -3)); y.thing(Vec3(0.95f, 2.1f, 0.08f), Vec3(-1, 0, 0), MK_THING, Vec3(0.475f, 0, 0)); y.ready(); y.P.play = false; };
    auto out = [](Yard& y, f64 x, f64 deg) { y.stand(x, -1.2); y.P.me.yaw = deg * RAD; y.P.key(HK_FORTH, true); f64 at = -1, touch = -1; D3 was = y.at(); for (int i = 0; i < 360 && at < 0; i++) { y.run(1); y.look(); const D3 p = y.at(); y.step = fmax(y.step, len(p - was)); if (touch < 0 && i > 10 && p.z - was.z < 0.005) touch = i; if (p.z > 0.3) at = i; was = p; } y.P.letGo(); return at < 0 ? 99 : (at - touch) / 60; };
    { Yard y; make(y); for (f64 x : {-0.7, -0.4, 0.0, 0.35, 0.7}) for (f64 deg : {180.0, 170.0, 190.0}) { const f64 sec = out(y, x, deg); CHECK(sec < 1.8 && y.step < 0.06 && !y.blind, "從門廳裡面往外推（x = %.2f、朝 %.0f 度）：%.2f 秒出去（99：出不去），一格最多 %.3f", x, deg, sec, y.step); } }
    { Yard y; make(y); for (f64 x : {-0.7, -0.4, 0.0, 0.35, 0.7}) { y.stand(x, 2); y.walk(0, 5); CHECK(y.at().z > 0.15, "從外面推關著的門（x = %.2f）：走到 z = %.2f", x, y.at().z); } for (auto [x, deg] : {std::pair<f64, f64>{1.3, -90}, {-1.3, 90}, {0.5, 0}}) { y.stand(x, -1.5); y.walk(deg, 4); CHECK(fabs(y.at().x) < 1.7 && y.at().z > -2.9 && y.at().z < 0, "普通的牆推再久也過不去：(%.2f, %.2f)", y.at().x, y.at().z); } }
}
TEST(w_car, "引擎 走路 車開過來會被推到旁邊，不會被輾過去、也不會夾在牆邊出不來；停著的車走不過去") {
    const Vec3 size(1.7f, 1.4f, 4.2f); { Yard y; y.thing(size, Vec3(0, 0, 0), MK_THING); y.ready(); y.P.play = false; y.stand(3, 0); y.walk(90, 3); CHECK(y.at().x > 1.0, "從旁邊走向停著的車：停在 x = %.2f（車身到 0.85）", y.at().x); y.walk(0, 2); y.walk(90, 2.4); CHECK(y.at().x < -0.4, "繞過車頭走得過去：x = %.2f", y.at().x); }
    for (f64 x : {0.0, 0.3, -0.6}) for (bool back : {false, true}) { Yard y; y.thing(size, Vec3(0, 0, 9), MK_THING); y.ready(); y.stand(x, 1); y.P.me.yaw = back ? 0 : PI2 / 2; f64 deep = 0, step = 0; D3 was = y.at(); for (int i = 0; i < 260; i++) { const f64 z = 9 - i * 3.2 / 60; y.set(0, Vec3(0, 0, (f32)z), 0); y.run(1); y.look(); step = fmax(step, len(y.at() - was)); was = y.at(); if (fabs(y.at().x) < 0.85 && fabs(y.at().z - z) < 2.1) deep = fmax(deep, fmin(0.85 - fabs(y.at().x), 2.1 - fabs(y.at().z - z))); }      // 時速十一公里半
        CHECK(deep == 0 && !y.blind, "站在 x = %.1f，車從正面開過來：陷進車裡 %.2f 公尺", x, deep); CHECK(fabs(y.at().x) > 0.95 && step < 0.12, "要被推到旁邊：x = %.2f，一格最多 %.2f 公尺", y.at().x, step); }
    { Yard y; y.thing(size, Vec3(0, 0, 9), MK_THING); y.wall(Vec3(6, 3, 0.4f), Vec3(0, 0, -2)); y.wall(Vec3(0.4f, 3, 1.2f), Vec3(-1.3f, 0, -1.4f)); y.wall(Vec3(0.4f, 3, 1.2f), Vec3(1.3f, 0, -1.4f)); y.ready(); y.stand(0.1, -1.2); for (int i = 0; i < 200; i++) { y.set(0, Vec3(0, 0, (f32)fmax(0.5, 6 - i * 3.2 / 60)), 0); y.run(1); y.look(); } CHECK(!y.blind, "夾在車和牆中間：%d 格看到車的裡面", y.blind); y.P.play = false; y.run(200); CHECK(y.leaves(1.2), "車停在身上以後走不開：在 (%.2f, %.2f)", y.at().x, y.at().z); }
}
TEST(w_yield, "引擎 走路 站著不動，並排的兩個人、牽著馬的人、馬拉的車走過來：半秒左右往旁邊讓開，不會一路被推著倒退；窄巷裡就讓他們穿過去") {
    struct Got { f64 far = 0, back = 0, sec = 0, step = 0; int in = 0; D3 to; }; struct One { int i; f64 x, z; };      // far：最後離原來多遠；back：順著他們走的方向被推了多遠；sec：從碰到到讓開幾秒；in：身體穿過鏡頭幾格
    auto come = [](Yard& y, const std::vector<One>& who, f64 v, f64 x, f64 z, int n) {      // 一起往 +Z 走過來，什麼鍵都不按
        y.stand(x, z); y.P.me.yaw = 0.3; Got g; const D3 from = y.at(); D3 was = from; f64 a = -1, b = 0; for (int i = 0; i < n; i++) { for (auto& w : who) y.set(w.i, Vec3((f32)w.x, 0, (f32)(w.z + i * v / 60)), 180); y.run(1); y.look(); const D3 p = y.at(); const f64 d = len(p - was); if (d > 1e-3) { if (a < 0) a = i; b = i; } g.step = fmax(g.step, d); g.back = fmax(g.back, p.z - from.z); was = p; for (auto& w : who) { const Lump& q = y.P.lumpOf(w.i); const Mat34& M = y.now.bone[(size_t)w.i]; const f64 u = (p.x - M.m[0][3]) * M.m[0][0] + (p.z - M.m[2][3]) * M.m[2][0], v1 = (p.x - M.m[0][3]) * M.m[0][2] + (p.z - M.m[2][3]) * M.m[2][2]; g.in += u > q.lo.x && u < q.hi.x && v1 > q.lo.z && v1 < q.hi.z; } }
        g.to = y.at(); g.far = len(g.to - from); g.sec = a < 0 ? 0 : (b - a + 1) / 60; CHECK(y.P.me.yaw == 0.3, "視線被轉動了"); CHECK(!y.blind, "%d 格看到身體的裡面", y.blind); return g; };
    const Vec3 horse(0.56f, 1.6f, 2.4f); auto fine = [](const Got& g, const char* what, f64 x, f64 far, f64 sec) { CHECK(g.far < far && g.sec < sec && !g.in && g.step < 0.08, "%s（站在 %.2f）：離原來 %.2f 公尺、往後退 %.2f 公尺，%.2f 秒讓開，一格最多 %.3f，身體穿過鏡頭 %d 格", what, x, g.far, g.back, g.sec, g.step, g.in); };
    for (f64 x : {0.0, 0.12, -0.24, 0.3}) { Yard y; const int a = y.man(Vec3(-0.24f, 0, -4)), b = y.man(Vec3(0.24f, 0, -4)); y.ready(); fine(come(y, {{a, -0.24, -4}, {b, 0.24, -4.05}}, 0.85, x, 0, 480), "兩個人並排走過來", x, 1.5, 1); }
    for (f64 x : {0.45, 0.3, 0.0, 0.7}) { Yard y; const int a = y.thing(horse, Vec3(0, 0, -4), MK_HORSE), b = y.man(Vec3(0.75f, 0, -2.9f)); y.ready(); fine(come(y, {{a, 0, -4}, {b, 0.75, -2.9}}, 1.1, x, 0, 420), "牽著馬走過來", x, 1.5, 1); }
    for (f64 x : {0.0, 0.2, -0.3}) { Yard y; const int a = y.thing(horse, Vec3(0, 0, -2), MK_HORSE), b = y.thing(Vec3(1.7f, 1.7f, 2.2f), Vec3(0, 0, -5), MK_THING); y.ready(); fine(come(y, {{a, 0, -2}, {b, 0, -5}}, 1.1, x, 0, 520), "馬拉著車走過來", x, 1.6, 4); }
    for (f64 x : {0.0, 0.15}) for (int two : {0, 1}) { Yard y; for (f32 s : {-1.0f, 1.0f}) y.wall(Vec3(0.2f, 3, 9), Vec3(s * (two ? 0.85f : 0.65f), 0, 0)); std::vector<One> w; for (int i = 0; i <= two; i++) { const f64 at = two ? i * 0.48 - 0.24 : 0; w.push_back({y.man(Vec3((f32)at, 0, -4)), at, -4}); } y.ready(); const Got g = come(y, w, 1.0, x, 0, 480); CHECK(g.back < 0.6 && g.step < 0.08, "窄巷裡%s走過來，兩邊都沒有空位：讓他們穿過去，不要一直推（站在 %.2f，被推了 %.2f 公尺，一格最多 %.3f）", two ? "兩個人" : "一個人", x, g.back, g.step); }
}
TEST(w_chart, "引擎 走路 先按了「走路」，走路的圖才到：站回走得到的地方，不會停在圖外面走不動") {
    Yard y; y.ready(); const WalkMap map = y.P.map; y.P.map = WalkMap(); y.P.first = lookAt(D3(0, 2, 9), D3(0, 1, 0), 40, 1); y.P.go(GO_FILM); y.run(1); y.P.go(GO_WALK); y.run(30); const f64 z = y.at().z; y.P.map = map; y.run(1); const D3 a = y.at(); y.walk(0, 3); CHECK(z > 8 && a.z < 6 && a.z - y.at().z > 3, "影片的鏡頭在牆外面（z = %.1f），圖到了以後站在 z = %.1f，往前走三秒到 z = %.1f", z, a.z, y.at().z);
}
TEST(w_people, "引擎 走路 不會走進別人身體裡：繞得過去就繞，一群人堵在門口、影片停著也擠得過去") {
    { Yard y; const int a = y.man(Vec3(0, 0, 0)); (void)a; y.ready(); y.P.play = false; for (f64 x : {0.0, 0.05, -0.2}) { y.stand(x, 2.5); y.P.me.yaw = 0; y.P.key(HK_FORTH, true); f64 near = 9; for (int i = 0; i < 240; i++) { y.run(1); near = fmin(near, sqrt(y.at().x * y.at().x + y.at().z * y.at().z)); } y.P.letGo(); CHECK(near > 0.45 && y.at().z < -1.5, "正對著一個人走（偏 %.2f）：最近離他 %.2f 公尺，四秒走到 z = %.2f", x, near, y.at().z); } }
    { Yard y; y.wall(Vec3(5.4f, 3, 0.2f), Vec3(-3.2f, 0, 0)); y.wall(Vec3(5.4f, 3, 0.2f), Vec3(3.2f, 0, 0)); y.man(Vec3(-0.25f, 0, 0.2f)); y.man(Vec3(0.25f, 0, -0.1f)); y.man(Vec3(0, 0, 0.7f)); y.ready(); y.P.play = false; for (f64 way : {1.0, -1.0}) { y.stand(0, 2.2 * way); y.walk(way > 0 ? 0 : 180, 6); CHECK(y.at().z * way < -1, "三個人堵在門口，影片停著：六秒走到 z = %.2f", y.at().z); CHECK(!y.blind, "%d 格看到身體的裡面", y.blind); } y.stand(0, 0.1); y.run(120); f64 near = 9; for (auto& r : y.now.root) near = fmin(near, sqrt((f64)sq(r.p.x - (f32)y.at().x) + (f64)sq(r.p.z - (f32)y.at().z))); CHECK(near > 0.4, "停在他們中間：自己滑到空的地方，離最近的人 %.2f 公尺", near); }
    { Yard y; y.man(Vec3(0, 0, 4)); y.ready(); y.stand(0.05, 0); f64 near = 9, step = 0; D3 was = y.at(); for (int i = 0; i < 300; i++) { const f64 z = 4 - i * 1.3 / 60; y.set(0, Vec3(0, 0, (f32)z), 0); y.run(1); near = fmin(near, sqrt(y.at().x * y.at().x + (y.at().z - z) * (y.at().z - z))); step = fmax(step, len(y.at() - was)); was = y.at(); } CHECK(near > 0.4 && step < 0.08, "站著不動，有人迎面走過來：會讓開（最近 %.2f 公尺、一格最多移 %.2f）", near, step); }
}
// 對焦點以外的一條細線，糊開以後應該是一片平滑的；疊得不夠多、每一次又只有一個點，看起來就是幾條分開的線
TEST(w_lens, "引擎 停下來細修的景深：不管疊了幾次，糊掉的窗框都是一片，不是幾條分開的線") {
    auto worst = [](int N, auto at) {                                         // 沿著 24 個方向看：最空的地方剩下該有的幾成（正中間八成寬的範圍；線寬是模糊圈的 6%）
        f64 low = 1e9; for (int d = 0; d < 24; d++) { const f64 c = cos(d * PI / 24), s = sin(d * PI / 24); for (int k = -40; k <= 40; k++) { const f64 x = k / 50.0; f64 sum = 0; for (int i = 0; i < N; i++) { const LensPt p = at(i); const f64 r = fmax(p.r, 0.03), u = (x - p.x * c - p.y * s) / r; if (fabs(u) < 1) sum += 2 / (PI * r) * sqrt(1 - u * u) / N; } low = fmin(low, sum / (2 / PI * sqrt(1 - x * x))); } }
        return low;
    };
    for (int n : {4, 8, 16, 32, 64, 128, 256}) { const f64 now = worst(n, lensPt), was = worst(n, [](int i) { const f64 r = sqrt(halton(i + 1, 5)), a = 2 * PI * halton(i + 1, 7); return LensPt{r * cos(a), r * sin(a), 0}; }); LOG("    疊 %d 次：最空的地方剩 %.2f（以前 %.2f）", n, now, was); CHECK(now > 0.5, "疊 %d 次還有縫：最空的地方只剩 %.2f", n, now); }
}

TEST(w_face, "引擎 看唇色就找得到臉和嘴：跟拍的代表點偏了、記在別的骨頭上也一樣") {
    Mesh m; std::vector<u8> skin; auto put = [&](Vec3 p, Vec3 n, int lip, bool is, u16 bone) { m.vert(p, norm(n), Vec2(), 0x00ffffff, (u32)lip << 16); Skin4 k; memset(&k, 0, sizeof k); k.j[0] = bone; k.w[0] = 1; m.skin.push_back(k); skin.push_back(is); };
    for (int i = -5; i <= 5; i++) { const f32 x = i * 0.005f, z = -0.150f + x * x * 20; put(Vec3(x, 1.613f, z), Vec3(0, -0.6f, -0.8f), 255, true, 7); put(Vec3(x, 1.610f, z), Vec3(0, 0.6f, -0.8f), 255, true, 7); put(Vec3(x, 1.623f, z), Vec3(0, 0.3f, -1), 0, true, 7); put(Vec3(x, 0.9f, 0.1f), Vec3(0, 1, 0), 255, false, 2); }      // 嘴唇上下兩排、鼻子底下、不是皮膚的東西
    const Vec3 real(0, 1.68f, -0.08f); for (const Vec3 at : {real, Vec3(-0.06f, 1.67f, -0.08f), Vec3(-0.07f, 0.06f, -0.04f)}) { const CastFace f = faceOf(m, skin, at); CHECK(f.bone == 7 && len(f.eye - real) < 0.015f, "代表點 %.2f %.2f %.2f：跟著第 %d 根骨頭，臉差了 %.3f 公尺", at.x, at.y, at.z, f.bone, len(f.eye - real)); CHECK(f.up >= 0 && f.low >= 0 && f.up % 4 == 0 && f.low % 4 == 1 && fabsf(m.p[(size_t)mmax(0, f.up)].x) < 0.003f && fabsf(f.shut - 0.003f) < 1e-4f, "嘴：第 %d、%d 點，閉著離 %.4f", f.up, f.low, f.shut); }
    for (u32& a : m.aux) a = 0; CHECK(faceOf(m, skin, real).bone < 0, "沒有嘴唇就沒有臉");
}
TEST(w_eyes, "引擎 在暗處、亮處來回換看法：調亮的曝光不會一次一次疊上去，存好的鏡頭也一樣") {
    Room r; Player& P = r.P; r.land.avg.assign(21 * 4 * 21 * 3, 1.0f); for (int k = 0; k < 21; k++) for (int y = 0; y < 4; y++) for (int i = 0; i < 9; i++) for (int e = 0; e < 3; e++) r.land.avg[(size_t)(((k * 4 + y) * 21 + i) * 3 + e)] = 0.02f;      // 左半邊是樹叢裡面，暗五十倍
    r.person(Vec3(5, 0.5f, 0), 1.6f); P.first.exposure = 2; r.open(GO_WALK); auto stand = [&](f64 x, int frames = 420) { P.me.foot = D3(x, 0.5, 0); P.me.p = D3(x, 0.5 + EYE, 0); P.me.yaw = P.me.pitch = 0; r.put(0, Vec3((f32)x, 0.5f, 0)); r.run(frames); return P.seen.exposure; };
    const f64 day = stand(5), dim = stand(-6); CHECK(fabs(day / 2 - 1) < 0.05 && dim > day * 3, "亮處用影片的曝光（%.2f），暗處調亮（%.2f）", day, dim); f64 a = 0, b = 0;
    for (int i = 0; i < 10; i++) { P.go(i & 1 ? GO_ORBIT : GO_FOLLOW); r.run(60); P.go(i & 1 ? GO_WALK : GO_FLY); a = stand(5); P.go(i & 1 ? GO_FLY : GO_WALK); b = stand(-6); } CHECK(fabs(a / day - 1) < 0.05 && fabs(b / dim - 1) < 0.05, "來回換了十次：亮處 %.2f → %.2f、暗處 %.2f → %.2f", day, a, dim, b);
    for (int i = 0; i < 10; i++) { const Key k = P.here(); P.recall(k); r.run(1); CHECK(fabs(P.seen.exposure / k.exposure - 1) < 0.02, "打開存好的鏡頭，和存的時候一樣亮：%.2f、%.2f", k.exposure, P.seen.exposure); (i & 1 ? b : a) = stand(i & 1 ? -6 : 5); } CHECK(fabs(a / day - 1) < 0.05 && fabs(b / dim - 1) < 0.05, "存、打開十次：亮處 %.2f → %.2f、暗處 %.2f → %.2f", day, a, dim, b);
    stand(5); stand(-6, 25); const f64 was = P.seen.exposure; P.go(GO_WALK); r.run(1); CHECK(was > day * 1.2 && was < dim * 0.9 && fabs(P.seen.exposure / was - 1) < 0.06, "還在適應的時候改用走的，亮度接著慢慢變：%.2f → %.2f", was, P.seen.exposure);
    P.go(GO_FLY); stand(5); P.free.ev = 1; r.run(1); const Key k = P.here(); P.free.ev = 0; stand(-6); P.recall(k); r.run(1); CHECK(fabs(P.free.ev - 1) < 0.05 && fabs(P.seen.exposure / k.exposure - 1) < 0.02, "自己轉過的曝光一起回來：%.2f", P.free.ev);
}
TEST(w_facing, "引擎 面對一道牆：牆後面再暗，牆也不會被照得過亮；站在小屋裡看外面，屋裡不會調得和外面一樣亮") {
    auto see = [](bool hut, f32 at) { Room r; for (int k = 0; k < 21; k++) for (int y = 0; y < 4; y++) for (int i = 0; i < 21; i++) for (int e = 0; e < 3; e++) { const int z = k - 10; r.land.avg.push_back((hut ? z > -2 : (f32)z < at + 0.1f) ? 0.02f : 1.0f); }      // 一道牆在 z = at：牆後面（hut：牆這一邊）暗五十倍。光點一公尺一個，所以牆要擺在光點之間的每一種位置都試
        r.box(Vec3(20, 3.4f, 0.2f), Vec3(0, 2.2f, at)); r.person(Vec3(9, 0.5f, 9), 1.6f); Player& P = r.P; P.first = lookAt(D3(0, 2.1, hut ? -9 : 9), D3(0, 2.1, hut ? -10 : 3), 40, 1); r.open(GO_WALK); P.me.foot = D3(0, 0.5, 0.6); P.me.p = D3(0, 0.5 + EYE, 0.6); P.me.yaw = P.me.pitch = 0; r.run(420); return P.seen.exposure; };
    for (f32 at : {0.0f, -0.3f, -1.15f, -1.4f, -1.55f, -1.7f, -1.85f, -2.0f, -2.4f, -2.7f, -3.8f}) { const f64 wall = see(false, at); CHECK(fabs(wall - 1) < 0.1, "牆在 %.2f：面對曬得到太陽的牆，曝光和影片一樣（%.2f 倍）", at, wall); }
    const f64 hut = see(true, -1.4f); CHECK(hut > 1.5 && hut < 4.5, "小屋裡調亮一些就好（%.2f 倍）", hut);
}
TEST(w_files, "引擎 一個檔放得下，頁面要的程式都會打包") {
    const std::string gz = slurp(joinPath(WEB, "engine.wasm.gz")), pack = slurp(joinPath(I2M_ROOT, "cli/pack.cpp")), html = slurp(joinPath(WEB, "walk.html")); CHECK(gz.size() > 100000 && gz.size() <= 350 * 1024, "engine.wasm.gz 有 %zu 位元組，說好最多 350 KB", gz.size()); CHECK(html.find("fetch(\"./app/ENGINE_FILE\")") != std::string::npos && html.find("open({ early })") != std::string::npos, "walk.html 要一打開就去拿引擎；檔名打包時換成帶雜湊的");
    std::vector<std::string> todo = {"walk.mjs"}; std::set<std::string> done; while (!todo.empty()) { const std::string f = todo.back(); todo.pop_back(); if (!done.insert(f).second) continue; CHECK(pack.find("\"" + f + "\"") != std::string::npos, "pack 沒有帶 %s", f.c_str()); CHECK(html.find("modulepreload\" href=\"./app/" + f) != std::string::npos, "walk.html 沒有先拿 %s", f.c_str()); const std::string s = slurp(joinPath(WEB, f)); for (size_t i = 0; (i = s.find("from \"./", i)) != std::string::npos;) { i += 8; todo.push_back(s.substr(i, s.find('"', i) - i)); } } CHECK(done.size() >= 4);
    CHECK(slurp(joinPath(WEB, "walk.mjs")).find("eval(") == std::string::npos);
}
