// 數學：向量、四元數、仿射矩陣。座標：公尺、Y 朝上、右手系；角色與鏡頭的「前方」是 -Z（和 glTF 相機、mooso-engine 一樣）。
#pragma once
#include "base.h"

namespace i2m {

constexpr f32 PI = 3.14159265358979f, TAU = 6.28318530717959f, DEG = PI / 180.0f;

inline f32 mlerp(f32 a, f32 b, f32 t) { return a + (b - a) * t; }
inline f32 msat(f32 x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline f32 msmooth(f32 a, f32 b, f32 x) { f32 t = msat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline f32 mfract(f32 x) { return x - floorf(x); }
inline f32 mmod(f32 x, f32 m) { return x - m * floorf(x / m); }
inline f32 mwrapPi(f32 a) { return a - TAU * floorf(a * (1.0f / TAU) + 0.5f); }
inline f32 msign(f32 x) { return x < 0 ? -1.0f : 1.0f; }
inline f32 sq(f32 x) { return x * x; }
inline f32 remap(f32 x, f32 a, f32 b, f32 c, f32 d) { return c + (d - c) * msat((x - a) / (b - a)); }
inline f32 gaussf(f32 x, f32 s) { return expf(-x * x / (2 * s * s)); }

struct Vec2 {
    f32 x = 0, y = 0;
    constexpr Vec2() {}
    constexpr Vec2(f32 x_, f32 y_) : x(x_), y(y_) {}
};
constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator*(Vec2 a, f32 s) { return {a.x * s, a.y * s}; }
constexpr f32 dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr f32 cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
inline f32 len(Vec2 a) { return sqrtf(dot(a, a)); }
inline Vec2 norm(Vec2 a) { f32 l = len(a); return l > 1e-12f ? a * (1 / l) : Vec2(1, 0); }
inline Vec2 lerp(Vec2 a, Vec2 b, f32 t) { return a + (b - a) * t; }

struct Vec3 {
    f32 x = 0, y = 0, z = 0;
    constexpr Vec3() {}
    constexpr Vec3(f32 x_, f32 y_, f32 z_) : x(x_), y(y_), z(z_) {}
    constexpr explicit Vec3(f32 s) : x(s), y(s), z(s) {}
    f32& operator[](int i) { return (&x)[i]; }
    f32 operator[](int i) const { return (&x)[i]; }
    Vec3& operator+=(Vec3 b) { x += b.x; y += b.y; z += b.z; return *this; }
    Vec3& operator-=(Vec3 b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
    Vec3& operator*=(f32 s) { x *= s; y *= s; z *= s; return *this; }
};
constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
constexpr Vec3 operator*(Vec3 a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }
constexpr Vec3 operator*(f32 s, Vec3 a) { return {a.x * s, a.y * s, a.z * s}; }
constexpr Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
constexpr Vec3 operator/(Vec3 a, f32 s) { return {a.x / s, a.y / s, a.z / s}; }
constexpr Vec3 operator/(Vec3 a, Vec3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
constexpr f32 dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline f32 len(Vec3 a) { return sqrtf(dot(a, a)); }
constexpr f32 len2(Vec3 a) { return dot(a, a); }
inline f32 dist(Vec3 a, Vec3 b) { return len(a - b); }
inline Vec3 norm(Vec3 a) { f32 l = len(a); return l > 1e-12f ? a * (1.0f / l) : Vec3(0, 1, 0); }
inline Vec3 lerp(Vec3 a, Vec3 b, f32 t) { return a + (b - a) * t; }
inline Vec3 vmin(Vec3 a, Vec3 b) { return {mmin(a.x, b.x), mmin(a.y, b.y), mmin(a.z, b.z)}; }
inline Vec3 vmax(Vec3 a, Vec3 b) { return {mmax(a.x, b.x), mmax(a.y, b.y), mmax(a.z, b.z)}; }
inline Vec3 vabs(Vec3 a) { return {fabsf(a.x), fabsf(a.y), fabsf(a.z)}; }
inline Vec3 vfloor(Vec3 a) { return {floorf(a.x), floorf(a.y), floorf(a.z)}; }
inline Vec3 vexp(Vec3 a) { return {expf(a.x), expf(a.y), expf(a.z)}; }
inline Vec3 perp(Vec3 n) { return norm(fabsf(n.y) < 0.9f ? cross(n, Vec3(0, 1, 0)) : cross(n, Vec3(1, 0, 0))); }   // 任一條和 n 垂直的單位向量
inline Vec3 xz(Vec3 a) { return {a.x, 0, a.z}; }

struct Vec4 {
    f32 x = 0, y = 0, z = 0, w = 0;
    constexpr Vec4() {}
    constexpr Vec4(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(Vec3 v, f32 w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    constexpr Vec3 xyz() const { return {x, y, z}; }
};

struct Quat {
    f32 x = 0, y = 0, z = 0, w = 1;
    constexpr Quat() {}
    constexpr Quat(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
};
constexpr Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
constexpr Quat conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
constexpr f32 dot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline Quat norm(Quat q) { f32 l = sqrtf(dot(q, q)); if (l < 1e-12f) return Quat(); f32 s = 1 / l; return {q.x * s, q.y * s, q.z * s, q.w * s}; }
inline Vec3 rot(Quat q, Vec3 v) { Vec3 u(q.x, q.y, q.z), t = cross(u, v) * 2.0f; return v + t * q.w + cross(u, t); }
inline Quat qaxis(Vec3 axis, f32 ang) { f32 s = sinf(ang * 0.5f); return {axis.x * s, axis.y * s, axis.z * s, cosf(ang * 0.5f)}; }
inline Quat qx(f32 a) { return {sinf(a * 0.5f), 0, 0, cosf(a * 0.5f)}; }
inline Quat qy(f32 a) { return {0, sinf(a * 0.5f), 0, cosf(a * 0.5f)}; }
inline Quat qz(f32 a) { return {0, 0, sinf(a * 0.5f), cosf(a * 0.5f)}; }
inline Quat qeuler(f32 pitch, f32 yaw, f32 roll) { return qy(yaw) * qx(pitch) * qz(roll); }      // 先側傾（Z）、再俯仰（X）、最後偏航（Y）
inline Quat qbetween(Vec3 a, Vec3 b) {                                                            // 把方向 a 轉到 b 的最短旋轉
    a = norm(a); b = norm(b);
    f32 w = 1.0f + dot(a, b);
    if (w < 1e-6f) { Vec3 p = perp(a); return {p.x, p.y, p.z, 0}; }
    Vec3 c = cross(a, b);
    return norm(Quat(c.x, c.y, c.z, w));
}
inline Quat nlerp(Quat a, Quat b, f32 t) {
    f32 s = dot(a, b) < 0 ? -1.0f : 1.0f;
    return norm(Quat(a.x + (b.x * s - a.x) * t, a.y + (b.y * s - a.y) * t, a.z + (b.z * s - a.z) * t, a.w + (b.w * s - a.w) * t));
}
inline Quat slerp(Quat a, Quat b, f32 t) {
    f32 d = dot(a, b);
    if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    if (d > 0.9995f) return nlerp(a, b, t);
    f32 th = acosf(mclamp(d, -1.0f, 1.0f)), s = 1.0f / sinf(th), wa = sinf((1 - t) * th) * s, wb = sinf(t * th) * s;
    return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}
inline Quat qbasis(Vec3 X, Vec3 Y, Vec3 Z) {                                                       // 三條正交軸
    f32 t = X.x + Y.y + Z.z;
    Quat q;
    if (t > 0) { f32 s = sqrtf(t + 1) * 2; q = {(Y.z - Z.y) / s, (Z.x - X.z) / s, (X.y - Y.x) / s, 0.25f * s}; }
    else if (X.x > Y.y && X.x > Z.z) { f32 s = sqrtf(1 + X.x - Y.y - Z.z) * 2; q = {0.25f * s, (Y.x + X.y) / s, (Z.x + X.z) / s, (Y.z - Z.y) / s}; }
    else if (Y.y > Z.z) { f32 s = sqrtf(1 + Y.y - X.x - Z.z) * 2; q = {(Y.x + X.y) / s, 0.25f * s, (Z.y + Y.z) / s, (Z.x - X.z) / s}; }
    else { f32 s = sqrtf(1 + Z.z - X.x - Y.y) * 2; q = {(Z.x + X.z) / s, (Z.y + Y.z) / s, 0.25f * s, (X.y - Y.x) / s}; }
    return norm(q);
}
// 面向 fwd（-Z 對準 fwd）、頭頂盡量朝 up
inline Quat qlook(Vec3 fwd, Vec3 up = Vec3(0, 1, 0)) {
    Vec3 z = norm(-fwd), x = cross(up, z);
    if (len2(x) < 1e-10f) x = perp(z);
    x = norm(x);
    return qbasis(x, cross(z, x), z);
}
inline Quat qtwist(Quat q, Vec3 axis) {                                                            // 繞 axis 的扭轉分量
    f32 d = q.x * axis.x + q.y * axis.y + q.z * axis.z;
    Quat t(axis.x * d, axis.y * d, axis.z * d, q.w);
    return dot(t, t) < 1e-12f ? Quat() : norm(t);
}
inline Quat qpow(Quat q, f32 t) { return slerp(Quat(), q, t); }

// 剛體變換＋等比縮放
struct Xf {
    Vec3 p;
    Quat q;
    f32 s = 1;
    constexpr Xf() {}
    constexpr Xf(Vec3 p_, Quat q_ = Quat(), f32 s_ = 1) : p(p_), q(q_), s(s_) {}
    Vec3 pt(Vec3 v) const { return p + rot(q, v * s); }
    Vec3 dir(Vec3 v) const { return rot(q, v); }
    Vec3 inv(Vec3 v) const { return rot(conj(q), v - p) * (1 / s); }
};
inline Xf operator*(const Xf& a, const Xf& b) { return {a.pt(b.p), norm(a.q * b.q), a.s * b.s}; }
inline Xf inverse(const Xf& a) { Quat c = conj(a.q); f32 is = 1.0f / a.s; return {rot(c, a.p * -is), c, is}; }
inline Xf lerp(const Xf& a, const Xf& b, f32 t) { return {lerp(a.p, b.p, t), nlerp(a.q, b.q, t), mlerp(a.s, b.s, t)}; }

// 3×4 仿射矩陣，列優先（和 Vulkan 加速結構的實例矩陣同一種排法）
struct Mat34 {
    f32 m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    Vec3 pt(Vec3 v) const { return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z + m[0][3], m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z + m[1][3], m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z + m[2][3]}; }
    Vec3 dir(Vec3 v) const { return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z, m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z}; }
    Vec3 col(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
    void setCol(int c, Vec3 v) { m[0][c] = v.x; m[1][c] = v.y; m[2][c] = v.z; }
    Vec3 nrm(Vec3 n) const {                                                                       // 法線：用伴隨矩陣，允許非等比縮放與鏡射
        Vec3 a = col(0), b = col(1), c = col(2);
        Vec3 r = cross(b, c) * n.x + cross(c, a) * n.y + cross(a, b) * n.z;
        if (dot(a, cross(b, c)) < 0) r = -r;
        return norm(r);
    }
    f32 det() const { return dot(col(0), cross(col(1), col(2))); }
};
inline Mat34 operator*(const Mat34& a, const Mat34& b) {
    Mat34 r;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0);
    return r;
}
inline Mat34 mtrs(Vec3 t, Quat q = Quat(), Vec3 s = Vec3(1)) {
    Mat34 r;
    r.setCol(0, rot(q, Vec3(1, 0, 0)) * s.x); r.setCol(1, rot(q, Vec3(0, 1, 0)) * s.y); r.setCol(2, rot(q, Vec3(0, 0, 1)) * s.z); r.setCol(3, t);
    return r;
}
inline Mat34 mat34(const Xf& x) { return mtrs(x.p, x.q, Vec3(x.s)); }
inline Mat34 inverse(const Mat34& a) {
    Vec3 x = a.col(0), y = a.col(1), z = a.col(2), t = a.col(3);
    f32 d = dot(x, cross(y, z)), id = d != 0 ? 1 / d : 0;
    Vec3 r0 = cross(y, z) * id, r1 = cross(z, x) * id, r2 = cross(x, y) * id;
    Mat34 r;
    r.m[0][0] = r0.x; r.m[0][1] = r0.y; r.m[0][2] = r0.z; r.m[0][3] = -dot(r0, t);
    r.m[1][0] = r1.x; r.m[1][1] = r1.y; r.m[1][2] = r1.z; r.m[1][3] = -dot(r1, t);
    r.m[2][0] = r2.x; r.m[2][1] = r2.y; r.m[2][2] = r2.z; r.m[2][3] = -dot(r2, t);
    return r;
}

struct Box3 {
    Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
    void add(Vec3 p) { lo = vmin(lo, p); hi = vmax(hi, p); }
    void add(const Box3& b) { lo = vmin(lo, b.lo); hi = vmax(hi, b.hi); }
    Vec3 center() const { return (lo + hi) * 0.5f; }
    Vec3 size() const { return hi - lo; }
    bool valid() const { return hi.x >= lo.x; }
    Box3 grow(f32 r) const { Box3 b; b.lo = lo - Vec3(r); b.hi = hi + Vec3(r); return b; }
};

// 顏色。Rgb：線性；螢幕色碼用 srgb() 轉進來
inline f32 srgbToLin(f32 c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
inline f32 linToSrgb(f32 c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f; }
inline Vec3 srgb(u32 hex) { return {srgbToLin(((hex >> 16) & 255) / 255.0f), srgbToLin(((hex >> 8) & 255) / 255.0f), srgbToLin((hex & 255) / 255.0f)}; }
inline f32 luma(Vec3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

// Catmull-Rom 曲線（centripetal 不必要：控制點由人或代理人排好）
template <class T> inline T catmull(const T& a, const T& b, const T& c, const T& d, f32 t) {
    f32 t2 = t * t, t3 = t2 * t;
    return a * (-0.5f * t3 + t2 - 0.5f * t) + b * (1.5f * t3 - 2.5f * t2 + 1) + c * (-1.5f * t3 + 2 * t2 + 0.5f * t) + d * (0.5f * t3 - 0.5f * t2);
}
template <class T> inline T sampleCurve(const std::vector<T>& p, f32 u) {                          // u ∈ [0,1]
    int n = (int)p.size();
    if (n == 0) return T();
    if (n == 1) return p[0];
    f32 x = msat(u) * (n - 1);
    int i = mmin((int)x, n - 2);
    f32 t = x - i;
    return catmull(p[mmax(i - 1, 0)], p[i], p[i + 1], p[mmin(i + 2, n - 1)], t);
}
// 分段線性查表：keys 是 (x, y) 遞增
inline f32 lut(const std::vector<Vec2>& k, f32 x) {
    if (k.empty()) return 0;
    if (x <= k[0].x) return k[0].y;
    for (size_t i = 1; i < k.size(); i++) if (x <= k[i].x) return mlerp(k[i - 1].y, k[i].y, (x - k[i - 1].x) / mmax(1e-9f, k[i].x - k[i - 1].x));
    return k.back().y;
}
inline f32 lutSmooth(const std::vector<Vec2>& k, f32 x) {                                          // 單調三次（不會過衝）
    int n = (int)k.size();
    if (n == 0) return 0;
    if (x <= k[0].x) return k[0].y;
    if (x >= k[n - 1].x) return k[n - 1].y;
    int i = 0;
    while (i < n - 2 && x > k[i + 1].x) i++;
    auto slope = [&](int a) { return (k[a + 1].y - k[a].y) / mmax(1e-9f, k[a + 1].x - k[a].x); };
    auto tang = [&](int a) -> f32 {
        if (a == 0) return slope(0);
        if (a == n - 1) return slope(n - 2);
        f32 s0 = slope(a - 1), s1 = slope(a);
        return s0 * s1 <= 0 ? 0 : 2 * s0 * s1 / (s0 + s1);
    };
    f32 h = k[i + 1].x - k[i].x, t = (x - k[i].x) / h, t2 = t * t, t3 = t2 * t;
    return k[i].y * (2 * t3 - 3 * t2 + 1) + tang(i) * h * (t3 - 2 * t2 + t) + k[i + 1].y * (-2 * t3 + 3 * t2) + tang(i + 1) * h * (t3 - t2);
}

// ── 噪聲（CPU 端：造形用；材質的細節在著色器裡另外算） ──
f32 vnoise(Vec3 p, u32 seed = 0);                                  // 值噪聲，-1..1
f32 gnoise(Vec3 p, u32 seed = 0);                                  // 梯度噪聲，約 -1..1
f32 fbm(Vec3 p, int oct = 4, u32 seed = 0, f32 gain = 0.5f, f32 lac = 2.03f);
f32 ridged(Vec3 p, int oct = 4, u32 seed = 0);                     // 0..1，脊線在 1
struct Worley { f32 f1, f2; u32 id; Vec3 c; };                     // 最近、次近的胞點距離，與最近胞的編號
Worley worley(Vec3 p, u32 seed = 0, f32 jitter = 1.0f);
Worley worley2(Vec2 p, u32 seed = 0, f32 jitter = 1.0f);
inline f32 noise1(f32 x, u32 seed = 0) { return gnoise(Vec3(x, 0.37f + (f32)(seed % 97) * 1.7f, 0.71f), seed); }

}  // namespace i2m
