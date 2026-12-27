// 快：算得比較省的地方，結果要和老實算的一樣
#include <time.h>

#include "../engine/gfx/sky.h"
#include "../engine/live/bundle.h"
#include "test.h"

namespace {
std::string glsl(const char* n) { std::string s, o; CHECK(readFile(joinPath(I2M_ROOT, std::string("web/live/glsl/") + n), s), "讀不到 %s", n); for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); const std::string l = s.substr(i, e - i); o += l.substr(0, l.find("//")) + "\n"; i = e + 1; } return o; }      // 著色器，去掉註解
size_t times(const std::string& s, const std::string& k) { size_t n = 0; for (size_t i = 0; (i = s.find(k, i)) != std::string::npos; i += k.size()) n++; return n; }
f64 spent() { return (f64)clock() / CLOCKS_PER_SEC; }                         // 這個行程用掉的處理器時間（別人在忙也準）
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
    CHECK(times(a, "s.front = " + front) == 1 && times(z, "front = " + front) == 1, "哪一面朝著鏡頭，兩邊算法不同"); for (const char* k : {"normalize(uCam.xyz - vP)", "if (dot(n, Ng) < 0.0) Ng = -Ng;", "normalize(vN)"}) CHECK(times(a, k) == 1 && times(z, k) == 1, "%s", k);
    CHECK(times(a, "discard") == 3 && times(a, "if (!s.front) discard;") == 1 && times(a, "bool inside = !s.front && " + inside + "m." + shell) == 1 && times(a, "if (inside) discard;") == 1 && times(a, "if (!inside) discard;") == 1, "cast.frag.glsl 的 discard 變了"); CHECK(times(z, "discard") == 2 && times(z, "if (!front) discard;") == 1 && times(z, "if (!front && " + inside + "matOf(vM.x)." + shell + ") discard;") == 1);
    CHECK(times(v, "invariant gl_Position;") == 1); std::string r; CHECK(readFile(joinPath(I2M_ROOT, "engine/web/render.cpp"), r)); CHECK(times(r, "x == 6 || x == 9") == 1 && times(a, "#if KIND == 6") == 1 && times(a, "#elif KIND == 9") == 1 && times(z, "#if KIND == 6 || KIND == 9") == 1, "哪幾種材質有 discard，三個地方要一樣");
}
