#include "measure.h"

#include <algorithm>

namespace i2m {
namespace {
struct View { f32 F, s, c; Vec3 dir(const Measure& q, f32 x, f32 y) const { const f32 a = (x - (f32)q.w * 0.5f) / F, b = ((f32)q.h * 0.5f - y) / F; return {a, b * c - s, -c - b * s}; } };
View viewOf(const MeasuredCam& m, int h) { return {(f32)h * 0.5f / tanf(m.fov * DEG * 0.5f), sinf(m.pitch * DEG), cosf(m.pitch * DEG)}; }
// 每個條件差多少（單位：像素）
void residuals(const Measure& q, const MeasuredCam& m, std::vector<f32>& r) {
    r.clear(); const View v = viewOf(m, q.h); const f32 hz = (f32)q.h * 0.5f - v.F * tanf(m.pitch * DEG);
    if (q.horizon >= 0) r.push_back(hz - q.horizon);
    for (auto& t : q.things) if (t.tall > 0 && t.top >= 0) {
        Vec3 g; f32 x, y; if (!groundAt(m, q.w, q.h, t.x, t.foot, &g, t.base)) { r.push_back((hz - t.foot + 1) * 10 + (f32)q.h); continue; }
        r.push_back(project(m, q.w, q.h, g + Vec3(0, t.tall, 0), &x, &y) ? y - t.top : (f32)q.h * 4);
    }
    for (auto& t : q.gaps) {
        Vec3 a, b; const f32 px = hypotf(t.x1 - t.x0, t.y1 - t.y0); if (!groundAt(m, q.w, q.h, t.x0, t.y0, &a) || !groundAt(m, q.w, q.h, t.x1, t.y1, &b)) { r.push_back((f32)q.h * 4); continue; }
        r.push_back(mclamp(dist(a, b) / t.len - 1, -1.0f, 8.0f) * px);
    }
    for (auto& t : q.quads) {
        Vec3 p[4]; bool ok = true; f32 px = 0; for (int k = 0; k < 4; k++) { ok &= groundAt(m, q.w, q.h, t.x[k], t.y[k], &p[k]); px += hypotf(t.x[(k + 1) & 3] - t.x[k], t.y[(k + 1) & 3] - t.y[k]) * 0.25f; }
        const f32 a = dist(p[0], p[1]), b = dist(p[1], p[2]), c = dist(p[3], p[2]), d = dist(p[0], p[3]); ok &= mmin(mmin(a, b), mmin(c, d)) > 1e-4f; auto put = [&](f32 v) { r.push_back(ok ? mclamp(v, -8.0f, 8.0f) * px : (f32)q.h * 4); };
        for (int k = 0; k < 4; k++) put(ok ? dot(norm(p[(k + 1) & 3] - p[k]), norm(p[(k + 3) & 3] - p[k])) * 0.5f : 0);      // 四個角都是直角
        if (t.wide > 0) put(a / t.wide - 1), put(c / t.wide - 1); if (t.deep > 0) put(b / t.deep - 1), put(d / t.deep - 1); if (t.square) put(ok ? logf(a * c / (b * d)) * 0.5f : 0);
    }
}
// 資料不夠的時候往常見的樣子靠（力道很小：量到的東西夠，就完全聽量到的）
void priors(const Measure& q, const MeasuredCam& m, std::vector<f32>& r) { const f32 k = (f32)q.h * 0.0012f; r.push_back(logf(m.fov / 38) / 0.35f * k); r.push_back(logf(m.high / 1.6f) / 0.7f * k); r.push_back(m.pitch / 15 * k * 0.5f); }
f32 cost(const std::vector<f32>& r) { f32 s = 0; for (f32 v : r) s += v * v; return s; }
f32 refine(const Measure& q, MeasuredCam& m) {
    f32 x[3] = {logf(m.high), m.pitch * DEG, logf(tanf(m.fov * DEG * 0.5f))}; const bool on[3] = {q.high <= 0, true, q.fov <= 0};
    auto cam = [&](const f32* v) { MeasuredCam c; c.high = q.high > 0 ? q.high : mclamp(expf(v[0]), 0.05f, 400.0f); c.pitch = mclamp(v[1] / DEG, -60.0f, 89.0f); c.fov = q.fov > 0 ? q.fov : mclamp(2 * atanf(expf(v[2])) / DEG, 4.0f, 120.0f); return c; };
    std::vector<f32> r, e; auto eval = [&](const f32* v, std::vector<f32>& o) { const MeasuredCam c = cam(v); residuals(q, c, o); priors(q, c, o); return cost(o); };
    f32 best = eval(x, r), lam = 1e-2f;
    for (int it = 0; it < 60; it++) {
        f64 A[3][4] = {}; std::vector<f32> J[3]; for (int k = 0; k < 3; k++) { if (!on[k]) { J[k].assign(r.size(), 0); continue; } f32 y[3] = {x[0], x[1], x[2]}; const f32 d = 1e-3f; y[k] += d; eval(y, J[k]); for (size_t i = 0; i < r.size(); i++) J[k][i] = (J[k][i] - r[i]) / d; }
        for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) for (size_t n = 0; n < r.size(); n++) A[i][j] += (f64)J[i][n] * J[j][n]; for (size_t n = 0; n < r.size(); n++) A[i][3] -= (f64)J[i][n] * r[n]; A[i][i] = A[i][i] * (1 + lam) + 1e-6; }
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if (i != j) { const f64 f = A[j][i] / A[i][i]; for (int k = i; k < 4; k++) A[j][k] -= f * A[i][k]; }
        f32 y[3]; for (int i = 0; i < 3; i++) y[i] = x[i] + mclamp((f32)(A[i][3] / A[i][i]), -0.5f, 0.5f);
        const f32 c = eval(y, e); if (c < best) { const bool done = best - c < 1e-6f * best; best = c; r = e; for (int i = 0; i < 3; i++) x[i] = y[i]; lam = mmax(lam * 0.3f, 1e-6f); if (done) break; } else if ((lam *= 5) > 1e8f) break;
    }
    m = cam(x); return best;
}
}  // namespace

bool groundAt(const MeasuredCam& c, int w, int h, f32 x, f32 y, Vec3* p, f32 base) { Measure q; q.w = w; q.h = h; const Vec3 d = viewOf(c, h).dir(q, x, y); if (d.y > -1e-4f || c.high <= base) return false; *p = d * ((base - c.high) / d.y); p->y = base; return true; }
bool project(const MeasuredCam& c, int w, int h, Vec3 p, f32* x, f32* y) { const View v = viewOf(c, h); p.y -= c.high; const f32 z = -p.z * v.c - p.y * v.s, u = p.y * v.c - p.z * v.s; if (z < 1e-3f) return false; *x = (f32)w * 0.5f + p.x / z * v.F; *y = (f32)h * 0.5f - u / z * v.F; return true; }
f32 tallAt(const MeasuredCam& c, int w, int h, const Measure::Thing& t) {      // 站在地上那一點的直線，和「看著頂端」的視線，在哪個高度碰到
    Vec3 g; if (t.top < 0 || !groundAt(c, w, h, t.x, t.foot, &g, t.base)) return 0; Measure q; q.w = w; q.h = h; const Vec3 d = viewOf(c, h).dir(q, t.x, t.top); return d.z > -1e-4f ? 0 : c.high + d.y * (g.z / d.z) - t.base;
}
bool solveCamera(const Measure& q, MeasuredCam* out, std::string* err) {
    if (q.w < 16 || q.h < 16) { *err = "圖的大小不對"; return false; }
    if (q.things.empty() && q.gaps.empty() && q.quads.empty() && q.horizon < 0) { *err = "至少要量一樣站在地上的東西"; return false; }
    for (auto& t : q.things) if (t.top >= 0 && t.top >= t.foot) { *err = strf("x=%.0f 那一樣：頂端（%.0f）要在腳底（%.0f）的上面，數字比較小", t.x, t.top, t.foot); return false; }
    f32 best = 1e30f; MeasuredCam m; for (f32 h : {0.6f, 1.6f, 4.0f, 12.0f}) for (f32 p : {0.0f, 12.0f, 35.0f}) for (f32 f : {20.0f, 38.0f, 62.0f}) { MeasuredCam c; c.high = h; c.pitch = p; c.fov = f; const f32 e = refine(q, c); if (e < best) best = e, m = c; }
    // 量的時候差個兩像素，答案會跑多遠：只看量到的東西（不看「往常見的樣子靠」那一份），三個答案各自往旁邊挪，畫面上看得出差別嗎
    std::vector<f32> r, u; residuals(q, m, r); m.err = r.empty() ? 0 : sqrtf(cost(r) / (f32)r.size()); std::vector<f32> J[3]; const f32 d = 1e-3f;
    for (int k = 0; k < 3; k++) { MeasuredCam c = m; if (k == 0) c.high *= expf(d); if (k == 1) c.pitch += d / DEG; if (k == 2) c.fov = 2 * atanf(tanf(c.fov * DEG * 0.5f) * expf(d)) / DEG; if ((k == 0 && q.high > 0) || (k == 2 && q.fov > 0)) { J[k].assign(r.size(), 0); continue; } residuals(q, c, u); J[k].resize(r.size()); for (size_t i = 0; i < r.size(); i++) J[k][i] = (u[i] - r[i]) / d; }
    f64 A[3][6] = {}; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) for (size_t n = 0; n < r.size(); n++) A[i][j] += (f64)J[i][n] * J[j][n]; A[i][i] += 0.5; A[i][3 + i] = 1; }
    for (int i = 0; i < 3; i++) { const f64 p = A[i][i]; for (int k = 0; k < 6; k++) A[i][k] /= p; for (int j = 0; j < 3; j++) if (j != i) { const f64 f = A[j][i]; for (int k = 0; k < 6; k++) A[j][k] -= f * A[i][k]; } }
    f32 e[3]; for (int i = 0; i < 3; i++) e[i] = 2 * (f32)sqrt(mmax(A[i][3 + i], 0.0)); m.dHigh = q.high > 0 ? 0 : m.high * mmin(e[0], 1.0f); m.dPitch = mmin(e[1] / DEG, 45.0f); m.dFov = q.fov > 0 ? 0 : mmin(sinf(m.fov * DEG) * e[2] / DEG, 45.0f);
    *out = m; return true;
}
void drawMeasure(const Measure& q, const MeasuredCam& c, Image& im) {
    auto line = [&](f32 x0, f32 y0, f32 x1, f32 y1, Vec3 col, f32 a, int fat) { const f32 L = mmax(fabsf(x1 - x0), fabsf(y1 - y0)); if (!(L < 40000)) return; const int n = mmax(1, (int)L); for (int i = 0; i <= n; i++) for (int e = 0; e < fat; e++) { const f32 u = (f32)i / (f32)n; const bool flat = fabsf(x1 - x0) > fabsf(y1 - y0); const int x = (int)mlerp(x0, x1, u) + (flat ? 0 : e), y = (int)mlerp(y0, y1, u) + (flat ? e : 0); if (x < 0 || y < 0 || x >= im.w || y >= im.h) continue; u8* p = &im.px[((size_t)y * (size_t)im.w + (size_t)x) * 3]; for (int k = 0; k < 3; k++) p[k] = (u8)lroundf(mlerp((f32)p[k], (&col.x)[k] * 255, a)); } };
    const int fat = mmax(1, im.h / 700); auto seg = [&](Vec3 a, Vec3 b, Vec3 col, f32 al, int w) { f32 x0, y0, x1, y1; if (project(c, q.w, q.h, a, &x0, &y0) && project(c, q.w, q.h, b, &x1, &y1)) line(x0, y0, x1, y1, col, al, w); };
    const int far_ = mclamp((int)(c.high * 14), 12, 60), wide = mmax(4, far_ / 2); for (int z = 0; z <= far_; z++) for (int x = -wide; x < wide; x++) seg(Vec3((f32)x, 0, (f32)-z), Vec3((f32)x + 1, 0, (f32)-z), Vec3(0.1f, 0.9f, 1), z % 5 ? 0.55f : 0.95f, fat); for (int x = -wide; x <= wide; x++) for (int z = 0; z < far_; z++) seg(Vec3((f32)x, 0, (f32)-z), Vec3((f32)x, 0, (f32)(-z - 1)), Vec3(0.1f, 0.9f, 1), x % 5 ? 0.55f : 0.95f, fat);
    const f32 hz = (f32)q.h * 0.5f - viewOf(c, q.h).F * tanf(c.pitch * DEG); line(0, hz, (f32)q.w, hz, Vec3(1, 0.9f, 0.1f), 0.9f, fat * 2);
    for (auto& t : q.things) { Vec3 g; if (!groundAt(c, q.w, q.h, t.x, t.foot, &g, t.base)) continue; const f32 T = t.tall > 0 ? t.tall : tallAt(c, q.w, q.h, t); for (f32 s : {-0.25f, 0.25f}) seg(g + Vec3(s, 0, 0), g + Vec3(s, T, 0), Vec3(1, 0.2f, 0.5f), 0.95f, fat * 2); for (f32 y : {0.0f, T}) seg(g + Vec3(-0.25f, y, 0), g + Vec3(0.25f, y, 0), Vec3(1, 0.2f, 0.5f), 0.95f, fat * 2); }
    for (auto& t : q.gaps) line(t.x0, t.y0, t.x1, t.y1, Vec3(1, 0.5f, 0.1f), 0.95f, fat * 3);
    for (auto& t : q.quads) for (int k = 0; k < 4; k++) line(t.x[k], t.y[k], t.x[(k + 1) & 3], t.y[(k + 1) & 3], Vec3(1, 0.5f, 0.1f), 0.95f, fat * 3);
}
}  // namespace i2m
