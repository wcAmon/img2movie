#include "math.h"

namespace i2m {

namespace {
inline u32 hcell(i32 x, i32 y, i32 z, u32 s) { return hash32((u32)x * 0x8da6b343U ^ (u32)y * 0xd8163841U ^ (u32)z * 0xcb1ab31fU ^ (s * 0x9e3779b9U + 0x1234567U)); }
inline f32 fade(f32 t) { return t * t * t * (t * (t * 6 - 15) + 10); }
inline f32 grad(u32 h, f32 x, f32 y, f32 z) {
    // 12 個稜邊方向
    u32 k = (h >> 13) & 15;
    f32 u = k < 8 ? x : y, v = k < 4 ? y : (k == 12 || k == 14) ? x : z;
    return ((k & 1) ? -u : u) + ((k & 2) ? -v : v);
}
}  // namespace

f32 vnoise(Vec3 p, u32 seed) {
    Vec3 f = vfloor(p);
    i32 X = (i32)f.x, Y = (i32)f.y, Z = (i32)f.z;
    f32 x = p.x - f.x, y = p.y - f.y, z = p.z - f.z, u = fade(x), v = fade(y), w = fade(z);
    auto c = [&](int a, int b, int d) { return hashf(hcell(X + a, Y + b, Z + d, seed)) * 2 - 1; };
    return mlerp(mlerp(mlerp(c(0, 0, 0), c(1, 0, 0), u), mlerp(c(0, 1, 0), c(1, 1, 0), u), v), mlerp(mlerp(c(0, 0, 1), c(1, 0, 1), u), mlerp(c(0, 1, 1), c(1, 1, 1), u), v), w);
}
f32 gnoise(Vec3 p, u32 seed) {
    Vec3 f = vfloor(p);
    i32 X = (i32)f.x, Y = (i32)f.y, Z = (i32)f.z;
    f32 x = p.x - f.x, y = p.y - f.y, z = p.z - f.z, u = fade(x), v = fade(y), w = fade(z);
    auto g = [&](int a, int b, int d) { return grad(hcell(X + a, Y + b, Z + d, seed), x - a, y - b, z - d); };
    return mlerp(mlerp(mlerp(g(0, 0, 0), g(1, 0, 0), u), mlerp(g(0, 1, 0), g(1, 1, 0), u), v), mlerp(mlerp(g(0, 0, 1), g(1, 0, 1), u), mlerp(g(0, 1, 1), g(1, 1, 1), u), v), w);
}
f32 fbm(Vec3 p, int oct, u32 seed, f32 gain, f32 lac) {
    f32 s = 0, a = 1, n = 0;
    for (int i = 0; i < oct; i++) {
        s += a * gnoise(p, seed + (u32)i * 131);
        n += a; a *= gain;
        p = Vec3(p.x * lac + 3.1f, p.y * lac + 7.7f, p.z * lac + 1.3f);
    }
    return s / n;
}
f32 ridged(Vec3 p, int oct, u32 seed) {
    f32 s = 0, a = 1, n = 0;
    for (int i = 0; i < oct; i++) {
        f32 v = 1 - fabsf(gnoise(p, seed + (u32)i * 131));
        s += a * v * v; n += a; a *= 0.5f;
        p = p * 2.03f + Vec3(3.1f, 7.7f, 1.3f);
    }
    return s / n;
}
Worley worley(Vec3 p, u32 seed, f32 jit) {
    Vec3 f = vfloor(p);
    i32 X = (i32)f.x, Y = (i32)f.y, Z = (i32)f.z;
    Worley r{1e9f, 1e9f, 0, Vec3()};
    for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) for (int c = -1; c <= 1; c++) {
        u32 h = hcell(X + a, Y + b, Z + c, seed);
        Vec3 q((f32)(X + a) + 0.5f + (hashf(h) - 0.5f) * jit, (f32)(Y + b) + 0.5f + (hashf(hash32(h)) - 0.5f) * jit, (f32)(Z + c) + 0.5f + (hashf(hash32(h + 77)) - 0.5f) * jit);
        f32 d = dist(p, q);
        if (d < r.f1) { r.f2 = r.f1; r.f1 = d; r.id = h; r.c = q; } else if (d < r.f2) r.f2 = d;
    }
    return r;
}
Worley worley2(Vec2 p, u32 seed, f32 jit) {
    i32 X = (i32)floorf(p.x), Y = (i32)floorf(p.y);
    Worley r{1e9f, 1e9f, 0, Vec3()};
    for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) {
        u32 h = hcell(X + a, Y + b, 0, seed);
        Vec2 q((f32)(X + a) + 0.5f + (hashf(h) - 0.5f) * jit, (f32)(Y + b) + 0.5f + (hashf(hash32(h)) - 0.5f) * jit);
        f32 d = len(p - q);
        if (d < r.f1) { r.f2 = r.f1; r.f1 = d; r.id = h; r.c = Vec3(q.x, 0, q.y); } else if (d < r.f2) r.f2 = d;
    }
    return r;
}

}  // namespace i2m
