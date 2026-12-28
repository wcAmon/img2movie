// 鏡頭用的數學：一律用 double 算，要交給顯示卡的那一刻才變成 float。矩陣是直行存放（和 WebGL 一樣）
#pragma once
#include "../core/math.h"

namespace i2m {

const f64 RAD = 3.141592653589793 / 180, TAU64 = 6.283185307179586;
struct D3 {
    f64 x = 0, y = 0, z = 0; constexpr D3() {} constexpr D3(f64 a, f64 b, f64 c) : x(a), y(b), z(c) {} explicit D3(Vec3 v) : x(v.x), y(v.y), z(v.z) {}
    f64& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; } f64 operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }      // 不能寫成 (&x)[i]：編譯器會當成只用到 x，把 y、z 省掉（-Os 時飛的方向就錯了）
    Vec3 v3() const { return Vec3((f32)x, (f32)y, (f32)z); } bool operator==(const D3& b) const { return x == b.x && y == b.y && z == b.z; }
};
inline D3 operator+(D3 a, D3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline D3 operator-(D3 a, D3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline D3 operator-(D3 a) { return {-a.x, -a.y, -a.z}; }
inline D3 operator*(D3 a, f64 k) { return {a.x * k, a.y * k, a.z * k}; }
inline f64 dot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline D3 cross(D3 a, D3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline f64 len(D3 a) { return sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline D3 norm(D3 a) { f64 l = len(a); if (l == 0) l = 1; return {a.x / l, a.y / l, a.z / l}; }
inline D3 qrot(const f64 q[4], D3 v) { const f64 x = q[0], y = q[1], z = q[2], w = q[3]; const D3 t(2 * (y * v.z - z * v.y), 2 * (z * v.x - x * v.z), 2 * (x * v.y - y * v.x)); return {v.x + w * t.x + y * t.z - z * t.y, v.y + w * t.y + z * t.x - x * t.z, v.z + w * t.z + x * t.y - y * t.x}; }
inline f64 clamp(f64 x, f64 a, f64 b) { return fmin(b, fmax(a, x)); }
inline f64 mix(f64 a, f64 b, f64 k) { return a + (b - a) * k; }
inline f64 round0(f64 x) { return floor(x + 0.5); }                           // 四捨五入（剛好一半往上）

struct M4 { f32 m[16]; f32& operator[](int i) { return m[i]; } f32 operator[](int i) const { return m[i]; } };
inline M4 mul(const M4& a, const M4& b) { M4 o; for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) o[c * 4 + r] = (f32)((f64)a[r] * b[c * 4] + (f64)a[4 + r] * b[c * 4 + 1] + (f64)a[8 + r] * b[c * 4 + 2] + (f64)a[12 + r] * b[c * 4 + 3]); return o; }
inline M4 inv(const M4& M) {
    const f64 a = M[0], b = M[1], c = M[2], d = M[3], e = M[4], f = M[5], g = M[6], h = M[7], i = M[8], j = M[9], k = M[10], l = M[11], n = M[12], o = M[13], p = M[14], q = M[15];
    const f64 A = a * f - b * e, B = a * g - c * e, C = a * h - d * e, D = b * g - c * f, E = b * h - d * f, F = c * h - d * g, G = i * o - j * n, H = i * p - k * n, I = i * q - l * n, J = j * p - k * o, K = j * q - l * o, L = k * q - l * p, t = 1 / (A * L - B * K + C * J + D * I - E * H + F * G);
    const f64 r[16] = {(f * L - g * K + h * J) * t, (c * K - b * L - d * J) * t, (o * F - p * E + q * D) * t, (k * E - j * F - l * D) * t, (g * I - e * L - h * H) * t, (a * L - c * I + d * H) * t, (p * C - n * F - q * B) * t, (i * F - k * C + l * B) * t, (e * K - f * I + h * G) * t, (b * I - a * K - d * G) * t, (n * E - o * C + q * A) * t, (j * C - i * E - l * A) * t, (f * H - e * J - g * G) * t, (a * J - b * H + c * G) * t, (o * B - n * D - p * A) * t, (i * D - j * B + k * A) * t};
    M4 O; for (int u = 0; u < 16; u++) O[u] = (f32)r[u]; return O;
}
inline M4 viewOf(D3 p, D3 R, D3 U, D3 F) { return {{(f32)R.x, (f32)U.x, (f32)-F.x, 0, (f32)R.y, (f32)U.y, (f32)-F.y, 0, (f32)R.z, (f32)U.z, (f32)-F.z, 0, (f32)-dot(R, p), (f32)-dot(U, p), (f32)dot(F, p), 1}}; }
inline M4 persp(f64 fovy, f64 asp, f64 n, f64 f) { const f64 t = 1 / tan(fovy / 2); return {{(f32)(t / asp), 0, 0, 0, 0, (f32)t, 0, 0, 0, 0, (f32)((f + n) / (n - f)), -1, 0, 0, (f32)((2 * f * n) / (n - f)), 0}}; }
struct Plane { f64 p[4]; };
inline void planes(const M4& m, Plane o[6]) { static const int A[6] = {0, 0, 1, 1, 2, 2}; for (int i = 0; i < 6; i++) { const f64 s = i & 1 ? -1 : 1; f64 p[4]; for (int k = 0; k < 4; k++) p[k] = (f64)m[k * 4 + 3] + s * m[k * 4 + A[i]]; const f64 l = sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); for (int k = 0; k < 4; k++) o[i].p[k] = p[k] / l; } }
inline M4 to01(const M4& m) { M4 o = m; for (int c = 0; c < 4; c++) for (int r = 0; r < 3; r++) o[c * 4 + r] = (f32)(0.5 * ((f64)m[c * 4 + r] + m[c * 4 + 3])); return o; }      // 裁切空間 → 0..1
inline f64 halton(int i, int b) { f64 f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; }
// 停下來細修的第 n 次（從 0 起）：從光圈上哪一點看出去（光圈半徑當作 1）、自己先糊開多少（r）。這兩個無理數排出來的點，停在第幾次都撒得很勻；
// 可是才疊幾十次的時候中間還是有縫，糊掉的窗框會變成幾條分開的線。所以每一次自己先糊開一點補滿：前四次整個糊開（就是播放時的樣子），之後越來越小；自己糊開越多，離中心就越近，合起來剛好是整個光圈
struct LensPt { f64 x, y, r; };
inline LensPt lensPt(int n) { const f64 a = 0.5 + (n + 1) * 0.7548776662466927, b = 0.5 + (n + 1) * 0.5698402909980532, r = fmin(1, 2 / sqrt(n + 1.0)), d = sqrt((a - floor(a)) * (1 - r * r)), t = 2 * 3.141592653589793 * (b - floor(b)); return {d * cos(t), d * sin(t), r}; }

// 鏡頭。room：繞著誰看——看著哪裡、中間的枝葉讓開多寬（0：不用）；shot：影片的第幾個鏡頭（−1：不是影片的）
struct Cam { D3 pos, R, U, F; f64 fov = 40, lens = 0, focus = 5, exposure = 1, room[4] = {0, 0, 0, 0}, fov0 = 40, fade = 1; int shot = 0; bool cut = false; D3 face; };
inline Cam lookAt(D3 pos, D3 at, f64 fov, f64 exposure) { Cam c; c.pos = pos; c.F = norm(at - pos); c.R = norm(cross(c.F, D3(0, 1, 0))); c.U = cross(c.R, c.F); c.fov = c.fov0 = fov; c.exposure = exposure; return c; }
inline Cam turned(D3 pos, const f64 q[4]) { Cam c; c.pos = pos; c.R = qrot(q, D3(1, 0, 0)); c.U = qrot(q, D3(0, 1, 0)); c.F = qrot(q, D3(0, 0, -1)); return c; }      // 鏡頭看 −Z

}  // namespace i2m
