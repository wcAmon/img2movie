#include "sky.h"

namespace i2m {
Vec3 sunDirection(f32 az, f32 el) { az *= DEG; el *= DEG; return {sinf(az) * cosf(el), sinf(el), -cosf(az) * cosf(el)}; }

namespace {
const f32 RG = 6360e3f, RT = 6440e3f, HR = 8000, HM = 1200;
const Vec3 BR(5.802e-6f, 13.558e-6f, 33.1e-6f), BO(0.65e-6f, 1.881e-6f, 0.085e-6f);
bool isect(Vec3 o, Vec3 d, f32 R, f32& t0, f32& t1) { f32 b = dot(o, d), c = dot(o, o) - R * R, D = b * b - c; if (D < 0) return false; D = sqrtf(D); t0 = -b - D; t1 = -b + D; return t1 > 0; }
struct Atm {
    Vec3 BM;
    Vec3 od(Vec3 o, Vec3 d, int n) const {                  // 到大氣層頂的光學厚度
        f32 a, b; if (!isect(o, d, RT, a, b)) return Vec3();
        f32 g0, g1; if (isect(o, d, RG * 0.9999f, g0, g1) && g0 > 0) return Vec3(1e3f);
        f32 ds = b / n; Vec3 s;
        for (int i = 0; i < n; i++) { f32 h = len(o + d * (ds * (i + 0.5f))) - RG; s += (BR * expf(-h / HR) + BM * 1.11f * expf(-h / HM) + BO * mmax(0.0f, 1 - fabsf(h - 25e3f) / 15e3f)) * ds; }
        return s;
    }
};
// 一次算四點的碎形雜訊（和 core/noise.cpp 的 fbm 一樣的算法，y 是同一個）：雲的圖有兩百萬點，每一點要好幾層
typedef f32 F4 __attribute__((vector_size(16))); typedef i32 I4 __attribute__((vector_size(16))); typedef u32 U4 __attribute__((vector_size(16)));
inline F4 floor4(F4 x) { const F4 t = __builtin_convertvector(__builtin_convertvector(x, I4), F4); return t + __builtin_convertvector(t > x, F4); }      // 比較的結果是 0 或 -1
inline F4 pick(I4 m, F4 a, F4 b) { return (F4)(((I4)a & m) | ((I4)b & ~m)); }
inline F4 grad4(U4 h, F4 x, F4 y, F4 z) { h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; h ^= h >> 16; const I4 k = (I4)(h >> 13 & 15U); const F4 u = pick(k < 8, x, y), v = pick(k < 4, y, pick((k == 12) | (k == 14), x, z)); return (F4)((U4)u ^ ((U4)k << 31)) + (F4)((U4)v ^ ((U4)(k >> 1) << 31)); }
F4 fbm4(F4 x, f32 y, F4 z, int oct, u32 seed) {
    F4 s{}; f32 a = 1, n = 0; for (int i = 0; i < oct; i++) {
        const F4 fx = floor4(x), fz = floor4(z); const f32 fy = floorf(y); const U4 X = (U4)__builtin_convertvector(fx, I4) * 0x8da6b343U, Z = (U4)__builtin_convertvector(fz, I4) * 0xcb1ab31fU; const u32 Y = (u32)(i32)fy * 0xd8163841U, sd = (seed + (u32)i * 131) * 0x9e3779b9U + 0x1234567U;
        const F4 px = x - fx, pz = z - fz, u = px * px * px * (px * (px * 6 - 15) + 10), w = pz * pz * pz * (pz * (pz * 6 - 15) + 10); const f32 py = y - fy, v = py * py * py * (py * (py * 6 - 15) + 10);
        auto g = [&](u32 b, u32 d) { const U4 H = Z + d * 0xcb1ab31fU; const u32 Q = Y + b * 0xd8163841U; const F4 yy = F4{} + (py - (f32)b), zz = pz - (f32)d, p = grad4(X ^ Q ^ H ^ sd, px, yy, zz), q = grad4((X + 0x8da6b343U) ^ Q ^ H ^ sd, px - 1, yy, zz); return p + (q - p) * u; };
        const F4 e = g(0, 0), f = g(1, 0), h = g(0, 1), k = g(1, 1), lo = e + (f - e) * v, hi = h + (k - h) * v; s += (lo + (hi - lo) * w) * a; n += a; a *= 0.5f; x = x * 2.03f + 3.1f; y = y * 2.03f + 7.7f; z = z * 2.03f + 1.3f;
    }
    return s / n;
}
}  // namespace

void bakeSky(const SkyDesc& D, SkyMap& M) {
    Vec3 S = sunDirection(D.azimuth, D.elevation);
    M.sunDir = S;
    Atm A; A.BM = Vec3(3.996e-6f) * (3.0f * D.haze);
    const Vec3 E0 = Vec3(1.0f, 0.95f, 0.88f) * 20.0f;       // 大氣層外的太陽照度（任意單位；曝光會再調）
    Vec3 eye(0, RG + 50, 0);
    // 多次散射的近似：和太陽高度有關的一點均勻補光
    f32 mu = mmax(S.y, 0.0f);
    Vec3 ms = Vec3(0.30f, 0.42f, 0.62f) * (0.055f * powf(mu + 0.02f, 0.6f));
    M.stars = D.stars; M.disc = D.disc;
    // 沒有雲的天空。同一列（仰角一樣）的點只差「方位離太陽多遠」，一路上散射進來的光是方位差餘弦的平滑曲線：一列只積分 NK 個點，中間用切比雪夫多項式接起來（和一點一點積分差不到千分之一，快三十倍）。
    // 太陽很低的時候，很遠的地方有一段照不到太陽，曲線會斷：那幾列左右對稱地積分半圈
    const int N = 24, NK = 10, NT = 257; const f32 sh = sqrtf(S.x * S.x + S.z * S.z); const Vec3 H = sh > 1e-6f ? Vec3(S.x / sh, 0, S.z / sh) : Vec3(1, 0, 0), P(-H.z, 0, H.x);      // H：往太陽的水平方向
    struct Row { bool smooth = true; f32 y, h; Vec3 far; F4 c[2][NK]; std::vector<Vec3> all; };      // far：多次散射的那一份（整列一樣）；c：多項式的係數（瑞利、米氏）；all：曲線會斷的列，半圈的每一點
    auto walk = [&](Vec3 dv, Vec3& r, Vec3& m, Vec3& mm) {                    // 沿著一條視線積分。回傳看不看得到太陽：0 都看不到、1 都看得到、2 有的看不到
        f32 a = 0, b = 0; isect(eye, dv, RT, a, b); Vec3 od; r = m = mm = Vec3(); f32 prev = 0; int seen = 0;
        for (int i = 0; i < N; i++) {
            const f32 t = b * sq((i + 1.0f) / N), ds = t - prev, tm = (t + prev) * 0.5f; prev = t; const Vec3 p = eye + dv * tm; const f32 h = len(p) - RG, dr = expf(-h / HR) * ds, dm = expf(-h / HM) * ds;
            od += BR * dr + A.BM * 1.11f * dm + BO * (mmax(0.0f, 1 - fabsf(h - 25e3f) / 15e3f) * ds); const Vec3 o = A.od(p, S, 8), T = vexp(-(od + o)); seen += o.x < 1e3f; r += T * dr; m += T * dm; mm += vexp(-od) * dr;
        }
        return seen == N ? 1 : seen ? 2 : 0;
    };
    auto tint = [&](Vec3 r, Vec3 m, Vec3 far, f32 c) { const f32 g = 0.76f, q = 1 + g * g - 2 * g * c, pr = 3 / (16 * PI) * (1 + c * c), pm = 3 / (8 * PI) * ((1 - g * g) * (1 + c * c)) / ((2 + g * g) * (q * sqrtf(q))); return (r * BR * pr + m * A.BM * pm) * E0 + far; };
    auto rowOf = [&](f32 v) {
        Row R; f32 &y = R.y, &h = R.h; y = cosf(PI * v); h = sinf(PI * v); if (y < 0.004f) { const f32 l = sqrtf(h * h + 0.004f * 0.004f); y = 0.004f / l; h /= l; } Vec3 r, m, mm;      // 地平線以下：照地平線的算
        auto at = [&](f32 x) { return walk(H * (h * x) + P * (h * sqrtf(mmax(0.0f, 1 - x * x))) + Vec3(0, y, 0), r, m, mm); }; R.smooth = at(-1) != 2 && at(1) != 2 && at(-1) == at(1); R.far = mm * BR * ms * E0 * 0.8f;
        if (!R.smooth) { R.all.resize(NT); for (int i = 0; i < NT; i++) { const f32 x = cosf(PI * (f32)i / (NT - 1)); at(x); R.all[(size_t)i] = tint(r, m, R.far, y * S.y + h * sh * x); } return R; }
        for (auto& c : R.c) for (F4& k : c) k = F4{}; for (int i = 0; i < NK; i++) { const f32 a = PI * (i + 0.5f) / NK; at(cosf(a)); for (int k = 0; k < NK; k++) { const f32 w = cosf(a * k) * (k ? 2.0f : 1.0f) / NK; R.c[0][k] += F4{r.x, r.y, r.z, 0} * w; R.c[1][k] += F4{m.x, m.y, m.z, 0} * w; } } return R;
    };
    auto air = [&](const Row& R, Vec3 e) {                                    // e：這一欄往哪邊看（水平的）
        const f32 x = mclamp(e.x * H.x + e.z * H.z, -1.0f, 1.0f); if (!R.smooth) { const f32 q = acosf(x) / PI * (NT - 1); const int i = mmin((int)q, NT - 2); return lerp(R.all[(size_t)i], R.all[(size_t)i + 1], q - (f32)i); }
        F4 o[2]; for (int e = 0; e < 2; e++) { F4 a{}, b{}; for (int k = NK - 1; k > 0; k--) { const F4 t = R.c[e][k] + a * (2 * x) - b; b = a; a = t; } o[e] = R.c[e][0] + a * x - b; } return tint(Vec3(o[0][0], o[0][1], o[0][2]), Vec3(o[1][0], o[1][1], o[1][2]), R.far, R.y * S.y + R.h * sh * x);
    };
    auto glow = [&](Vec3 d) { const f32 an = acosf(mclamp(dot(d, S), -1.0f, 1.0f)) / DEG; return D.glow * expf(-an / mmax(1.0f, D.glowSize)); };      // 自己指定顏色的天空：每一列一個顏色，加上太陽旁邊的光暈
    auto round = [](int w) { std::vector<Vec3> e((size_t)w); for (int x = 0; x < w; x++) { const f32 ph = TAU * ((x + 0.5f) / w - 0.5f); e[(size_t)x] = Vec3(sinf(ph), 0, -cosf(ph)); } return e; };      // 每一欄往哪邊看
    // 有雲的時候圖要細一點；空氣的顏色變化很慢，先算小張的再放大
    std::vector<Vec3> lo; const int lw = 256, lh = 128;
    if (D.clouds > 0) { M.w = 2048; M.h = 1024; if (!D.paint) { lo.resize((size_t)lw * lh); const auto e = round(lw); parallelFor((size_t)lh, [&](size_t y) { const Row R = rowOf((y + 0.5f) / lh); for (size_t x = 0; x < (size_t)lw; x++) lo[y * lw + x] = air(R, e[x]); }, 4); } }
    M.px.assign((size_t)M.w * M.h, Vec4());
    auto loRow = [&](f32 v) { std::vector<Vec3> r; if (lo.empty()) return r; const f32 fy = mclamp(v * lh - 0.5f, 0.0f, lh - 1.001f); const int y0 = (int)fy; const Vec3 *a = &lo[(size_t)y0 * lw], *b = a + lw; r.resize(lw + 2); for (int x = 0; x < lw + 2; x++) { const int q = (x + lw - 1) % lw; r[(size_t)x] = lerp(a[q], b[q], fy - (f32)y0); } return r; };      // 這個高度的一列，頭尾各多接一點
    auto loAt = [&](const std::vector<Vec3>& r, f32 u) { const f32 fx = u * lw + 0.5f; const size_t x0 = (size_t)fx; return lerp(r[x0], r[x0 + 1], fx - (f32)x0); }; const std::vector<Vec3> mid = D.puffy > 0 ? loRow(0.25f) : std::vector<Vec3>();
    const Vec3 sunHere = D.paint ? E0 * D.sunTint * (D.sunPower * msmooth(-1.0f, 1.0f, D.elevation)) : vexp(-A.od(eye, S, 8)) * E0;
    const auto E = round(M.w); parallelFor((size_t)M.h, [&](size_t y) {
        const f32 v = (y + 0.5f) / M.h, st = sinf(PI * v), ct0 = cosf(PI * v); const bool own = !D.paint && lo.empty(); const Row R = own ? rowOf(v) : Row(); const std::vector<Vec3> rl = loRow(v);
        const f32 dy = ct0; const Vec3 flat = !D.paint ? Vec3() : dy >= 0 ? lerp(D.horizon, D.zenith, sqrtf(dy)) : lerp(D.horizon, D.ground, msmooth(0.0f, 0.06f, -dy)); const bool lit = D.paint && dy > -0.05f && len2(D.glow) > 0, cloudy = D.clouds > 0 && dy > 0.005f;
        const f32 up = D.cloudScale / (dy + 0.12f); F4 nt{}, nf{}, sh4{};
        for (int x = 0; x < M.w; x++) {
            f32 u = (x + 0.5f) / M.w, clear = 1; const Vec3 e = E[(size_t)x], d(e.x * st, dy, e.z * st); Vec3 L = own ? air(R, e) : D.paint ? flat : loAt(rl, u); if (lit) L += glow(d);
            if (cloudy) {
                const int k = x & 3; if (!k) {                // 雲的雜訊一次算四點
                    F4 X, Z; for (int i = 0; i < 4; i++) { const Vec3 q = E[(size_t)(x + i)] * (st * up); X[i] = q.x; Z[i] = q.z; } if (D.puffy < 1) nt = fbm4(X * 1.3f, D.seed * 3.7f, Z * 1.3f, 6, D.seed) * 1.5f + 0.5f;
                    if (D.puffy > 0) { auto den = [&](F4 a, F4 c) { return fbm4(a * 0.55f, D.seed * 5.1f, c * 0.55f, 3, D.seed + 60) * 0.75f + 0.5f + fbm4(a * 2.6f, D.seed * 2.3f, c * 2.6f, 5, D.seed + 61) * 0.28f - (1 - D.clouds); }; nf = den(X, Z); sh4 = F4{};
                        if (nf[0] > 0 || nf[1] > 0 || nf[2] > 0 || nf[3] > 0) { F4 tx, tz; for (int i = 0; i < 4; i++) { const Vec3 g = E[(size_t)(x + i)] * st, to = xz(S - Vec3(g.x, dy, g.z) * S.y) * (0.10f / mmax(0.25f, S.y)); tx[i] = to.x; tz[i] = to.z; } for (int i = 1; i <= 4; i++) { const F4 q = den(X + tx * (f32)i, Z + tz * (f32)i); sh4 += pick(q > 0, q, F4{}); } } }
                }
                Vec3 thin, fat; f32 ct = 0, cf = 0; const f32 c = mmax(0.0f, dot(d, S)), c2 = c * c;
                if (D.puffy < 1) { ct = msmooth(1 - D.clouds, 1.25f - D.clouds * 0.6f, nt[k]) * msmooth(0.0f, 0.15f, dy) * 0.85f; thin = sunHere * (0.055f + 0.10f * (c2 * c2 * c2)) + L * 0.6f; }      // 高空薄雲
                if (D.puffy > 0) {                          // 積雲：密度往太陽那邊再取幾次，越厚的地方底下越暗、邊緣透光
                    const f32 n = nf[k]; cf = msmooth(0.0f, 0.10f, n) * msmooth(0.005f, 0.06f, dy); const f32 lit = expf(-sh4[k] * 1.7f) * (0.35f + 0.65f * (1 - msat(n * 1.6f))), rim = c2 * c2 * c2 * c2 * expf(-n * 7) * 0.5f;
                    const Vec3 amb = D.paint ? lerp(D.horizon, D.zenith, 0.5f) : loAt(mid, u); fat = sunHere * (0.02f + 0.15f * lit + rim) + amb * (1.1f - 0.45f * msat(n * 1.4f));
                    const f32 far_ = msat(1 - dy * 7); fat = lerp(fat, L * 1.15f, far_ * 0.55f);      // 遠處的雲沉進地平線的霧裡
                }
                L = lerp(L, thin, ct * (1 - D.puffy)); L = lerp(L, fat, cf * D.puffy); clear = (1 - ct * (1 - D.puffy)) * (1 - cf * D.puffy);
            }
            if (d.y < 0 && !D.paint) L = L * mlerp(1.0f, 0.35f, msat(-d.y * 6));   // 地平線以下：地面暗一點（場景外面看到的地）
            if (d.y < 0) clear = 0;
            L = L * D.skyTint * D.skyPower;
            M.px[y * (size_t)M.w + (size_t)x] = Vec4(L, clear);
        }
    }, 4);
    M.sunE = (D.paint ? Vec3(1) : vexp(-A.od(eye, S, 32))) * E0 * D.sunTint * (D.sunPower * msmooth(-1.0f, 1.0f, D.elevation));
    Vec3 s; f32 w = 0;
    for (int y = 0; y < M.h / 2; y++) { f32 k = sinf(PI * (y + 0.5f) / M.h); for (int x = 0; x < M.w; x++) { s += M.px[(size_t)(y * M.w + x)].xyz() * k; w += k; } }
    M.avg = s / w;
}
}  // namespace i2m
