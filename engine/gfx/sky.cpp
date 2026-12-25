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
    auto air = [&](Vec3 d) {                                // 沒有雲的天空
        Vec3 dv = d; if (dv.y < 0.004f) { dv.y = 0.004f; dv = norm(dv); }
        f32 a = 0, b = 0; isect(eye, dv, RT, a, b);
        const int N = 24;
        Vec3 od, r, m, mm; f32 prev = 0;
        for (int i = 0; i < N; i++) {
            f32 t = b * sq((i + 1.0f) / N), ds = t - prev, tm = (t + prev) * 0.5f; prev = t;
            Vec3 p = eye + dv * tm; f32 h = len(p) - RG;
            f32 dr = expf(-h / HR) * ds, dm = expf(-h / HM) * ds;
            od += BR * dr + A.BM * 1.11f * dm + BO * (mmax(0.0f, 1 - fabsf(h - 25e3f) / 15e3f) * ds);
            Vec3 T = vexp(-(od + A.od(p, S, 8)));
            r += T * dr; m += T * dm; mm += vexp(-od) * (dr * 1.0f) ;
        }
        f32 c = dot(dv, S), g = 0.76f;
        f32 pr = 3 / (16 * PI) * (1 + c * c), pm = 3 / (8 * PI) * ((1 - g * g) * (1 + c * c)) / ((2 + g * g) * powf(1 + g * g - 2 * g * c, 1.5f));
        return (r * BR * pr + m * A.BM * pm) * E0 + mm * BR * ms * E0 * 0.8f;
    };
    auto paint = [&](Vec3 d) {
        f32 y = d.y; Vec3 L = y >= 0 ? lerp(D.horizon, D.zenith, powf(y, 0.5f)) : lerp(D.horizon, D.ground, msmooth(0.0f, 0.06f, -y));
        f32 an = acosf(mclamp(dot(d, S), -1.0f, 1.0f)) / DEG; if (y > -0.05f) L += D.glow * expf(-an / mmax(1.0f, D.glowSize)); return L;
    };
    auto dirAt = [&](f32 u, f32 v) { f32 th = PI * v, ph = TAU * (u - 0.5f); return Vec3(sinf(ph) * sinf(th), cosf(th), -cosf(ph) * sinf(th)); };
    // 有雲的時候圖要細一點；空氣的顏色變化很慢，先算小張的再放大
    std::vector<Vec3> lo; const int lw = 256, lh = 128;
    if (D.clouds > 0) { M.w = 2048; M.h = 1024; if (!D.paint) { lo.resize((size_t)lw * lh); parallelFor((size_t)lh, [&](size_t y) { for (int x = 0; x < lw; x++) lo[y * lw + (size_t)x] = air(dirAt((x + 0.5f) / lw, (y + 0.5f) / lh)); }, 4); } }
    M.px.assign((size_t)M.w * M.h, Vec4());
    auto loAt = [&](f32 u, f32 v) { f32 fx = u * lw - 0.5f, fy = mclamp(v * lh - 0.5f, 0.0f, lh - 1.001f); int x0 = (int)floorf(fx), y0 = (int)fy; f32 tx = fx - x0, ty = fy - y0; auto q = [&](int x, int y) { return lo[(size_t)y * lw + (size_t)((x % lw + lw) % lw)]; }; return lerp(lerp(q(x0, y0), q(x0 + 1, y0), tx), lerp(q(x0, y0 + 1), q(x0 + 1, y0 + 1), tx), ty); };
    const Vec3 sunHere = D.paint ? E0 * D.sunTint * (D.sunPower * msmooth(-1.0f, 1.0f, D.elevation)) : vexp(-A.od(eye, S, 8)) * E0;
    parallelFor((size_t)M.h, [&](size_t y) {
        f32 v = (y + 0.5f) / M.h;
        for (int x = 0; x < M.w; x++) {
            f32 u = (x + 0.5f) / M.w, clear = 1; Vec3 d = dirAt(u, v), L = D.paint ? paint(d) : !lo.empty() ? loAt(u, v) : air(d);
            f32 c = dot(d.y < 0.004f ? norm(Vec3(d.x, 0.004f, d.z)) : d, S);
            if (D.clouds > 0 && d.y > 0.005f) {
                Vec3 q = d * (1.0f / (d.y + 0.12f)) * D.cloudScale, thin, fat; f32 ct = 0, cf = 0;
                if (D.puffy < 1) {                          // 高空薄雲
                    f32 n = fbm(Vec3(q.x * 1.3f, D.seed * 3.7f, q.z * 1.3f), 6, D.seed) * 1.5f + 0.5f; ct = msmooth(1 - D.clouds, 1.25f - D.clouds * 0.6f, n) * msmooth(0.0f, 0.15f, d.y) * 0.85f;
                    thin = sunHere * (0.055f + 0.10f * powf(mmax(0.0f, c), 6.0f)) + L * 0.6f;
                }
                if (D.puffy > 0) {                          // 積雲：密度往太陽那邊再取幾次，越厚的地方底下越暗、邊緣透光
                    auto den = [&](Vec3 p) { f32 b = 0.5f + 0.75f * fbm(Vec3(p.x * 0.55f, D.seed * 5.1f, p.z * 0.55f), 3, D.seed + 60), e = fbm(Vec3(p.x * 2.6f, D.seed * 2.3f, p.z * 2.6f), 5, D.seed + 61); return b + e * 0.28f - (1 - D.clouds); };
                    f32 n = den(q), T = 0; cf = msmooth(0.0f, 0.10f, n) * msmooth(0.005f, 0.06f, d.y); Vec3 to = xz(S - d * S.y) * (0.10f / mmax(0.25f, S.y));
                    if (cf > 0) for (int i = 1; i <= 4; i++) T += mmax(0.0f, den(q + to * (f32)i)); f32 lit = expf(-T * 1.7f) * (0.35f + 0.65f * (1 - msat(n * 1.6f))) , rim = powf(mmax(0.0f, c), 8.0f) * expf(-n * 7) * 0.5f;
                    Vec3 amb = D.paint ? lerp(D.horizon, D.zenith, 0.5f) : loAt(u, 0.25f); fat = sunHere * (0.02f + 0.15f * lit + rim) + amb * (1.1f - 0.45f * msat(n * 1.4f));
                    f32 far_ = msat(1 - d.y * 7); fat = lerp(fat, L * 1.15f, far_ * 0.55f);      // 遠處的雲沉進地平線的霧裡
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
