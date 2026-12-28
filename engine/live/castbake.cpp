#include "castbake.h"
#include <array>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>
#include "../gfx/render.h"
#include "dark.h"
#include "reduce.h"
#include "sheet.h"

namespace i2m {
namespace {

// 對稱矩陣的特徵值與特徵向量（Householder 三對角化＋QL）。a 進來是矩陣，出去是特徵向量（一欄一個）
void symEig(int n, std::vector<f64>& a, std::vector<f64>& d) {
    std::vector<f64> e((size_t)n); d.assign((size_t)n, 0); auto A = [&](int i, int j) -> f64& { return a[(size_t)i * (size_t)n + (size_t)j]; }; f64 *D = d.data(), *E = e.data();
    for (int i = n - 1; i > 0; i--) {
        const int l = i - 1; f64 h = 0, sc = 0; if (l > 0) for (int k = 0; k <= l; k++) sc += fabs(A(i, k));
        if (l > 0 && sc != 0) {
            for (int k = 0; k <= l; k++) { A(i, k) /= sc; h += A(i, k) * A(i, k); } f64 f = A(i, l), g = f >= 0 ? -sqrt(h) : sqrt(h); E[i] = sc * g; h -= f * g; A(i, l) = f - g; f = 0;
            for (int j = 0; j <= l; j++) { A(j, i) = A(i, j) / h; g = 0; for (int k = 0; k <= j; k++) g += A(j, k) * A(i, k); for (int k = j + 1; k <= l; k++) g += A(k, j) * A(i, k); E[j] = g / h; f += E[j] * A(i, j); }
            const f64 hh = f / (h + h); for (int j = 0; j <= l; j++) { f = A(i, j); E[j] = g = E[j] - hh * f; for (int k = 0; k <= j; k++) A(j, k) -= f * E[k] + g * A(i, k); }
        } else E[i] = A(i, l);
        D[i] = h;
    }
    D[0] = 0; E[0] = 0;
    for (int i = 0; i < n; i++) { if (D[i] != 0) for (int j = 0; j < i; j++) { f64 g = 0; for (int k = 0; k < i; k++) g += A(i, k) * A(k, j); for (int k = 0; k < i; k++) A(k, j) -= g * A(k, i); } D[i] = A(i, i); A(i, i) = 1; for (int j = 0; j < i; j++) A(j, i) = A(i, j) = 0; }
    for (int i = 1; i < n; i++) E[i - 1] = E[i];
    E[n - 1] = 0;
    for (int l = 0; l < n; l++) for (int it = 0; it < 60; it++) {
        int m = l; for (; m < n - 1; m++) if (fabs(E[m]) <= 1e-15 * (fabs(D[m]) + fabs(D[m + 1]))) break; if (m == l) break;
        f64 g = (D[l + 1] - D[l]) / (2 * E[l]), r = hypot(g, 1.0), s = 1, c = 1, p = 0; g = D[m] - D[l] + E[l] / (g + (g >= 0 ? r : -r)); int i = m - 1;
        for (; i >= l; i--) { f64 f = s * E[i], b = c * E[i]; E[i + 1] = r = hypot(f, g); if (r == 0) { D[i + 1] -= p; E[m] = 0; break; } s = f / r; c = g / r; g = D[i + 1] - p; r = (D[i] - g) * s + 2 * c * b; D[i + 1] = g + (p = s * r); g = c * r - b; for (int k = 0; k < n; k++) { f = A(k, i + 1); A(k, i + 1) = s * A(k, i) + c * f; A(k, i) = c * A(k, i) - s * f; } }
        if (r == 0 && i >= l) continue; D[l] -= p; E[l] = g; E[m] = 0;
    }
}
// 六元一次方程組（高斯消去，帶選主元）
void solve6(f64 A[6][7]) { for (int c = 0; c < 6; c++) { int b = c; for (int r = c + 1; r < 6; r++) if (fabs(A[r][c]) > fabs(A[b][c])) b = r; for (int k = 0; k < 7; k++) std::swap(A[c][k], A[b][k]); if (fabs(A[c][c]) < 1e-12) continue; for (int r = 0; r < 6; r++) if (r != c) { const f64 f = A[r][c] / A[c][c]; for (int k = c; k < 7; k++) A[r][k] -= f * A[c][k]; } } for (int c = 0; c < 6; c++) A[c][6] = fabs(A[c][c]) < 1e-12 ? 0 : A[c][6] / A[c][c]; }

// 骨頭只存得下搬、轉、等比的大小。左右相反（parts 的 mirror）、三邊不等比、歪的都是固定的形狀：拆出來先做進網格。回傳 U：m ＝（搬＋轉）× U
Mat34 shapeOf(const Mat34& m) {
    const Vec3 a = m.col(0), b = m.col(1), c = m.col(2); const f32 d = m.det(); if (fabsf(d) < 1e-12f) return Mat34(); const f32 k = cbrtf(fabsf(d)); Vec3 x = a / (d < 0 ? -k : k), y = b / k, z = c / k;
    for (int i = 0; i < 24; i++) { const f32 e = 0.5f / dot(x, cross(y, z)); const Vec3 u = cross(y, z) * e, v = cross(z, x) * e, w = cross(x, y) * e; x = x * 0.5f + u; y = y * 0.5f + v; z = z * 0.5f + w; }      // 一直和自己的反轉置平均，就會變成最接近的旋轉
    Mat34 U; for (int e = 0; e < 3; e++) { const Vec3 q = m.col(e); U.setCol(e, Vec3(dot(x, q), dot(y, q), dot(z, q))); } return U;
}
bool even(const Mat34& U) { const f32 s = U.m[0][0]; f32 e = 0; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) e = mmax(e, fabsf(U.m[i][j] - (i == j ? s : 0))); return s > 0 && e < 1e-3f * s; }      // 等比放大：骨頭自己存得下

Xf xfOf(const Mat34& m) { const f32 s = cbrtf(mmax(1e-12f, m.det())); return Xf(m.col(3), norm(qbasis(m.col(0) / s, m.col(1) / s, m.col(2) / s)), s); }
// L：x → p + 轉 x × s（每一格）。找一個點 c 繞著轉、停在 d：c、d 固定時還差多少平移最小。c0：這根骨頭帶的東西的中心（轉不動的時候，c 就留在附近）
void pivotOf(const Xf* L, const Quat* q, size_t n, f32 s, Vec3 c0, Vec3& c, Vec3& d) {
    f64 A[6][7] = {}; for (size_t f = 0; f < n; f++) { const Vec3 t = L[f].pt(c0); Vec3 R[3]; for (int e = 0; e < 3; e++) { Vec3 u; u[e] = 1; R[e] = rot(q[f], u) * s; } for (int r = 0; r < 3; r++) { const f64 J[6] = {-R[0][r], -R[1][r], -R[2][r], r == 0 ? 1.0 : 0.0, r == 1 ? 1.0 : 0.0, r == 2 ? 1.0 : 0.0}; for (int g = 0; g < 6; g++) { for (int h = 0; h < 6; h++) A[g][h] += J[g] * J[h]; A[g][6] += J[g] * t[r]; } } }
    for (int e = 0; e < 3; e++) A[e][e] += 3e-4 * (f64)n; solve6(A); c = c0 + Vec3((f32)A[0][6], (f32)A[1][6], (f32)A[2][6]); d = Vec3((f32)A[3][6], (f32)A[4][6], (f32)A[5][6]);
}
struct Src { u32 v[3]; f32 w[3]; };                                           // 減面後的一個頂點，在原本網格的哪個三角形裡
// 在原本的網格上找「我是哪一點」：好幾個姿勢一起量。只看一個姿勢的話，剛好貼著的兩層布（裙子前後片、摺起來的領子）會認錯層，換個姿勢就扯開
struct Finder {
    Bvh B; std::vector<const Vec3*> P; const std::vector<u32>* idx = nullptr; const std::vector<u32>* aux = nullptr;      // P[0]：搜尋用的姿勢，其餘的一起算距離；aux：頂點的材質槽
    void build(const std::vector<Vec3>& p, const std::vector<u32>& ix) { P.assign(1, p.data()); idx = &ix; B.build(p, ix); }
    // q[k]：這一點在第 k 個姿勢的位置。回傳各姿勢距離平方的和最小的那一點。slot：只找這種材質（襯衫貼著鈕扣，抄到鈕扣的座標，格子就繞著鈕扣一圈一圈）
    Src find(const Vec3* q, f32 most, bool* ok = nullptr, u32 slot = ~0u) const {
        Src r{{0, 0, 0}, {1, 0, 0}}; f32 best = most * most * (f32)P.size(); bool any = false; if (B.nodes.empty()) { if (ok) *ok = false; return r; } const Vec3 q0 = q[0]; u32 st[64]; int sp = 0; st[sp++] = 0;
        auto far = [&](const Bvh::Node& n) { return len2(vmax(vmax(n.lo - q0, q0 - n.hi), Vec3(0))); };
        while (sp) {
            const Bvh::Node& n = B.nodes[st[--sp]]; if (far(n) >= best) continue; if (!n.count) { const f32 a = far(B.nodes[n.left]), b = far(B.nodes[n.left + 1]); if (a <= b) st[sp++] = n.left + 1, st[sp++] = n.left; else st[sp++] = n.left, st[sp++] = n.left + 1; continue; }
            for (u32 i = n.left; i < n.left + n.count; i++) {
                const u32* t = &(*idx)[(size_t)B.order[i] * 3]; if (slot != ~0u && ((*aux)[t[0]] & 255) != slot) continue; f32 aa = 0, ab = 0, bb = 0, ad = 0, bd = 0, dd = 0; for (size_t k = 0; k < P.size(); k++) { const Vec3 A = P[k][t[0]], x = P[k][t[1]] - A, y = P[k][t[2]] - A, d = q[k] - A; aa += dot(x, x); ab += dot(x, y); bb += dot(y, y); ad += dot(x, d); bd += dot(y, d); dd += dot(d, d); }
                auto cost = [&](f32 u, f32 w) { return dd - 2 * (u * ad + w * bd) + u * u * aa + 2 * u * w * ab + w * w * bb; }; const f32 det = aa * bb - ab * ab; f32 U[4], W[4]; int m = 0; if (det > 1e-20f) { const f32 u = (ad * bb - bd * ab) / det, w = (bd * aa - ad * ab) / det; if (u >= 0 && w >= 0 && u + w <= 1) U[m] = u, W[m++] = w; }
                if (!m) { U[m] = msat(aa > 0 ? ad / aa : 0), W[m++] = 0; U[m] = 0, W[m++] = msat(bb > 0 ? bd / bb : 0); const f32 cc = aa - 2 * ab + bb, h = msat(cc > 0 ? (bd - ad + aa - ab) / cc : 0); U[m] = 1 - h, W[m++] = h; }      // 三條邊上各找最近的
                for (int e = 0; e < m; e++) if (const f32 c = mmax(0.0f, cost(U[e], W[e])); c < best || !any) { if (c >= best) continue; best = c; any = true; r = Src{{t[0], t[1], t[2]}, {1 - U[e] - W[e], U[e], W[e]}}; }
            }
        }
        if (ok) *ok = any; return r;
    }
};

// 小東西（鈕扣、眼鏡框、領結的結）差一公釐就毀了，大外套差一公釐看不出來：誤差照東西自己的大小算，不然整顆拿掉反而比較便宜。
// 每個頂點的誤差要貴幾倍：看它所在的那一件（連在一起的三角形；位置相同的頂點算連在一起）外框多大；硬的配件（hard）再看多細多薄——衣服都是薄薄一層，不能這樣看
std::vector<f32> dear(const std::vector<Vec3>& P, const std::vector<u32>& idx, bool hard) {
    const u32 n = (u32)P.size(); std::vector<u32> up(n), ord(n); for (u32 v = 0; v < n; v++) up[v] = ord[v] = v; auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; auto q = [&](u32 v, int e) { return (i32)lrintf(P[v][e] * 1e5f); };
    std::sort(ord.begin(), ord.end(), [&](u32 a, u32 b) { for (int e = 0; e < 3; e++) if (const i32 x = q(a, e), y = q(b, e); x != y) return x < y; return a < b; }); for (u32 i = 1; i < n; i++) if (const u32 a = ord[i - 1], b = ord[i]; q(a, 0) == q(b, 0) && q(a, 1) == q(b, 1) && q(a, 2) == q(b, 2)) up[top(a)] = top(b);
    for (size_t i = 0; i < idx.size(); i += 3) { up[top(idx[i + 1])] = top(idx[i]); up[top(idx[i + 2])] = top(idx[i]); } struct Lump { Box3 b; f64 vol = 0, area = 0; }; std::vector<Lump> B(n); for (u32 v = 0; v < n; v++) B[top(v)].b.add(P[v]);
    if (hard) for (size_t i = 0; i < idx.size(); i += 3) { Lump& l = B[top(idx[i])]; const Vec3 o = l.b.lo, a = P[idx[i]] - o, b = P[idx[i + 1]] - o, c = P[idx[i + 2]] - o; l.vol += dot(a, cross(b, c)) / 6; l.area += len(cross(b - a, c - a)) / 2; }
    std::vector<f32> k(n); for (u32 v = 0; v < n; v++) { const Lump& l = B[top(v)]; const f32 thick = hard && l.area > 0 ? (f32)(6 * fabs(l.vol) / l.area) : 1; k[v] = mclamp(sq(0.15f / mmax(len(l.b.hi - l.b.lo), 1e-3f)), 1.0f, 40.0f) * mclamp(0.03f / mmax(thick, 1e-3f), 1.0f, 8.0f); } return k;
}

// 只用在衣服：掛在身上的東西（眼鏡框、鈕扣）細得兩側不到五公釐，會被撐胖。兩層布靠得很近（領子的裡外兩片、袖口、貼著皮膚的領口）：減面以後一層差一公釐，就會從另一層戳出來。每個點往正前方、正後方看 ROOM 之內有沒有另一層，
// 有的話兩層各讓開一半，讓中間至少有 ROOM。皮膚和皮膚（嘴唇、眼皮）不動。回傳每個點要挪多少（公尺，靜止的樣子）；tight：隔壁那層有多近（0 沒有、1 貼著）
std::vector<Vec3> apart(const std::vector<Vec3>& P, const std::vector<Vec3>& N, const std::vector<u32>& idx, const std::vector<u8>& body, std::vector<f32>& tight) {
    const f32 ROOM = 0.0045f, MOST = 0.0018f; const size_t n = P.size(); std::vector<f32> d(n, 0); std::vector<Vec3> out(n); tight.assign(n, 0); if (idx.empty()) return out; Bvh B; B.build(P, idx);
    parallelFor((n + 511) / 512, [&](size_t bl) { for (size_t v = bl * 512; v < mmin(n, bl * 512 + 512); v++) {
        const Vec3 g = N[v]; if (len2(g) < 0.5f) continue; auto near = [&](Vec3 w) { f32 at = 2e-4f; for (int k = 0; k < 4; k++) { const Hit h = B.ray(P[v] + w * at, w, ROOM - at); if (!h.ok()) return 0.0f; const u32* t = &idx[B.order[h.tri] * 3]; const f32 l = at + h.t; if (t[0] == v || t[1] == v || t[2] == v || fabsf(dot(B.triN(h.tri), g)) < 0.5f) { at = l + 1e-4f; if (at >= ROOM) return 0.0f; continue; } return body[v] && body[t[0]] ? 0.0f : mmin(MOST, (ROOM - l) * 0.5f); } return 0.0f; };
        const f32 b = near(-g), c = near(g); d[v] = b - c; tight[v] = mmax(b, c) / MOST; } });
    for (int it = 0; it < 2; it++) { const std::vector<f32> was = tight; for (size_t i = 0; i < idx.size(); i++) { const u32 a = idx[i], b = idx[i % 3 == 2 ? i - 2 : i + 1]; tight[a] = mmax(tight[a], was[b] * 0.9f); tight[b] = mmax(tight[b], was[a] * 0.9f); } }
    for (int it = 0; it < 2; it++) { std::vector<f32> s(n, 0), w(n, 0); for (size_t i = 0; i < idx.size(); i += 3) for (int e = 0; e < 3; e++) for (int f = 1; f < 3; f++) { const u32 a = idx[i + (size_t)e], b = idx[i + (size_t)((e + f) % 3)]; s[a] += d[b]; w[a] += 1; } for (size_t v = 0; v < n; v++) if (w[v] > 0) d[v] = d[v] * 0.5f + s[v] / w[v] * 0.5f; }
    for (size_t v = 0; v < n; v++) out[v] = N[v] * d[v]; return out;
}

// 布上有針孔大的小洞（肩線、腋下：裡外兩層黏在一起的地方）。減面收到剩三條邊就不能再收，那三個點卻可以在平面上各自跑遠，兩公釐的針孔變成一公分的黑三角形。
// 找「三條邊圍一圈、中間沒有面，外面那圈是平的、裡面往下凹」的，補一個三角形蓋住。只看封閉的殼。回傳補了幾個
size_t cover(const std::vector<Vec3>& p, std::vector<u32>& idx, const std::vector<u32>& tag, const std::vector<u8>& shell) {
    const u32 n = (u32)p.size(); std::vector<u32> rep(n); { std::map<std::array<i32, 3>, u32> at; for (u32 v = 0; v < n; v++) { const Vec3 q = p[v] * 1e5f; rep[v] = at.insert({{(i32)lrintf(q.x), (i32)lrintf(q.y), (i32)lrintf(q.z)}, v}).first->second; } }
    std::unordered_map<u64, u32> edge; edge.reserve(idx.size()); std::vector<std::vector<u32>> to(n); auto key = [](u32 a, u32 b) { return (u64)a << 32 | b; };      // 有方向的邊 → 三角形的哪個角
    for (u32 i = 0; i < (u32)idx.size(); i++) { if (tag[idx[i]] >= shell.size() || shell[tag[idx[i]]] != 1) continue; const u32 a = rep[idx[i]], b = rep[idx[i % 3 == 2 ? i - 2 : i + 1]]; if (edge.insert({key(a, b), i}).second) to[a].push_back(b); }
    auto face = [&](u32 c) { const u32 t = c / 3 * 3; return norm(cross(p[idx[t + 1]] - p[idx[t]], p[idx[t + 2]] - p[idx[t]])); }; std::vector<u32> add;
    for (u32 a = 0; a < n; a++) for (u32 b : to[a]) { if (b < a) continue; for (u32 c : to[b]) { if (c < a || c == a) continue; const auto e2 = edge.find(key(c, a)); if (e2 == edge.end()) continue; const u32 in[3] = {edge[key(a, b)], edge[key(b, c)], e2->second}; if (in[0] / 3 == in[1] / 3 || in[1] / 3 == in[2] / 3 || in[2] / 3 == in[0] / 3) continue;
        const u32 r[3] = {a, b, c}; const Vec3 x = cross(p[b] - p[a], p[c] - p[a]), g = norm(x); if (len(x) < 1e-7f || mmax(dist(p[a], p[b]), mmax(dist(p[b], p[c]), dist(p[c], p[a]))) > 0.05f) continue;
        u32 w[3] = {0, 0, 0}; bool ok = true; for (int k = 0; k < 3 && ok; k++) { const auto o = edge.find(key(r[(k + 1) % 3], r[k])); if (o == edge.end()) { ok = false; break; } const u32 t = o->second / 3 * 3, far = idx[t + (o->second - t + 2) % 3]; w[(k + 1) % 3] = idx[o->second];
            const Vec3 side = cross(g, p[r[(k + 1) % 3]] - p[r[k]]); ok = dot(face(o->second), g) > 0.6f && dot(p[far] - p[r[k]], side) < 0 && dot(face(in[k]), g) < 0.6f; }      // 外面那片接著平平地過去、裡面那片往下折
        if (ok && tag[w[0]] == tag[w[1]] && tag[w[1]] == tag[w[2]]) add.insert(add.end(), {w[0], w[1], w[2]}); } }
    idx.insert(idx.end(), add.begin(), add.end()); return add.size() / 3;
}

// 布的邊（下襬、袖口、領子）是裡外兩層對折相接的地方，減面後兩層常常共用一個頂點，法線卻只有一條：其中一層的三角形整片變暗，看起來像布裂了一道。
// 這種頂點拆開，一層一個，法線照自己那一層的面（位置一樣，不會有縫；三角形不會變多）。只看封閉的殼
void unfold(std::vector<Vec3>& p, std::vector<u32>& idx, std::vector<f32>& a, int K, std::vector<u32>& tag, f32 wn, const std::vector<u8>& shell) {
    const u32 n = (u32)p.size(); const size_t W = (size_t)K; std::vector<u32> up(n); for (u32 v = 0; v < n; v++) up[v] = v; auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; for (size_t i = 0; i < idx.size(); i += 3) for (size_t e = 1; e < 3; e++) up[top(idx[i])] = top(idx[i + e]);
    auto N = [&](u32 v) { return Vec3(a[v * W], a[v * W + 1], a[v * W + 2]); }; auto set = [&](u32 v, Vec3 g) { g = norm(g) * wn; for (int e = 0; e < 3; e++) a[v * W + (size_t)e] = g[e]; }; auto face = [&](size_t t) { return cross(p[idx[t + 1]] - p[idx[t]], p[idx[t + 2]] - p[idx[t]]); };
    std::vector<f64> same(n, 0); std::vector<std::vector<u32>> own(n); for (size_t i = 0; i < idx.size(); i += 3) { same[top(idx[i])] += dot(face(i), N(idx[i]) + N(idx[i + 1]) + N(idx[i + 2])); for (size_t e = 0; e < 3; e++) own[idx[i + e]].push_back((u32)(i + e)); }      // 三角形繞的方向和存的法線不一定同邊
    for (u32 v = 0; v < n; v++) {
        if (tag[v] >= shell.size() || shell[tag[v]] != 1) continue; const f32 way = same[top(v)] < 0 ? -1.0f : 1.0f; std::vector<std::pair<u32, Vec3>> left; const Vec3 was = N(v); bool off = false;
        for (u32 c : own[v]) { const size_t t = c / 3 * 3; const Vec3 g = face(t) * way; f32 l = 0; for (size_t e = 0; e < 3; e++) l = mmax(l, dist(p[idx[t + e]], p[idx[t + (e + 1) % 3]])); if (len(g) < l * 0.0005f) continue; left.push_back({c, g}); off |= dot(g, was) < 0.7f * len(g) * len(was); }      // 不到半公釐寬的，朝哪邊不準
        bool back = false; Vec3 all; for (auto& f : left) { back |= dot(f.second, was) < 0.1f * len(f.second) * len(was); all += f.second; } bool fold = dot(all, was) < 0.7f * len(all) * len(was); for (auto& f : left) for (auto& g : left) fold |= dot(f.second, g.second) < -0.5f * len(f.second) * len(g.second); if (!(fold ? off : back)) continue;
        // 皺褶的法線是兩邊的平均，下襬、袖口對折那一圈的不是；有兩片差到一百二十度的也是對折。對折的地方：從最大的一片開始，差不到六十度的算同一層；原本的法線和這一層差不到四十五度就留著，不然用這一層自己的（下襬最底下那一圈的法線朝下，用在五公分長的三角形上會拉出一片深色的楔子）。皺褶：法線背對的那幾片才分開，其他的照舊，皺褶才不會變成一片一片的硬邊
        const std::vector<f32> z(a.begin() + (std::ptrdiff_t)(v * W), a.begin() + (std::ptrdiff_t)((v + 1) * W)); const f32 near = fold ? 0.5f : 0.1f, like = fold ? 0.7f : 0.5f; bool first = true;
        for (int it = 0; it < 5 && !left.empty(); it++) {
            Vec3 dir, sum; if (!it && !fold) dir = was; else for (auto& f : left) if (len(f.second) > len(dir)) dir = f.second; std::vector<std::pair<u32, Vec3>> mine, rest; for (auto& f : left) (dot(f.second, dir) >= near * len(f.second) * len(dir) ? mine : rest).push_back(f); if (mine.empty()) continue; for (auto& f : mine) sum += f.second;
            u32 w = v; if (!first) { w = (u32)p.size(); p.push_back(Vec3(p[v])); tag.push_back(u32(tag[v])); a.insert(a.end(), z.begin(), z.end()); for (auto& f : mine) idx[f.first] = w; } if (dot(norm(sum), norm(was)) < like) set(w, sum); first = false; left.swap(rest);
        }
    }
}

const f32 CALM = 0.02f;                                                        // 只有靜止的樣子才看得到的，當作看得到這麼多（一般的是 0.05 到 0.6）
const int JIT = 8;                                                            // 量光的時候，每個頂點在它負責的範圍裡輪流取幾個地方
struct Surf {
    int actor = 0, part = 0, rigid = -1; bool skinned = false, cloth = false, crisp = false; int wraps = 0; u32 mat = 0; f32 size = 1, most = 1; Mesh own; Mat34 undo; const Mesh* rest = nullptr;      // undo：形狀已經做進 own 的，算位置時要扣掉。size：道具的 scale，own 裡的一公尺現在是世界的幾公尺；most：抽樣的姿勢裡最大的
    const std::vector<Material>* mats = nullptr;
    std::vector<u8> shell, wrong;                                              // 每個材質槽：1 只用在封閉的殼上、2 有破口、0 沒用到；每個頂點：在裡外相反的殼上
    std::vector<std::vector<Vec3>> at; std::vector<f32> imp, vis, lit, px;     // 幾個抽樣姿勢的世界座標（只有減面的時候有）；重要性；看得到多少；收到的光（開根號）；影片的鏡頭最近時，網格裡的一公尺是幾個像素
    bool gape = false; f32 gapeAt = 0;      // 嘴有張開的時候：口腔的內壁整個留著，嘴裡的破口不補。gapeAt：第幾秒張得最開
    Mesh m; std::vector<Src> src, jit; std::vector<u8> flip; std::vector<std::pair<u32, u32>> twin; std::vector<Vec3> path, first, five, p0; size_t bone0 = 0;    // 減面後：網格、來源、每一格的世界座標（格 × 頂點；輪到這個角色才有）、其中的第一格、平均抽五格、變形之前的位置、骨頭從第幾根開始
    const Mesh& mesh() const { return rest ? *rest : own; } u32 kind(u32 slot) const { return slot < mats->size() ? (*mats)[slot].kind : (u32)K_PLAIN; }
};
struct Tress { int actor = 0, part = 0; const HairDesc* d = nullptr; size_t n = 0; std::vector<Vec3> path; std::vector<HairRootGpu> root; u32 mat = 0; };      // path、root：每一格；輪到這個角色才有，之後 root 只留中間那一格

// 近看要圓：帽子、傘柄、眼鏡這種整塊不變形的東西，輪廓有折角一眼就看得出來，法線再平滑也蓋不住。
// 一塊一塊先減減看，量看得到的點離減完的面幾個像素（影片的鏡頭最近的時候；鏡頭沒靠近的，照走到兩公尺內算）。九成五的點差超過 TURN，就把這一塊的位置算得更要緊，法線和顏色照舊。只看最遠的一點不行：
// 帽簷捲邊那種幾公釐的細節會拖著整頂帽子一起變細。偏差大約和要緊程度的立方根成反比，所以每次乘三次方。回傳每一塊乘了多少；tag 的第 8 位以上是第幾塊（0＝衣服、皮膚，不動）
static std::vector<f32> rounder(const Surf& s, const std::vector<u32>& back, const std::vector<Vec3>& p, const std::vector<u32>& idx, std::vector<f32>& a, int K, int KP, std::vector<u32>& tag, std::vector<f32>& imp, const ReduceOpt& q, bool say) {
    const f32 TURN = 0.5f, NEAR = 770, SEEN = 0.01f; const size_t n = p.size(), k = (size_t)K; std::vector<f32> much(1, 1.0f); if (s.cloth || (s.rigid < 0 && s.rest->skin.empty())) return much;
    std::vector<u32> up(n); for (u32 v = 0; v < n; v++) up[v] = v; auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; for (size_t i = 0; i < idx.size(); i += 3) for (size_t e = 1; e < 3; e++) up[top(idx[i + e])] = top(idx[i]);
    std::vector<int> bone(n, -2); if (s.rigid < 0) for (u32 v = 0; v < n; v++) { const u32 kd = s.kind(tag[v]); const Skin4& w = s.rest->skin[back[v]]; int j = -1; f32 m = kd == K_CLOTH ? 0.999f : 0; if (kd != K_SKIN && kd != K_HAIR && kd != K_EYE && kd != K_COAT) for (int e = 0; e < 4; e++) if (w.w[e] > m) m = w.w[e], j = w.j[e]; int& b = bone[top(v)]; b = b == -2 || b == j ? j : -1; }      // 身上的：整塊主要都跟著同一根骨頭走才算（馬鞍的邊會跟著肚子動一點，也算）；布要完全不變形的，帽子才算，衣服上的碎塊不算
    std::vector<u32> no(n, 0); std::vector<std::vector<u32>> tris(1); for (size_t i = 0; i < idx.size(); i += 3) { const u32 r = top(idx[i]); if (s.rigid < 0 && bone[r] < 0) continue; if (!no[r]) no[r] = (u32)tris.size(), tris.emplace_back(); for (size_t e = 0; e < 3; e++) tris[no[r]].push_back(idx[i + e]); }
    much.resize(tris.size(), 1.0f); std::vector<u32> nw(n, ~0u); size_t was = 0, now = 0; f32 far0 = 0, far1 = 0; auto soften = [&](std::vector<f32>& z, size_t v, f32 g) { for (int e = 0; e < K; e++) if (e < 10 || e >= 10 + KP) z[v * k + (size_t)e] *= g; };
    for (size_t l = 1; l < tris.size(); l++) {
        std::vector<u32> of, i0, t0; std::vector<Vec3> p0; std::vector<f32> a0, w0; Box3 b; for (u32 v : tris[l]) { if (nw[v] == ~0u) { nw[v] = (u32)of.size(); of.push_back(v); p0.push_back(p[v]); b.add(p[v]); t0.push_back(tag[v]); w0.push_back(imp[v]); a0.insert(a0.end(), a.begin() + (std::ptrdiff_t)(v * k), a.begin() + (std::ptrdiff_t)((v + 1) * k)); } i0.push_back(nw[v]); }
        std::vector<f32> px(of.size(), 0); for (size_t v = 0; v < of.size(); v++) if (s.vis[back[of[v]]] > SEEN) px[v] = mmax(s.px[back[of[v]]], NEAR * s.most);
        f32 f = 1, good = 0, x = 0; size_t first = 0, last = 0; const f32 turn = mclamp(len(b.hi - b.lo) * 0.5f * NEAR * s.most * 0.01f, 0.2f, TURN);      // 小東西（眼鏡框、鈕扣）照自己的大小算：差半個像素，圓框就是十三邊形
        for (int it = 0; it < 5; it++) {
            std::vector<Vec3> p1 = p0; std::vector<u32> i1 = i0, t1 = t0; std::vector<f32> a1 = a0, w1 = w0, d; for (size_t v = 0; v < of.size(); v++) { if (px[v] > 0) w1[v] *= f; soften(a1, v, 1 / sqrtf(f)); }
            reduceMesh(p1, i1, a1, K, t1, w1, q); Bvh Q; if (!i1.empty()) Q.build(p1, i1); const f32 all = len(b.hi - b.lo) * 0.5f;      // 整塊減到不見：差的就是它自己有多大
            for (size_t v = 0; v < of.size(); v++) if (px[v] > 0) { Vec3 c, m; d.push_back((i1.empty() ? all : Q.closest(p0[v], all, &c, &m)) * px[v]); }
            if (d.empty()) x = 0; else { const auto at = d.begin() + (std::ptrdiff_t)((d.size() - 1) * 95 / 100); std::nth_element(d.begin(), at, d.end()); x = *at / turn; } last = i1.size() / 3; if (!it) first = last, far0 = mmax(far0, x * turn);
            if (x < 1.1f) good = good > 0 ? mmin(good, f) : f; if (x < 1.1f && (f <= 1 || x > 0.8f)) break; if (it < 4) f = mclamp(f * x * x * x, 1.0f, 4096.0f * sq(sq(mmax(1.0f, s.most))));
        }
        const f32 m = much[l] = good > 0 ? good : f; was += first; now += last; far1 = mmax(far1, x * turn); for (size_t v = 0; v < of.size(); v++) { const u32 u = of[v]; nw[u] = ~0u; tag[u] |= (u32)l << 8; if (px[v] > 0) imp[u] *= m; soften(a, u, 1 / sqrtf(m)); }
    }
    if (say && now != was) printf("  角色 %d 不變形的 %zu 塊要近看也圓：%zu → %zu 個三角形，九成五的點差 %.1f → %.1f 像素以內\n", s.actor, tris.size() - 1, was, now, far0, far1); return much;
}

// 牙齒是一顆一顆分開的小殼（一顆四、五百個三角形，只在牙根有一圈開口），嘴巴張開時只露出一小截。看不到的三角形一片一片丟掉的話，一顆牙會剩下幾片尖尖的碎片，張開嘴像一排鋸齒。
// 模型裡牙齒和牙齦是同一片網格，交界上的三角形橫跨兩種材質；存檔時三個角會轉順序，網頁又照第一個角上色，交界就成了一片片尖角。所以交界上的三角形也要整片歸一邊：第一個角是牙齒的歸那顆牙，其餘歸牙齦。
// 有一點看得到就整顆留。of：每個頂點是第幾顆（0 不是牙齒）；mouth：嘴唇正中間。只看長著嘴唇的那一塊裡，離嘴巴七公分內、不到兩公分大的殼
struct Teeth { std::vector<u32> of; u32 n = 0; Vec3 mouth; bool any = false; };
static Teeth teethOf(const Surf& s) {
    Teeth z; if (!s.skinned || s.rigid >= 0) return z; const Mesh& M = s.mesh(); const size_t n = M.p.size(); std::vector<u8> skin(n); for (size_t v = 0; v < n; v++) skin[v] = s.kind(M.aux[v] & 255) == K_SKIN;
    const CastFace f = faceOf(M, skin, Vec3()); if (f.bone < 0 || f.up < 0) return z; z.any = true; z.mouth = (M.p[(size_t)f.up] + M.p[(size_t)f.low]) * 0.5f;
    const std::vector<u32> rep = weldIds(M.p); std::vector<u32> up(n); for (u32 v = 0; v < n; v++) up[v] = v; auto top = [&](u32 v) { v = rep[v]; while (up[v] != v) v = up[v] = up[up[v]]; return v; }; std::vector<u8> on(n, 0);
    for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; if (s.kind(M.aux[t[0]] & 255) != K_PLAIN || dist(M.p[t[0]], z.mouth) > 0.07f) continue; for (size_t e = 0; e < 3; e++) if ((M.aux[t[e]] & 255) == (M.aux[t[0]] & 255)) { on[t[e]] = 1; const u32 a = top(t[0]), b = top(t[e]); up[a] = b; } }
    std::map<u32, std::pair<u32, Box3>> no; for (u32 v = 0; v < n; v++) if (on[v]) no[top(v)].second.add(M.p[v]); for (auto& e : no) { const Vec3 h = e.second.second.hi - e.second.second.lo; if (mmax(h.x, mmax(h.y, h.z)) < 0.02f) e.second.first = ++z.n; } if (!z.n) return z;
    z.of.assign(n, 0); for (u32 v = 0; v < n; v++) if (on[v]) z.of[v] = no[top(v)].first; return z;
}

// 嘴裡的皮膚：濕的、又不是嘴唇，離嘴唇中間五公分內（和網頁認的方法一樣，見 cast.frag.glsl）
static bool wetIn(u32 x, Vec3 p, Vec3 mouth) { return x >> 24 > 127 && (x >> 16 & 255) < 102 && dist(p, mouth) < 0.05f; }
// 嘴張開的樣子（p：這一刻每個頂點在哪裡；fw：臉朝哪裡）從臉的前面看進去：看得到的牙齒、牙齦、舌頭要留，嘴唇內側照這時候看得到的減（閉著看不到，減得太粗，掀起來會垂下一片）。嘴唇往裡連著的那一層（口腔的內壁）是封閉的袋子，整個留著，就不必把嘴縫起來
static void lookIn(Surf& s, const CastFace& f, const std::vector<Vec3>& p, Vec3 fw, f32 wide) {
    const Mesh& M = s.mesh(); const size_t n = M.p.size(); const Vec3 rest = (M.p[(size_t)f.up] + M.p[(size_t)f.low]) * 0.5f, m = (p[(size_t)f.up] + p[(size_t)f.low]) * 0.5f, up = norm(p[(size_t)f.up] - p[(size_t)f.low]), rt = norm(cross(fw, up)); s.gape = true;
    std::vector<u8> in(n, 0); for (size_t v = 0; v < n; v++) { const u32 x = M.aux[v], k = s.kind(x & 255); in[v] = (k == K_SKIN && (dist(M.p[v], rest) < 0.035f || wetIn(x, M.p[v], rest))) || (k == K_PLAIN && dist(M.p[v], rest) < 0.06f); }
    std::vector<u32> I; for (size_t i = 0; i < M.idx.size(); i += 3) if (s.kind(M.aux[M.idx[i]] & 255) != K_HAIR && len2(p[M.idx[i]] - m) < sq(0.12f)) I.insert(I.end(), &M.idx[i], &M.idx[i] + 3);
    Bvh B; B.build(p, I); std::vector<f32> now(n, 0); for (u32 i = 0; i < 6000; i++) { const u32 h = hash3(i, 5, 41); auto r = [&](u32 k) { return 2 * hashf(hash32(h + k)) - 1; }; const f32 a = r(1) * 0.8f, b = r(2) * 0.6f; const Vec3 eye = m + norm(fw + rt * tanf(a) + up * tanf(b)) * 0.35f, to = m + rt * (r(3) * 0.028f) + up * (r(4) * (wide * 0.5f + 0.002f)); const Hit q = B.ray(eye, norm(to - eye), 0.5f); if (!q.ok()) continue; for (u32 e = 0; e < 3; e++) if (const u32 v = I[(size_t)B.order[q.tri] * 3 + e]; in[v]) now[v] = 0.2f; }
    for (int it = 0; it < 3; it++) { std::vector<f32> q = now; for (size_t i = 0; i < I.size(); i += 3) { const f32 x = mmax(now[I[i]], mmax(now[I[i + 1]], now[I[i + 2]])) * 0.9f; for (size_t e = 0; e < 3; e++) if (in[I[i + e]]) q[I[i + e]] = mmax(q[I[i + e]], x); } now.swap(q); }
    std::vector<u32> up2(n); for (u32 v = 0; v < n; v++) up2[v] = v; const std::vector<u32> rep = weldIds(M.p); auto top = [&](u32 v) { v = rep[v]; while (up2[v] != v) v = up2[v] = up2[up2[v]]; return v; }; for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; if (s.kind(M.aux[t[0]] & 255) == K_SKIN) for (int e = 1; e < 3; e++) { const u32 a = top(t[0]), b = top(t[e]); up2[a] = b; } }
    const u32 lip = top((u32)f.up); for (u32 v = 0; v < n; v++) { if (!in[v]) continue; if (s.kind(M.aux[v] & 255) == K_SKIN && wetIn(M.aux[v], M.p[v], rest) && top(v) == lip) now[v] = mmax(now[v], 0.02f); if (now[v] <= s.vis[v]) continue; s.imp[v] *= mclamp(now[v] * 6, 0.05f, 1.0f) / mclamp(s.vis[v] * 6, 0.05f, 1.0f); s.vis[v] = now[v]; }
}
// 嘴唇後面幾公釐，影子圖分不出來，張開嘴時直射的光會整個照進去，舌頭就像一片粉紅色擋在牙齒前面；影片裡它在影子裡，幾乎全黑。照離嘴唇多深把顏色收暗（對照影片定的）：
// 上排門牙剩六成，越裡面越暗；下排在下唇後面，再暗一半；舌頭、牙齦、口腔的內壁過了半公分只剩百分之幾。嘴唇內側（閉著時從外面看不到的，在靜止的樣子上打線量）跟著口腔暗，不然大片的三角形會從唇色一路暗過去，嘴裡一片暗紅
static void dimIn(Mesh& R, const std::vector<u8>& kind, Vec3 mouth, bool gape) {
    Bvh B; if (gape) { std::vector<u32> I; for (size_t i = 0; i < R.idx.size(); i += 3) if (kind[R.idx[i]] != K_HAIR && dist(R.p[R.idx[i]], mouth) < 0.09f) I.insert(I.end(), &R.idx[i], &R.idx[i] + 3); B.build(R.p, I); }
    for (size_t v = 0; v < R.p.size(); v++) {
        const u32 x = R.aux[v]; const Vec3 in = R.p[v] - mouth; const f32 d = len(in), z = in.z; const bool tooth = kind[v] == K_PLAIN && d < 0.06f, wet = kind[v] == K_SKIN && x >> 24 > 127 && (x >> 16 & 255) < 102 && d < 0.09f && in.y < 0.035f; f32 k = 1;      // 喉嚨口離嘴五、六公分；眼角也是濕的，但是在嘴上面四公分以外
        if (tooth) k = mlerp(0.6f, 0.08f, msmooth(0.007f, 0.026f, z)) * mlerp(1.0f, 0.45f, msmooth(-0.0015f, -0.0035f, in.y));
        else if (wet) k = mlerp(0.4f, 0.05f, msmooth(0.0005f, 0.005f, z)) * mlerp(1.0f, 0.4f, msmooth(0.014f, 0.030f, z));
        else if (gape && kind[v] == K_SKIN && (x >> 16 & 255) >= 102 && d < 0.035f) { int out = 0; for (u32 e = 0; e < 32; e++) { const u32 h = hash3((u32)v, e, 57); const f32 c = 1 - 2 * hashf(h), r = sqrtf(mmax(0.0f, 1 - c * c)), a = hashf(hash32(h + 1)) * TAU; out += !B.ray(R.p[v] + R.n[v] * 0.0006f, norm(Vec3(r * cosf(a), c, r * sinf(a)) * 0.9f + Vec3(0, 0, -1)), 0.1f).ok(); } k = mlerp(0.1f, 1.0f, msmooth(0.0f, 0.2f, (f32)out / 32)); }
        if (k >= 1) continue; u32 c = R.c[v] & 0xff000000u; for (int e = 0; e < 3; e++) c |= (u32)(linToSrgb(srgbToLin((f32)(R.c[v] >> (e * 8) & 255) / 255) * k) * 255 + 0.5f) << (e * 8); R.c[v] = c;
    }
}
typedef std::function<void(Surf&, Vec3*, Vec3*)> PutFn;                       // 這一塊現在的每個頂點在哪裡（、法線）
struct Rig { Renderer R; Stage St; RenderOpt ro; };                           // 追光用的：和影片同一個算圖器、同一套路徑追蹤
struct Near { std::vector<u32> at, to; };                                     // 每個頂點隔壁有誰
Near nearOf(const std::vector<u32>& I, size_t n) {
    Near q; q.at.assign(n + 1, 0); std::vector<std::vector<u32>> a(n); for (size_t i = 0; i < I.size(); i += 3) for (int e = 0; e < 3; e++) for (int f = 1; f < 3; f++) a[I[i + (size_t)e]].push_back(I[i + (size_t)((e + f) % 3)]);
    for (size_t v = 0; v < n; v++) { auto& l = a[v]; std::sort(l.begin(), l.end()); l.erase(std::unique(l.begin(), l.end()), l.end()); q.to.insert(q.to.end(), l.begin(), l.end()); q.at[v + 1] = (u32)q.to.size(); } return q;
}
template <class T> void fillIn(const Near& q, std::vector<T>& x, std::vector<u8>& in, int most) {      // 沒有值的，拿隔壁有值的平均往裡面填
    std::vector<u32> todo; for (u32 v = 0; v < (u32)x.size(); v++) if (!in[v]) todo.push_back(v);
    for (int it = 0; it < most && !todo.empty(); it++) { std::vector<std::pair<u32, T>> got; std::vector<u32> rest; for (u32 v : todo) { T s = T(); f32 k = 0; for (u32 e = q.at[v]; e < q.at[v + 1]; e++) if (in[q.to[e]]) s = s + x[q.to[e]], k++; if (k > 0) got.push_back({v, s / k}); else rest.push_back(v); } if (got.empty()) break; for (auto& e : got) { x[e.first] = e.second; in[e.first] = 1; } todo.swap(rest); }
}
f32 bare(const BakeLight& b) { return msmooth(0.01f, 0.07f, b.open); }         // 0：被別層蓋住（袖口裡的手腕、領口底下），光線都跑不出八公分；1：露在外面

// 減面之前先看光在哪裡變化（鼻翼、眼窩、衣褶、下巴的影子）：那裡要留住頂點，不然光只能在很大的三角形裡內插
void lightFirst(std::vector<Surf>& S, const std::vector<f32>& ts, Rig& G, const PutFn& put) {
    // 十個人有七百多萬個頂點：一次量五十萬個就好，全部一起送要多兩 GB。每個姿勢都看不到的（衣服裡層、鞋子裡面）不量，那裡的光抄旁邊的
    const size_t MOST = 1 << 19; std::vector<size_t> at; size_t NP = 0; for (auto& s : S) { at.push_back(NP); NP += s.mesh().p.size(); } std::vector<BakePoint> pt; std::vector<size_t> of; std::vector<BakeLight> B; std::vector<f32> sum(NP, 0), wt(NP, 0); std::vector<Vec3> p, n; u32 salt = 1;
    for (size_t k = 0; k < ts.size(); k += 2) {
        size_t from = 0; auto go = [&] { if (pt.empty()) return; G.R.bake(pt, 48, B, G.ro, from); parallelFor((pt.size() + 4095) / 4096, [&](size_t bl) { for (size_t v = bl * 4096; v < mmin(pt.size(), bl * 4096 + 4096); v++) { const f32 w = bare(B[v]); sum[of[v]] += w * mmax(0.0f, luma(B[v].c[0])); wt[of[v]] += w; } }, 1); from += pt.size(); pt.clear(); of.clear(); };
        G.St.frame(ts[k]); for (size_t i = 0; i < S.size(); i++) { const size_t m = S[i].mesh().p.size(); p.resize(m); n.resize(m); put(S[i], p.data(), n.data()); for (size_t v = 0; v < m; v++) { if (S[i].vis[v] <= 0) continue; BakePoint b; b.p = p[v]; b.mode = salt << 8; b.n = n[v]; b.r = bakeRoams(S[i].kind(S[i].mesh().aux[v] & 255)) ? 0.003f : 0; pt.push_back(b); of.push_back(at[i] + v); if (pt.size() == MOST) go(); } } go(); salt++;
    }
    parallelFor(S.size(), [&](size_t i) {
        Surf& s = S[i]; const Mesh& M = s.mesh(); const size_t m = M.p.size(); const Near q = nearOf(M.idx, m); s.lit.assign(m, 0.2f); std::vector<u8> in(m, 0); for (size_t v = 0; v < m; v++) if (wt[at[i] + v] > 0.2f) { s.lit[v] = sum[at[i] + v] / wt[at[i] + v]; in[v] = 1; } fillIn(q, s.lit, in, 40);
        for (int it = 0; it < 5; it++) { std::vector<f32> x = s.lit; for (size_t v = 0; v < m; v++) { f32 t = 0; const u32 a = q.at[v], b = q.at[v + 1]; for (u32 e = a; e < b; e++) t += s.lit[q.to[e]]; if (b > a) x[v] = 0.4f * s.lit[v] + 0.6f * t / (f32)(b - a); } s.lit.swap(x); } for (f32& x : s.lit) x = sqrtf(x);      // 雜點抹掉，不然到處都是「變化」
    }, 1);
}

// 身上的光：每隔幾格把人物擺好，從每個頂點負責的範圍往外追光（自己、同伴、地上的影子都算進去），再收成少數幾條曲線
// 這一刻哪些頂點被別塊布蓋著：從頂點往外看 far 公尺，碰到的是別塊（自己的皺褶不算）
struct Sheet { const Vec3* p; size_t n; const std::vector<u32>* idx; };
void covered(const std::vector<Sheet>& S, f32 far, const std::function<void(size_t, size_t)>& hit) {
    std::vector<Vec3> P; std::vector<u32> I, of; for (size_t k = 0; k < S.size(); k++) { const u32 b = (u32)P.size(); P.insert(P.end(), S[k].p, S[k].p + S[k].n); for (u32 v : *S[k].idx) I.push_back(b + v); of.insert(of.end(), S[k].idx->size() / 3, (u32)k); } if (I.empty()) return; Bvh B; B.build(P, I);
    size_t b = 0; for (size_t k = 0; k < S.size(); k++) { const size_t n = S[k].n; std::vector<Vec3> N(n); for (size_t q = 0; q < S[k].idx->size(); q += 3) { const u32* t = &(*S[k].idx)[q]; const Vec3 g = cross(P[b + t[1]] - P[b + t[0]], P[b + t[2]] - P[b + t[0]]); for (int e = 0; e < 3; e++) N[t[e]] += g; }
        parallelFor((n + 255) / 256, [&](size_t bl) { for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) { const Vec3 d = norm(N[v]); f32 t0 = 0.002f; for (int go = 0; go < 4 && t0 < far; go++) { const Hit h = B.ray(P[b + v] + d * t0, d, far - t0); if (!h.ok()) break; if (of[B.order[h.tri]] != (u32)k) { hit(k, v); break; } t0 += h.t + 0.002f; } } }, 1); b += n; }
}
// 布的正面一律朝外。從身體的軸線看出去，這塊布佔了多少立體角：圍一整圈的裙子接近滿的，韁繩、旗子接近零；是負的就代表正面朝著身體（綁在腰上的腰帶），翻過來
// wraps：1 圍在身上的、2 圍成一圈的裙子（從上面看是一整圈；披肩只有半圈多，被風吹開時正面朝哪裡都有）。瀏覽器靠這些知道看著的是外側、內側還是翻出來的一摺（cast.vert.glsl）
void faceOut(std::vector<Surf>& S, const std::vector<Xf>& root, size_t NF, bool say) {
    const size_t T = 9; for (auto& s : S) {
        const size_t n = s.m.p.size(); if (!s.cloth || !n || s.path.empty()) continue; f64 w = 0, vol = 0;
        for (size_t i = 0; i < T; i++) {
            const size_t f = i * (NF - 1) / (T - 1); const Vec3* P = &s.path[f * n]; Vec3 m, c; for (size_t v = 0; v < n; v++) m += P[v] / (f32)n; f32 k = 0;
            for (auto& b : S) if (b.actor == s.actor && !b.cloth && b.rigid < 0) for (size_t v = 0, bn = b.m.p.size(); v < bn; v++) { const Vec3 q = b.path[f * bn + v]; const f32 e = expf(-sq((q.y - m.y) / 0.12f)) + 1e-6f; c += q * e; k += e; }      // 身體在這個高度的中心
            c = k > 0 ? c / k : m; for (size_t t = 0; t < s.m.idx.size(); t += 3) { const Vec3 a = P[s.m.idx[t]] - c, b = P[s.m.idx[t + 1]] - c, d = P[s.m.idx[t + 2]] - c; const f32 la = len(a), lb = len(b), ld = len(d), v6 = dot(a, cross(b, d)); vol += v6; w += 2 * atan2f(v6, la * lb * ld + dot(a, b) * ld + dot(b, d) * la + dot(d, a) * lb) / (4 * PI) / (f64)T; }
        }
        const bool in = (fabs(w) > 0.02 ? w : vol) < 0; s.wraps = fabs(w) > 0.10; int got = 0; const size_t K = mmin(NF, (size_t)32), na = root.size() / NF; if (s.wraps) for (size_t i = 0; i < K; i++) {      // 分四段高度、二十四個方向，看每一格有沒有布
            const size_t f = (2 * i + 1) * NF / (2 * K); const Vec3* P = &s.path[f * n]; const Vec3 o = root[f * na + (size_t)s.actor].p; f32 lo = P[0].y, hi = lo; for (size_t v = 0; v < n; v++) lo = mmin(lo, P[v].y), hi = mmax(hi, P[v].y); bool on[4][24] = {}; for (size_t v = 0; v < n; v++) on[mmin(3, (int)((P[v].y - lo) / mmax(hi - lo, 1e-4f) * 4))][mmin(23, (int)((atan2f(P[v].x - o.x, P[v].z - o.z) / TAU + 0.5f) * 24))] = true; for (auto& r : on) for (bool b : r) got += b; }
        const f32 round = (f32)got / (f32)(K * 96); if (s.wraps && round > 0.85f) s.wraps = 2; if (in) { for (size_t t = 0; t < s.m.idx.size(); t += 3) std::swap(s.m.idx[t + 1], s.m.idx[t + 2]); s.flip.assign(n, 1); }
        if (say) printf("  布（第 %d 塊）：從身體看出去佔 %.0f%%%s%s\n", s.part, fabs(w) * 100, s.wraps ? strf("，圍%s（繞身體一圈蓋住 %.0f%%）", s.wraps > 1 ? "成一圈" : "在身上", round * 100).c_str() : "", in ? "，正面原本朝裡，翻過來" : "");
    }
}
// 長年被外面那一層蓋住的布（紅裙底下的襯裙）往身體那邊收一點：壓過的位置會差一兩公分，不收就會從外層穿出來（剩下的靠 cast.vert.glsl：越暗的面深度越往後退）
const f32 TUCK = 0.018f;
void tuckUnder(std::vector<Surf>& S, size_t actors, size_t NF, bool say) {
    const size_t T = 48; for (size_t a = 0; a < actors; a++) {
        std::vector<Surf*> c; for (auto& s : S) if (s.cloth && s.actor == (int)a && !s.path.empty()) c.push_back(&s); if (c.size() < 2) continue; std::vector<std::vector<f32>> cover; for (auto* s : c) cover.emplace_back(s->m.p.size(), 0.0f);
        for (size_t i = 0; i < T; i++) {
            const size_t f = i * (NF - 1) / (T - 1); std::vector<Sheet> z; for (auto* s : c) z.push_back({&s->path[f * s->m.p.size()], s->m.p.size(), &s->m.idx}); covered(z, 0.10f, [&](size_t k, size_t v) { cover[k][v] += 1.0f / (f32)T; });
        }
        for (size_t k = 0; k < c.size(); k++) {
            Surf& s = *c[k]; const size_t n = s.m.p.size(); std::vector<f32> d(n), e; size_t in = 0; for (size_t v = 0; v < n; v++) { d[v] = TUCK * msmooth(0.45f, 0.8f, cover[k][v]); in += d[v] > 0.01f; } if (!in) continue; const Near q = nearOf(s.m.idx, n); for (int it = 0; it < 3; it++) { e = d; for (size_t v = 0; v < n; v++) if (q.at[v + 1] > q.at[v]) { f32 x = 0; for (u32 i = q.at[v]; i < q.at[v + 1]; i++) x += e[q.to[i]]; d[v] = 0.5f * e[v] + 0.5f * x / (f32)(q.at[v + 1] - q.at[v]); } }
            parallelFor(NF, [&](size_t f) { Vec3* P = &s.path[f * n]; std::vector<Vec3> N(n), M(n); for (size_t i = 0; i < s.m.idx.size(); i += 3) { const u32* t = &s.m.idx[i]; const Vec3 g = cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]); for (int z = 0; z < 3; z++) N[t[z]] += g; } for (size_t v = 0; v < n; v++) { M[v] = N[v]; for (u32 i = q.at[v]; i < q.at[v + 1]; i++) M[v] += N[q.to[i]]; } for (size_t v = 0; v < n; v++) P[v] -= norm(M[v]) * d[v]; }, 4);
            if (say) printf("  收在裡面的布（第 %d 塊）：%zu 個頂點裡 %zu 個往裡收\n", s.part, n, in);
        }
    }
}

// 三個顏色擠成 32 個位元（各 9 位、共用一個指數）：每個頂點八個地方、前後五個時刻都要留著，用浮點數太佔記憶體
u32 pack9(Vec3 c) { const f32 m = mmin(mmax(c.x, mmax(c.y, c.z)), 65408.0f); if (!(m > 1e-5f)) return 0; int e; frexpf(m, &e); e = mmax(e, -15); f32 k = ldexpf(1, 9 - e); if (floorf(m * k + 0.5f) >= 512) k *= 0.5f, e++; auto q = [&](f32 x) { return (u32)mclamp(floorf(x * k + 0.5f), 0.0f, 511.0f); }; return q(c.x) | q(c.y) << 9 | q(c.z) << 18 | (u32)(e + 15) << 27; }
Vec3 unpack9(u32 v) { return Vec3((f32)(v & 511), (f32)(v >> 9 & 511), (f32)(v >> 18 & 511)) * ldexpf(1, (int)(v >> 27) - 24); }

// 每一條曲線在鄰近的頂點上應該差不多。d 是「兩半量測彼此差多少的一半」：c 的變化比 d 大的，是真的變化，留著；差不多的，就只是雜訊，拿隔壁的平均。一次看一種寬度（隔壁一圈、兩圈、四圈），粗的一層一層往下
void calmGlow(const Near& q, std::vector<f32>& c, std::vector<f32>& d) {
    const size_t n = c.size(); std::vector<f32> out(n, 0), b, e, s(n), w(n), t(n); auto ring = [&](std::vector<f32>& x) { for (size_t v = 0; v < n; v++) { const u32 a = q.at[v], z = q.at[v + 1]; f32 k = x[v]; for (u32 i = a; i < z; i++) k += x[q.to[i]]; t[v] = k / (f32)(z - a + 1); } x.swap(t); };
    for (int wide : {1, 2, 4}) {
        b = c; e = d; for (int i = 0; i < wide; i++) ring(b), ring(e); for (size_t v = 0; v < n; v++) { s[v] = sq(c[v] - b[v]); w[v] = sq(d[v] - e[v]); } for (int i = 0; i < 2; i++) ring(s), ring(w);
        for (size_t v = 0; v < n; v++) out[v] += (c[v] - b[v]) * mmax(0.0f, 1 - w[v] / mmax(s[v], 1e-20f)); c.swap(b); d.swap(e);
    }
    for (size_t v = 0; v < n; v++) c[v] += out[v];
}

bool bakeGlow(Film& F, LiveCast& C, Rig& G0, const std::vector<Surf*>& part, const std::vector<const Tress*>& tress, const PutFn& put, const CastBake& o) {
    const f64 t0 = nowSec(), ms0 = G0.R.stats.msBake / 1e3; const int N = C.frames; C.glowEvery = mmax(1, o.glowEvery); const int NT = C.glowCount(); const size_t W = (size_t)NT * 3;
    // of：要量的點（眉毛、睫毛抄皮膚的，不量）；每一段（一塊的一面、一叢頭髮）在 of 裡從 from 到 to
    struct Seg { size_t at, n, part; int side; const Tress* h; size_t from = 0, to = 0; }; std::vector<Seg> sg; size_t NP = 0; for (size_t k = 0; k < C.parts.size(); k++) { const CastPart& p = C.parts[k]; for (int sd = 0; sd < (p.cloth ? 2 : 1); sd++) { sg.push_back({NP, p.mesh.p.size(), k, sd, nullptr}); NP += p.mesh.p.size(); } } for (auto* h : tress) { sg.push_back({NP, h->n, 0, 0, h}); NP += h->n; }
    if (!NP) return true;
    std::vector<u32> of; for (auto& g : sg) { g.from = of.size(); for (size_t v = 0; v < g.n; v++) if (g.h || !C.parts[g.part].isThin(C.parts[g.part].mesh.aux[v])) of.push_back((u32)(g.at + v)); g.to = of.size(); }
    // 每一刻在頂點負責的那一小片裡，八個地方各追幾條：同一片裡亮度差很多，全部的光線都從同一個地方出發的話，再多條也只知道那一點
    const size_t NO = of.size(), J = (size_t)JIT, WIN = 5; const int RAY = mmax(1, (o.glowRays + JIT - 1) / JIT), RAYH = RAY * 2; struct Cell { u32 e = 0, e0 = 0; u16 n = 0, open = 0; };      // 收到的光、光點說的（都是幾條的平均）；幾條有效、幾條跑得出八公分（頭髮：幾條一開始就埋在東西裡）
    std::vector<Cell> cell(NO * J * WIN); std::vector<u8> seen(NO * WIN); std::vector<f32> L(NP * W); std::vector<BakePoint> go(NO * J); std::vector<Vec3> tmp, tn, hp; std::vector<HairRootGpu> hr; f64 gpu = 0, hid = 0, tp = 0, te = 0;      // seen：那一刻算不算數（被蓋住的不算）
    size_t hair = NO; for (auto& g : sg) if (g.h) { hair = g.from; break; }      // 頭髮都排在最後面。髮絲只有一點，沒有「那一片」可以平均，光線加倍
    std::vector<Near> nb; std::vector<std::vector<f32>> edge; for (auto& p : C.parts) { nb.push_back(nearOf(p.mesh.idx, p.mesh.p.size())); const Near& q = nb.back(); std::vector<f32> e(p.mesh.p.size(), 0); for (size_t v = 0; v < e.size(); v++) { for (u32 i = q.at[v]; i < q.at[v + 1]; i++) e[v] += dist(p.mesh.p[v], p.mesh.p[q.to[i]]); e[v] /= mmax(1.0f, (f32)(q.at[v + 1] - q.at[v])); } edge.push_back(std::move(e)); }
    // 露出幾成＝量到的 ÷ 沒有人擋的。表面拿前後三次一起平均（頭髮前後五次；被蓋住的那幾次不算），再開根號：先開根號再平均會偏暗。
    // 八個位置分成兩半，各算一份：兩份差多少，就是這個點的雜訊有多大（half 記一半的差，calmGlow 要用）
    // 一邊量一邊收：第 j 次要用到前後各兩次，所以手上只留五次（cell、seen 輪流用），不必等全部量完
    std::vector<i16> half(NP * W); std::vector<Near> lock; auto even = [&](size_t j) {
        std::vector<Vec3> X[3]; for (auto& x : X) x.assign(NP, Vec3()); std::vector<u8> in(NP, 0); const f64 e0 = nowSec();
        for (auto& g : sg) { static const int TS[5] = {0, 1, 3, 1, 0}, TH[5] = {1, 4, 6, 4, 1}; const int *T = g.h ? TH : TS, R = g.h ? RAYH : RAY; const f32 need = 0.6f * (f32)J * (g.h ? 16.0f : 5.0f) / 9; parallelFor((g.to - g.from + 1023) / 1024, [&](size_t bl) { for (size_t i = g.from + bl * 1024; i < mmin(g.to, g.from + bl * 1024 + 1024); i++) {
            Vec3 A[2], D[2]; f32 sw[2] = {0, 0}; for (size_t q = 0; q < J; q++) {
                Vec3 a, d; f32 n = 0, op = 0, m = 0, h = 0; for (int e = -2; e <= 2; e++) { const i64 s = (i64)j + e; if (!T[e + 2] || s < 0 || s >= NT) continue; const size_t r = ((size_t)s % WIN) * NO + i; if (!seen[r]) continue; const Cell& c = cell[r * J + q]; const f32 z = (f32)seen[r] / 255, k = (f32)T[e + 2] * z, y = k * (f32)c.n / (f32)R; op += z * c.open; n += z * (f32)(g.h ? R : c.n); a += unpack9(c.e) * k; d += unpack9(c.e0) * y; h += y; m += k; }
                if (h <= 0) continue; const f32 w = (g.h ? 1 - msmooth(0.3f, 0.6f, op / n) : msmooth(0.01f, 0.07f, op / n)) * m; A[q & 1] += a * (w / h); D[q & 1] += d * (w / h); sw[q & 1] += w; }
            if (sw[0] + sw[1] <= need) continue; const u32 p = of[i]; in[p] = 1; auto part = [&](Vec3 a, Vec3 d) { const f32 lo = 0.05f * luma(d) + 1e-5f; Vec3 r; for (int c = 0; c < 3; c++) r[c] = mmin(a[c] / mmax(d[c], lo), 3.0f); return r; };
            X[0][p] = part(A[0] + A[1], D[0] + D[1]); for (int k = 0; k < 2; k++) X[k + 1][p] = sw[0] > 0 && sw[1] > 0 ? part(A[k], D[k]) : X[0][p]; } }, 1); }
        parallelFor(sg.size() * 3, [&](size_t i) {
            const Seg& g = sg[i / 3]; std::vector<Vec3>& Y = X[i % 3]; std::vector<Vec3> x(Y.begin() + (std::ptrdiff_t)g.at, Y.begin() + (std::ptrdiff_t)(g.at + g.n)); std::vector<u8> ok(in.begin() + (std::ptrdiff_t)g.at, in.begin() + (std::ptrdiff_t)(g.at + g.n));
            if (g.h) { const u32 P = g.h->d->pts; for (size_t v = g.n; v-- > 0;) if (!ok[v] && v % P + 1 < P) x[v] = x[v + 1], ok[v] = 1; }      // 髮根埋在頭皮裡：抄下一點的
            else {      // 往隔壁抹：布抹掉大約一道皺褶的寬度（皺褶的明暗由當下的法線和谷的深淺決定，這裡只留身體、手臂、別層布擋掉的），身體只在三角形很小的地方抹掉雜點
                const Near& q = nb[g.part]; const std::vector<f32>& ed = edge[g.part]; const bool cloth = C.parts[g.part].cloth; fillIn(q, x, ok, 60); std::vector<Vec3> y; for (int it = 0; it < (cloth ? o.glowBlur : 1); it++) { y = x; for (size_t v = 0; v < g.n; v++) { const u32 a = q.at[v], b = q.at[v + 1]; if (b == a) continue; Vec3 s; for (u32 e = a; e < b; e++) s += x[q.to[e]]; const f32 k = cloth ? 0.6f : 0.6f * (1 - msmooth(0.006f, 0.02f, ed[v])); y[v] = lerp(x[v], s / (f32)(b - a), k); } x.swap(y); }
            }
            for (Vec3& v : x) for (int c = 0; c < 3; c++) v[c] = sqrtf(mmax(0.0f, v[c])); std::copy(x.begin(), x.end(), Y.begin() + (std::ptrdiff_t)g.at);
        }, 1);
        for (int c = 0; c < 3; c++) { f32* A = &L[(j * 3 + (size_t)c) * NP]; i16* B = &half[(j * 3 + (size_t)c) * NP]; for (size_t v = 0; v < NP; v++) { A[v] = X[0][v][c]; B[v] = (i16)floorf((X[1][v][c] - X[2][v][c]) * 0.5f * 32768 / 2 + 0.5f); } } te += nowSec() - e0;
    };
    for (int j = 0; j < NT; j++) {
        const f64 p0 = nowSec(); const int f = mmin(j * C.glowEvery, N - 1); const f32 t = mmin((f32)f / F.fps, F.duration); G0.St.frame(t); size_t last = ~(size_t)0; const size_t now = ((size_t)j % WIN) * NO; const u32 salt = (u32)j << 8;      // salt：第幾刻。同一個頂點每一刻接著同一串亂數往下用
        for (auto& g : sg) {
            Surf* s = g.h ? nullptr : part[g.part];
            if (g.h) { hp.resize(g.n); hr.resize(g.h->d->guides); F.actors[(size_t)g.h->actor]->writeGuides(g.h->part, {hp.data(), hr.data()}); }
            else if (last != g.part) { tmp.resize(s->mesh().p.size()); tn.resize(tmp.size()); put(*s, tmp.data(), tn.data()); last = g.part; }
            if (g.h && !j) {      // 頭髮的鄰居：同一根的上下兩點，和最近八根引導髮的同一點
                const u32 P = g.h->d->pts, GN = (u32)(g.n / P); std::vector<u32> by(GN); std::vector<std::vector<u32>> to(g.n); std::vector<std::pair<f32, u32>> c(GN); for (u32 a = 0; a < GN; a++) { for (u32 b = 0; b < GN; b++) c[b] = {len2(hp[a * P + 1] - hp[b * P + 1]), b}; const size_t k = mmin<size_t>(9, GN); std::partial_sort(c.begin(), c.begin() + (std::ptrdiff_t)k, c.end()); for (size_t e = 1; e < k; e++) for (u32 v = 0; v < P; v++) to[a * P + v].push_back(c[e].second * P + v); for (u32 v = 0; v < P; v++) { if (v) to[a * P + v].push_back(a * P + v - 1); if (v + 1 < P) to[a * P + v].push_back(a * P + v + 1); } }
                Near z; z.at.push_back(0); for (auto& t : to) { z.to.insert(z.to.end(), t.begin(), t.end()); z.at.push_back((u32)z.to.size()); } lock.push_back(std::move(z)); }
            parallelFor((g.to - g.from + 255) / 256, [&](size_t bl) { for (size_t i = g.from + bl * 256; i < mmin(g.to, g.from + bl * 256 + 256); i++) {
                const size_t v = of[i] - g.at; const f32 way = !g.h && (g.side != 0) != (!s->flip.empty() && s->flip[v]) ? -1.0f : 1.0f; Vec3 l[4];
                for (size_t q = 0; q < J; q++) {
                    BakePoint& b = go[i * J + q]; Cell& c = cell[(now + i) * J + q]; b.mode = salt | (g.h ? 1u : 0u);
                    if (g.h) { b.p = hp[v]; b.n = Vec3(0, 1, 0); b.r = 0.002f; }
                    else { const Src& r = s->jit[v * J + q]; b.p = tmp[r.v[0]] * r.w[0] + tmp[r.v[1]] * r.w[1] + tmp[r.v[2]] * r.w[2]; b.n = norm(tn[r.v[0]] * r.w[0] + tn[r.v[1]] * r.w[1] + tn[r.v[2]] * r.w[2]) * way; b.r = bakeRoams(s->kind(s->mesh().aux[r.v[0]] & 255)) ? 0.003f : 0; }
                    if (!q || !g.h) o.probe->sample(b.p, l); c.e0 = pack9(vmax(g.h ? l[0] : liveIrr(l, b.n), Vec3(0)));      // 著色器會拿來乘的：附近的光點說這個方向該有多亮
                } } }, 1);
        }
        const f64 g0 = nowSec(); tp += g0 - p0; const size_t MOST = (size_t)1 << 16;      // 一次送六萬五千個頂點（各八個地方）：十個人的場景全部一起送，顯示卡要多兩百多 MB
        for (size_t a = 0, n1 = 0; a < NO; a += n1) {
            const bool h = a >= hair; const int R = h ? RAYH : RAY; n1 = mmin(MOST, (h ? NO : hair) - a); const f64 g1 = nowSec(); const Vec4* B = G0.R.bakeSum(&go[a * J], n1 * J, R, G0.ro, a * J, 3); gpu += nowSec() - g1;
            parallelFor((n1 + 1023) / 1024, [&](size_t bl) { for (size_t i = bl * 1024; i < mmin(n1, bl * 1024 + 1024); i++) {
                f32 n = 0, op = 0; for (size_t q = 0; q < J; q++) { const Vec4* b = B + (i * J + q) * 5; Cell& c = cell[(now + a + i) * J + q]; c.e = pack9(vmax(Vec3(b[0].x, b[0].y, b[0].z) / (f32)R, Vec3(0))); c.n = (u16)(b[1].w + 0.5f); c.open = (u16)((h ? b[0].w : b[3].w) + 0.5f); n += (f32)(h ? R : c.n); op += c.open; }
                const f32 z = n <= 0 ? 0 : h ? 1 - msmooth(0.3f, 0.6f, op / n) : msmooth(0.01f, 0.07f, op / n); seen[now + a + i] = (u8)(z * 255 + 0.5f); } }, 1);
        }
        // 被別塊布蓋住的正面這一刻不算（之後拿旁邊露出來的地方填）：不然那裡存的是一片黑，偶爾露出來一小塊就很刺眼
        { CastFrame fr; C.eval(t, fr); std::vector<Sheet> sh; std::vector<const Seg*> to; size_t mv = 0; for (size_t k = 0; k < C.parts.size(); k++) { const CastPart& p = C.parts[k]; if (p.cloth && p.moving == p.mesh.p.size()) { sh.push_back({&fr.p[mv], p.moving, &p.mesh.idx}); for (auto& g : sg) if (!g.h && g.part == k && !g.side) to.push_back(&g); } mv += p.moving; } covered(sh, 0.06f, [&](size_t k, size_t v) { const auto a = of.begin() + (std::ptrdiff_t)to[k]->from, b = of.begin() + (std::ptrdiff_t)to[k]->to, i = std::lower_bound(a, b, (u32)(to[k]->at + v)); if (i != b && *i == to[k]->at + v) seen[now + (size_t)(i - of.begin())] = 0; }); }
        for (size_t i = 0; i < NO; i++) hid += seen[now + i] < 128;
        if (j >= 2) even((size_t)j - 2);
    }
    for (int j = mmax(0, NT - 2); j < NT; j++) even((size_t)j);
    cell = std::vector<Cell>(); seen = std::vector<u8>(); go = std::vector<BakePoint>();
    // 主成分：每個點照「多大、多近」算份量，眉毛那一大堆小點才不會把曲線都搶走
    std::vector<f32> pw(NP, 0); f64 PW = 0; for (auto& g : sg) { if (g.h) { for (size_t v = 0; v < g.n; v++) pw[g.at + v] = 5e-5f * o.body * 3; continue; } const CastPart& p = C.parts[g.part]; const Surf& s = *part[g.part]; const auto& I = p.mesh.idx; for (size_t i = 0; i < I.size(); i += 3) { const f32 a = len(cross(p.mesh.p[I[i + 1]] - p.mesh.p[I[i]], p.mesh.p[I[i + 2]] - p.mesh.p[I[i]])) / 6; for (int e = 0; e < 3; e++) pw[g.at + I[i + (size_t)e]] += a; } for (size_t v = 0; v < g.n; v++) pw[g.at + v] = p.isThin(p.mesh.aux[v]) ? 1e-14f : (pw[g.at + v] + 1e-8f) * (s.imp[s.src[v].v[0]] + 0.05f) * (g.side ? 0.4f : 1.0f); }
    for (f32& x : pw) { PW += x; x = sqrtf(x); } for (size_t a = 0; a < W; a++) { f32* x = &L[a * NP]; for (size_t p = 0; p < NP; p++) x[p] *= pw[p]; }
    const f64 t1 = nowSec(); std::vector<f64> K(W * W), ev; parallelFor(W, [&](size_t a) { const f32* x = &L[a * NP]; for (size_t b = 0; b <= a; b++) { const f32* y = &L[b * NP]; f64 q = 0; for (size_t p = 0; p < NP;) { const size_t e = mmin(NP, p + 4096); f32 z[8] = {}; for (; p + 8 <= e; p += 8) for (int i = 0; i < 8; i++) z[i] += x[p + (size_t)i] * y[p + (size_t)i]; for (; p < e; p++) z[0] += x[p] * y[p]; for (f32 i : z) q += i; } K[a * W + b] = q; } }, 1);
    f64 tot = 0; for (size_t a = 0; a < W; a++) { tot += K[a * W + a]; for (size_t b = 0; b < a; b++) K[b * W + a] = K[a * W + b]; } symEig((int)W, K, ev); std::vector<int> by(W); for (size_t i = 0; i < W; i++) by[i] = (int)i; std::sort(by.begin(), by.end(), [&](int a, int b) { return ev[(size_t)a] > ev[(size_t)b]; });
    // 幾條曲線：剩下的誤差壓到 0.02（開根號後的；大約 5% 的亮度）就夠了，幾秒的小場景十條左右；一直在走、明暗跟著步伐跳的長場景用到上限
    u32 G = 0; { const u32 most = (u32)mmin((size_t)o.glows, mmin(W, (size_t)CAST_GLOWS)); f64 l = tot; while (G < most) { l -= ev[(size_t)by[G]]; G++; if (G >= 8 && l < sq(0.02) * PW * (f64)W) break; } } C.glows = G; C.glowCurve.assign((size_t)G * 3, Track()); std::vector<i16> Z(NP * G); std::string how;
    { f64 l = tot; for (int k = 0; k < 32 && k < (int)W; k++) { l -= ev[(size_t)by[(size_t)k]]; if (k == 0 || k == 3 || k == 7 || k == 11 || k == 15 || k == 23 || k == 31) how += strf(" %d 條 %.4f", k + 1, sqrt(mmax(0.0, l) / (PW * (f64)W))); } }
    for (u32 k = 0; k < G; k++) {
        const size_t e = (size_t)by[k]; std::vector<f32> c(W); f64 s = 0; for (size_t a = 0; a < W; a++) s += K[a * W + e]; for (size_t a = 0; a < W; a++) c[a] = (f32)(K[a * W + e] * sqrt((f64)W) * (s < 0 ? -1 : 1));
        std::vector<f32> z(NP, 0), zd(NP, 0); parallelFor((NP + 4095) / 4096, [&](size_t bl) { const size_t p0 = bl * 4096, p1 = mmin(NP, p0 + 4096); for (size_t a = 0; a < W; a++) { const f32 q = c[a] / (f32)W; const f32* x = &L[a * NP]; const i16* y = &half[a * NP]; for (size_t p = p0; p < p1; p++) z[p] += q * x[p], zd[p] += q * (f32)y[p] / 16384; } }, 1);
        parallelFor(sg.size(), [&](size_t i) { const Seg& g = sg[i]; std::vector<f32> x(g.n), d(zd.begin() + (std::ptrdiff_t)g.at, zd.begin() + (std::ptrdiff_t)(g.at + g.n)); for (size_t v = 0; v < g.n; v++) x[v] = z[g.at + v] / pw[g.at + v]; size_t h = 0; for (size_t q = 0; q < i; q++) h += sg[q].h != nullptr; calmGlow(g.h ? lock[h] : nb[g.part], x, d); for (size_t v = 0; v < g.n; v++) z[g.at + v] = x[v] * pw[g.at + v]; }, 1);
        f64 r = 0; for (size_t p = 0; p < NP; p++) { r += sq((f64)z[p]); Z[p * G + k] = (i16)mclamp(floorf(z[p] / pw[p] / CAST_GLOW + 0.5f), -32000.0f, 32000.0f); } const f32 st = mclamp((f32)(0.004 / sqrt(r / PW + 1e-12)), 0.002f, 0.5f); for (int ch = 0; ch < 3; ch++) C.glowCurve[(size_t)k * 3 + (size_t)ch] = trackOf(&c[(size_t)ch], NT, 3, st);
    }
    for (auto& g : sg) { const i16* q = &Z[g.at * G]; if (g.h) { C.hairs[(size_t)(std::find(tress.begin(), tress.end(), g.h) - tress.begin())].glow.assign(q, q + g.n * G); } else { auto& x = C.parts[g.part].glow; x.insert(x.end(), q, q + g.n * G); } }
    C.solve(); if (o.verbose) { printf("  身上的光：%zu 個點（量 %zu 個）× %d 個時刻 × %d 條光線，追光 %.1f 秒（顯示卡 %.1f）、全部 %.1f 秒（擺姿勢 %.1f、收 %.1f、主成分 %.1f）；被蓋住的 %.0f%%；平均亮度開根號 %.3f，剩下的誤差：%s（用 %u 條）\n", NP, NO, NT, RAY * JIT, gpu, G0.R.stats.msBake / 1e3 - ms0, nowSec() - t0, tp, te, nowSec() - t1, hid * 100 / (f64)(NO * (size_t)NT), sqrt(tot / (PW * (f64)W)), how.c_str(), G); }
    return true;
}

// 身體產生器做的衣服、鞋子都是有厚度的封閉殼（外層＋內層），背面永遠看不到。減面後內外兩層會互相穿過，所以要知道哪些是殼，播放時不畫它們的背面。
// 有的殼（反摺的袖口、傘面）整個做反了，影片兩面都畫所以看不出來。封閉的東西不必猜：帶正負號的體積是負的就是反的
std::vector<u8> shellOf(const Mesh& M, std::vector<u8>& wrong) {
    const size_t n = M.p.size(); const std::vector<u32> rep = weldIds(M.p); std::vector<u32> up(n); for (size_t i = 0; i < n; i++) up[i] = (u32)i; auto top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; };
    for (size_t i = 0; i < M.idx.size(); i++) up[top(rep[M.idx[i]])] = top(rep[M.idx[i % 3 == 2 ? i - 2 : i + 1]]); std::vector<u8> rim(n, 0), open(256, 0), has(256, 0); for (u64 e : rimEdges(M.idx, rep)) rim[top((u32)e)] = 1;
    for (u32 i : M.idx) { const u32 k = M.aux[i] & 255; has[k] = 1; if (rim[top(rep[i])]) open[k] = 1; } for (size_t k = 0; k < 256; k++) open[k] = (u8)(has[k] + open[k]);
    std::vector<f64> vol(n, 0), same(n, 0); for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; const u32 r = top(rep[t[0]]); const Vec3 a = M.p[t[0]] - M.p[r], b = M.p[t[1]] - M.p[r], c = M.p[t[2]] - M.p[r]; vol[r] += dot(a, cross(b, c)); same[r] += dot(cross(b - a, c - a), M.n[t[0]] + M.n[t[1]] + M.n[t[2]]); }      // 存的法線可能和三角形繞的方向相反，兩個一起看
    wrong.assign(n, 0); for (size_t v = 0; v < n; v++) { const u32 r = top(rep[v]); wrong[v] = !rim[r] && open[M.aux[v] & 255] == 1 && (vol[r] < 0) != (same[r] < 0); } return open;
}
// 嘴巴、鼻孔裡面看不到，刪掉了；減面後唇縫只要歪一點，就會從縫裡看穿整個頭，看到後面的天空。把刪出來的小洞補平：從洞的一端開始，
// 兩邊輪流往前走，像拉鍊一樣用原本的頂點縫起來。ok：這個頂點旁邊的洞可以補（眼睛那兩圈不補：後面有眼球）。回傳補了幾個
size_t plug(std::vector<u32>& idx, const std::vector<Vec3>& P, const std::vector<u8>& ok, f32 most = 0.5f) {
    const std::vector<u32> rep = weldIds(P); const std::vector<u64> E = rimEdges(idx, rep); std::map<u32, std::vector<u32>> nx; size_t done = 0; const size_t n0 = idx.size();
    for (size_t i = 0; i < n0; i++) { const u32 a = rep[idx[i]], b = rep[idx[i % 3 == 2 ? i - 2 : i + 1]]; if (a != b && std::binary_search(E.begin(), E.end(), (u64)mmin(a, b) << 32 | mmax(a, b))) nx[b].push_back(a); }      // 洞的邊，方向和旁邊的三角形相反
    auto shut = [&](std::vector<u32> L) { const size_t n = L.size(); bool fine = n >= 3; f32 round = 0; Vec3 c; for (size_t k = 0; k < n; k++) { fine &= ok[L[k]] != 0; round += dist(P[L[k]], P[L[(k + 1) % n]]); c += P[L[k]] / (f32)n; } if (!fine || round > most) return; done++;
        size_t s = 0; for (size_t k = 1; k < n; k++) if (len2(P[L[k]] - c) > len2(P[L[s]] - c)) s = k; std::rotate(L.begin(), L.begin() + (long)s, L.end());      // 從離中間最遠的一端（嘴角）開始
        size_t i = 0, j = n - 1; while (j - i >= 2) { const bool a = len2(P[L[i + 1]] - P[L[j]]) <= len2(P[L[i]] - P[L[j - 1]]); idx.insert(idx.end(), {L[i], a ? L[i + 1] : L[j - 1], L[j]}); if (a) i++; else j--; } };
    for (auto& e : nx) while (!e.second.empty()) {      // 順著邊走，走回走過的點就是一個洞（好幾個洞可能碰在同一點，一個一個拆下來）
        std::vector<u32> L{e.first}; for (;;) { auto it = nx.find(L.back()); if (it == nx.end() || it->second.empty()) break; const u32 w = it->second.back(); it->second.pop_back(); const auto at = std::find(L.begin(), L.end(), w); if (at == L.end()) { L.push_back(w); continue; } shut(std::vector<u32>(at, L.end())); L.erase(at + 1, L.end()); }
    } return done;
}

// 衣服上有的片（袖口）裡外是反的：正面貼著手腕，看得到的是背面。布兩面的光都量，跟著骨頭走的只量正面，所以先翻過來。一片一片看哪一面看得到遠處（要看夠遠：靴子裡面是空的，只看幾公分會以為裡面比較空）
const size_t FIVE = 5;
void outward(std::vector<Surf>& S, bool say) {
    const size_t T = FIVE; std::vector<Bvh> B(T); parallelFor(T, [&](size_t i) { std::vector<Vec3> p; std::vector<u32> ix; for (auto& s : S) { const u32 b = (u32)p.size(); const size_t n = s.m.p.size(); p.insert(p.end(), &s.five[i * n], &s.five[i * n] + n); for (u32 v : s.m.idx) ix.push_back(b + v); } if (!ix.empty()) B[i].build(p, ix); }, 1);
    for (auto& s : S) {
        const size_t n = s.m.p.size(); if (!s.skinned || !n) continue; std::vector<u32> id(n); for (u32 v = 0; v < (u32)n; v++) id[v] = v; auto top = [&](u32 v) { while (id[v] != v) v = id[v] = id[id[v]]; return v; }; for (size_t i = 0; i < s.m.idx.size(); i += 3) for (size_t e = 1; e < 3; e++) id[top(s.m.idx[i])] = top(s.m.idx[i + e]);
        size_t bad = 0; for (size_t v = 0; v < n; v++) if (s.wrong[s.src[v].v[0]]) { if (s.flip.empty()) s.flip.assign(n, 0); s.flip[v] = 1; s.m.n[v] = -s.m.n[v]; bad++; } if (bad && say) printf("  裡外相反的殼（%s 第 %d 塊，%zu 個頂點）翻過來\n", s.rigid >= 0 ? "掛件" : "衣服", s.part, bad);
        std::map<u32, std::vector<u32>> C; for (u32 v = 0; v < (u32)n; v++) { const u32 k = s.kind(s.m.aux[v] & 255); if (s.shell[s.m.aux[v] & 255] != 1 && k != K_SKIN && k != K_COAT && k != K_EYE && k != K_HAIR) C[top(v)].push_back(v); }
        for (auto& c : C) {
            const auto& l = c.second; if (l.size() < 8) continue; f32 open[2] = {0, 0}; int all = 0; for (size_t i = 0; i < T; i++) { const Vec3* P = &s.five[i * n]; std::vector<Vec3> N(n); for (size_t q = 0; q < s.m.idx.size(); q += 3) { const u32* t = &s.m.idx[q]; if (top(t[0]) != c.first) continue; const Vec3 g = cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]); for (int e = 0; e < 3; e++) N[t[e]] += g; }
                for (size_t q = 0; q < l.size(); q += 1 + l.size() / 80) { const u32 v = l[q]; const Vec3 g = norm(N[v]); for (u32 e = 0; e < 6; e++) { const u32 h = hash3(v, e, (u32)i); const f32 z = 1 - 2 * hashf(h), r = sqrtf(mmax(0.0f, 1 - z * z)), a = hashf(hash32(h + 9)) * TAU; Vec3 d(r * cosf(a), r * sinf(a), z); if (dot(d, g) < 0) d = -d; d = norm(d + g * 0.5f); all++; for (int k = 0; k < 2; k++) if (const Vec3 w = k ? -d : d; !B[i].ray(P[v] + w * 0.0015f, w, 3.0f).ok()) open[k]++; } } }
            // 三角形繞的方向和存的法線不一定同邊：正反照存的法線算
            f64 same = 0; for (size_t q = 0; q < s.m.idx.size(); q += 3) { const u32* t = &s.m.idx[q]; if (top(t[0]) == c.first) same += dot(cross(s.p0[t[1]] - s.p0[t[0]], s.p0[t[2]] - s.p0[t[0]]), s.m.n[t[0]] + s.m.n[t[1]] + s.m.n[t[2]]); } if (same < 0) std::swap(open[0], open[1]);
            if (open[1] < open[0] * 2 + 0.1f * (f32)all) continue; if (s.flip.empty()) s.flip.assign(n, 0); for (u32 v : l) s.flip[v] = 1, s.m.n[v] = -s.m.n[v]; if (say) printf("  裡外相反的一片（%s 第 %d 塊，%zu 個頂點）翻過來：正面 %.0f%% 是空的、背面 %.0f%%\n", s.rigid >= 0 ? "掛件" : "衣服", s.part, l.size(), open[0] * 100 / (f32)all, open[1] * 100 / (f32)all);
        }
    }
}
// 把一塊布切成 k 個差不多大的小塊：用好幾個時刻的位置當距離（一起動的才算近），最遠點取樣，再把中心往重心移幾次
std::vector<std::vector<u32>> bandsOf(const Surf& s, size_t NF, const std::vector<f32>& w, size_t k) {
    const size_t n = s.m.p.size(), T = 20, D = T * 3; std::vector<std::vector<u32>> out; if (k <= 1) { out.push_back({}); for (u32 v = 0; v < (u32)n; v++) out[0].push_back(v); return out; }
    std::vector<f32> P(n * D); for (size_t t = 0; t < T; t++) { const size_t f = t * (NF - 1) / (T - 1); for (size_t v = 0; v < n; v++) for (size_t e = 0; e < 3; e++) P[v * D + t * 3 + e] = s.path[f * n + v][(int)e]; }
    auto d2 = [&](const f32* a, const f32* b) { f32 q = 0; for (size_t e = 0; e < D; e++) q += sq(a[e] - b[e]); return q; }; std::vector<f32> C(D, 0); for (size_t v = 0; v < n; v++) for (size_t e = 0; e < D; e++) C[e] += P[v * D + e] / (f32)n; std::vector<f32> d(n); for (size_t v = 0; v < n; v++) d[v] = d2(&P[v * D], C.data());
    C.clear(); for (size_t j = 0; j < k; j++) { const size_t b = (size_t)(std::max_element(d.begin(), d.end()) - d.begin()); C.insert(C.end(), &P[b * D], &P[b * D] + D); for (size_t v = 0; v < n; v++) { const f32 q = d2(&P[v * D], &P[b * D]); d[v] = j ? mmin(d[v], q) : q; } }
    std::vector<u32> L(n, 0); for (int it = 0; it < 12; it++) { parallelFor((n + 255) / 256, [&](size_t bl) { for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) { f32 m = 1e30f; for (u32 j = 0; j < (u32)k; j++) if (const f32 q = d2(&P[v * D], &C[j * D]); q < m) m = q, L[v] = j; } }, 1); if (it == 11) break; std::vector<f64> S(k * D, 0), W(k, 0); for (size_t v = 0; v < n; v++) { W[L[v]] += w[v]; for (size_t e = 0; e < D; e++) S[L[v] * D + e] += (f64)w[v] * P[v * D + e]; } for (size_t j = 0; j < k; j++) if (W[j] > 0) for (size_t e = 0; e < D; e++) C[j * D + e] = (f32)(S[j * D + e] / W[j]); }
    out.resize(k); for (u32 v = 0; v < (u32)n; v++) out[L[v]].push_back(v); out.erase(std::remove_if(out.begin(), out.end(), [](const std::vector<u32>& x) { return x.empty(); }), out.end()); return out;
}

// 封閉的殼，三角形一律繞成從外面看是逆時針，瀏覽器就照繞的方向決定哪一面是外面（材質的 flags 2）。減面以後三角形很大，彎得厲害的地方（坐著的膝蓋、夾著的手肘），
// 跟著骨頭轉的法線可以歪到九十度以上：照法線判斷，正面會被當成背面不畫，膝蓋上就是一塊黑三角形。連在一起的布本來就繞同一個方向，所以整片一起決定：和法線比，反的多就整片翻過來
void aim(std::vector<Surf>& S) {
    parallelFor(S.size(), [&](size_t i) {
        Surf& s = S[i]; Mesh& M = s.m; if (!s.skinned || M.idx.empty()) return; const std::vector<u32> rep = weldIds(M.p); std::vector<u32> up(M.p.size()); for (u32 v = 0; v < (u32)up.size(); v++) up[v] = v; auto top = [&](u32 v) { v = rep[v]; while (up[v] != v) v = up[v] = up[up[v]]; return v; };
        for (size_t t = 0; t < M.idx.size(); t += 3) for (size_t e = 1; e < 3; e++) { const u32 a = top(M.idx[t]), b = top(M.idx[t + e]); up[a] = b; } std::vector<f64> same(M.p.size(), 0); for (size_t t = 0; t < M.idx.size(); t += 3) { const u32* v = &M.idx[t]; same[top(v[0])] += dot(cross(M.p[v[1]] - M.p[v[0]], M.p[v[2]] - M.p[v[0]]), M.n[v[0]] + M.n[v[1]] + M.n[v[2]]); }
        for (size_t t = 0; t < M.idx.size(); t += 3) if (same[top(M.idx[t])] < 0) std::swap(M.idx[t + 1], M.idx[t + 2]);
    }, 1);
}

}  // namespace

bool bakeCast(Film& F, LiveCast& C, std::vector<Material>& mats, CastSteps& steps, const CastBake& o, std::string* err) {
    const f64 t0 = nowSec(); C = LiveCast(); C.fps = F.fps; const int N = C.frames = mmax(2, (int)ceilf(F.duration * F.fps - 1e-3f) + 1); const size_t NF = (size_t)N; auto timeOf = [&](int f) { return mmin((f32)f / F.fps, F.duration); };
    // 電影的鏡頭（沒有人物也要有）
    for (size_t s = 0; s < F.shots.size(); s++) { const Shot& h = F.shots[s]; CastShot q; q.name = h.name; q.from = h.from; q.to = h.to; q.first = (u32)C.cam.size(); const int f0 = (int)floorf(h.from * F.fps + 1e-3f), f1 = mmax(f0 + 1, (int)ceilf(h.to * F.fps - 1e-3f)); for (int f = f0; f <= f1; f++) { const Camera c = F.camera(mclamp((f32)f / F.fps, h.from, h.to - 1e-3f)); C.cam.push_back({c.pos, c.q, c.fovy, c.lens, c.focus, c.exposure}); q.n++; } C.shots.push_back(q); }
    if (F.actors.empty() || o.nobody) return true;
    // 一、每個角色有哪幾塊
    std::vector<Surf> S; std::vector<Tress> H; std::vector<u32> mb; F.evalActors(0);
    // 道具上開口的薄殼（管子、旗子、一張紙）先做成裡外兩層。直接改在模型上，追光的時候才照得到裡面那一層（這份影片只給打包用）
    { std::map<const Model*, size_t> seen; for (auto& a : F.actors) for (auto& r : a->rigids()) if ((r.mask & 1) && !seen.count(r.model)) { Model& m = *const_cast<Model*>(r.model); size_t& n = seen[r.model]; auto two = [&](Mesh& q) { n += thicken(q, 0.0012f, [&](const std::vector<u32>& T) { const u32 at = q.aux[q.idx[T[0]]] & 255, k = at < m.mats.size() ? m.mats[at].kind : (u32)K_PLAIN; return !liveClear(k) && k != K_HAIR && k != K_LEAF && k != K_GRASS && k != K_PETAL; }); }; two(m.mesh); for (auto& q : m.parts) two(q.mesh); if (n && o.verbose) printf("  開口的薄殼做成兩層：%s，%zu 片\n", a->id.c_str(), n); } }
    for (size_t a = 0; a < F.actors.size(); a++) {
        Actor& A = *F.actors[a]; mb.push_back(o.matBase + (u32)mats.size()); mats.insert(mats.end(), A.mats.begin(), A.mats.end()); auto P = A.parts(); std::vector<Mat34> M; A.skinBones(M);
        for (size_t k = 0; k < P.size(); k++) { if (P[k].hair) { Tress h; h.actor = (int)a; h.part = (int)k; h.d = P[k].hair; h.n = (size_t)h.d->guides * h.d->pts; h.mat = mb[a]; if (h.n && !h.d->strands.empty()) H.push_back(h); } else if (P[k].rest && !P[k].rest->idx.empty()) { Surf s; s.actor = (int)a; s.part = (int)k; s.rest = P[k].rest; s.mats = &A.mats; s.mat = mb[a]; s.skinned = !M.empty() && !s.rest->skin.empty(); s.cloth = !s.skinned; s.crisp = A.given(); S.push_back(std::move(s)); } }
        auto R = A.rigids(); for (size_t k = 0; k < R.size(); k++) { if (!(R[k].mask & 1)) continue; Surf s; s.actor = (int)a; s.rigid = (int)k; s.mats = &R[k].model->mats; s.mat = o.matBase + (u32)mats.size(); mats.insert(mats.end(), R[k].model->mats.begin(), R[k].model->mats.end()); s.own = R[k].model->mesh; for (auto& p : R[k].model->parts) { Mesh q = p.mesh; for (Vec3& x : q.p) x += p.pivot; s.own.append(q); } if (s.own.idx.empty()) continue; const Vec3 t = R[k].tint; for (u32& c : s.own.c) { const Vec3 q = unpackRgb(c) ; c = packRgba(q * t, (c >> 24) / 255.0f); } if (const Mat34 U = shapeOf(A.rigid((int)k)); !even(U)) { s.own.transform(U); s.undo = inverse(U); } s.skinned = s.crisp = true; S.push_back(std::move(s)); }
    }
    parallelFor(S.size(), [&](size_t i) { S[i].shell = S[i].skinned ? shellOf(S[i].mesh(), S[i].wrong) : std::vector<u8>(256, 0); }, 1); for (auto& s : S) for (u32 k = 0; k < (u32)mmin(s.mats->size(), (size_t)256); k++) if (s.shell[k] == 1) mats[s.mat - o.matBase + k].flags |= 1; for (auto& s : S) for (u32 k = 0; k < (u32)mmin(s.mats->size(), (size_t)256); k++) if (s.shell[k] == 2) mats[s.mat - o.matBase + k].flags &= ~1u;
    // 二、抽幾個姿勢：看不看得到、離鏡頭多近
    const int NS = 8; std::vector<f32> ts; for (int i = 0; i < NS; i++) ts.push_back(timeOf((int)(((f32)i + 0.5f) / NS * (f32)N))); std::vector<Renderer::DynMap::A> at;
    const PutFn put = [&](Surf& s, Vec3* p, Vec3* nv) {
        Actor& A = *F.actors[(size_t)s.actor]; if (s.rigid >= 0) { const Mat34 m = A.rigid(s.rigid) * s.undo; for (size_t v = 0; v < s.own.p.size(); v++) { p[v] = m.pt(s.own.p[v]); if (nv) nv[v] = norm(m.dir(s.own.n[v])); } return; }
        const size_t n = s.rest->p.size(); if (at.size() < n) at.resize(n); A.write(s.part, {p, at.data()}); if (nv) parallelFor((n + 8191) / 8192, [&](size_t bl) { for (size_t v = bl * 8192; v < mmin(n, bl * 8192 + 8192); v++) nv[v] = octDec(Vec2((f32)(i16)(at[v].n & 0xffff) / 32767, (f32)(i16)(at[v].n >> 16) / 32767)); }, 1);
    };
    // 追光用的那一份（顯示卡）要用的時候才接上。先縮小畫面再接，不然會照影片的大小開一整組緩衝
    std::unique_ptr<Rig> rig; auto light = [&] { if (rig || o.glowRays <= 0) return true; rig = std::make_unique<Rig>(); if (!rig->R.init(err)) return false; rig->R.thrift = true; rig->R.resize(64, 64); if (!rig->St.attach(rig->R, F, err)) return false; Camera cam; cam.exposure = 1; rig->R.setCamera(cam); rig->ro.bounces = mmax(1, F.bounces - 1); return true; };
    auto sphere = [](u32 h) { const f32 z = 1 - 2 * hashf(h), r = sqrtf(mmax(0.0f, 1 - z * z)), a = hashf(hash32(h + 77)) * TAU; return Vec3(r * cosf(a), z, r * sinf(a)); };
    // 一次只擺一個姿勢，問完就換下一個：八個姿勢的樹和頂點同時留著，十個人就要八 GB。已經有 PLAIN 條出得去的就不必再問：看得到六分之一以上都算完全看得到（往旁邊擴兩圈、各打九折之後也還夠）
    {
        struct Look { size_t at = 0; std::vector<u8> hit, seen, calm; std::vector<u32> near, big; std::vector<u16> more; }; std::vector<Look> lk(S.size()); size_t all = 0; std::vector<u32> ix;      // hit：八個姿勢、每個六條，幾條出得去；near、more：眼睛附近的，另外問的；big、seen：大的三角形
        for (size_t si = 0; si < S.size(); si++) {
            Surf& s = S[si]; Look& l = lk[si]; const Mesh& M = s.mesh(); const size_t n = M.p.size(); l.at = all; all += n; l.hit.assign(n, 0); for (size_t i = 0; i < M.idx.size(); i += 3) if (!liveClear(s.kind(M.aux[M.idx[i]] & 255))) for (size_t e = 0; e < 3; e++) ix.push_back((u32)l.at + M.idx[i + e]);      // 玻璃不擋：燈罩裡的火苗、鏡片後面的眼睛都看得到
            if (s.skinned) { Box3 bb; bool any = false; for (size_t v = 0; v < n; v++) if (s.kind(M.aux[v] & 255) == K_EYE && v % 5 == 0) bb.add(M.p[v]), any = true; if (any) for (size_t v = 0; v < n; v++) if (s.kind(M.aux[v] & 255) != K_EYE && len2(vmax(vmax(bb.lo - M.p[v], M.p[v] - bb.hi), Vec3(0))) < sq(0.14f)) l.near.push_back((u32)v); l.more.assign(l.near.size(), 0); }
        }
        std::vector<Camera> cam; std::vector<std::vector<Xf>> rt; const int KC = 96; for (int i = 0; i < KC; i++) { const f32 t = F.duration * ((f32)i + 0.5f) / KC; cam.push_back(F.camera(t)); std::vector<Xf> r; for (auto& a : F.actors) r.push_back(a->root(t)); rt.push_back(r); }
        std::vector<Vec3> P(all), N(all); Dark V; const u8 PLAIN = 10;
        for (int k = 0; k < NS; k++) {
            F.evalActors(ts[(size_t)k]); for (size_t i = 0; i < S.size(); i++) put(S[i], P.data() + lk[i].at, nullptr); for (auto& s : S) if (s.rigid >= 0) { s.size = cbrtf(fabsf((F.actors[(size_t)s.actor]->rigid(s.rigid) * s.undo).det())); s.most = k ? mmax(s.most, s.size) : s.size; } V.build(P, k ? std::move(V.idx) : std::move(ix)); std::fill(N.begin(), N.end(), Vec3());
            parallelFor(S.size(), [&](size_t i) { const Mesh& M = S[i].mesh(); const Vec3* p = P.data() + lk[i].at; Vec3* q = N.data() + lk[i].at; for (size_t t = 0; t < M.idx.size(); t += 3) { const u32 a = M.idx[t], b = M.idx[t + 1], c = M.idx[t + 2]; const Vec3 g = cross(p[b] - p[a], p[c] - p[a]); q[a] += g; q[b] += g; q[c] += g; } for (size_t v = 0; v < M.p.size(); v++) q[v] = norm(q[v]); }, 1);
            auto out = [&](Vec3 p, Vec3 d, Vec3 g) { return !V.hit(p + g * (dot(d, g) > 0 ? 0.0008f : -0.0008f), d, 3.0f); };
            for (size_t si = 0; si < S.size(); si++) {
                Surf& s = S[si]; Look& l = lk[si]; const Mesh& M = s.mesh(); const size_t n = M.p.size(); const Vec3 *p = P.data() + l.at, *g0 = N.data() + l.at;
                parallelFor((n + 255) / 256, [&](size_t bl) { for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) if (l.hit[v] < PLAIN) for (int e = 0; e < 6; e++) l.hit[v] += out(p[v], sphere(hash3((u32)v, (u32)(k * 8 + e), 5)), g0[v]); }, 1);
                // 嘴巴微張時看得到一點牙齒：洞很小，四十八條光常常一條都沒從嘴縫出去。眼睛附近（十四公分內）到現在都問不到的，再問三百八十四條（每個姿勢四十八條；之後問到了，這些就不算）
                parallelFor((l.near.size() + 63) / 64, [&](size_t bl) { for (size_t j = bl * 64; j < mmin(l.near.size(), bl * 64 + 64); j++) { const u32 v = l.near[j]; if (l.hit[v]) continue; for (int e = 0; e < 48; e++) l.more[j] += out(p[v], sphere(hash3(v, (u32)(k * 64 + e), 11)), g0[v]); } }, 1);
                // 大的三角形不能只問三個角：插在木板裡的支柱、插在輪圈裡的輻條，角都埋著，中間露在外面。面上再抽幾點問
                if (!k) { for (u32 i = 0; i < (u32)M.idx.size(); i += 3) { const Vec3 a = p[M.idx[i]], b = p[M.idx[i + 1]], c = p[M.idx[i + 2]]; if (mmax(len2(a - b), mmax(len2(b - c), len2(c - a))) > sq(0.025f)) l.big.push_back(i); } l.seen.assign(l.big.size(), 0); }
                parallelFor((l.big.size() + 63) / 64, [&](size_t bl) { for (size_t j = bl * 64; j < mmin(l.big.size(), bl * 64 + 64); j++) { if (l.seen[j] >= PLAIN * 4 / 3 + 1) continue; const u32* t = &M.idx[l.big[j]]; for (int e = k; e < 64; e += NS) { const u32 h = hash3(l.big[j], (u32)e, 9); f32 u = hashf(hash32(h + 1)), v = hashf(hash32(h + 2)); if (u + v > 1) u = 1 - u, v = 1 - v; const Vec3 a = p[t[0]], ab = p[t[1]] - a, ac = p[t[2]] - a; l.seen[j] += out(a + ab * u + ac * v, sphere(h), norm(cross(ab, ac))); } } }, 1);
                // 鏡頭會多靠近：把每一刻的鏡頭搬到「跟這個角色一起走」的座標，看一公尺是幾個像素
                if (k != NS / 2) continue; const Xf base = F.actors[(size_t)s.actor]->root(ts[NS / 2]); struct Eye { Vec3 p, f; f32 k, c; }; std::vector<Eye> E; for (int i = 0; i < KC; i++) { const Xf q = base * inverse(rt[(size_t)i][(size_t)s.actor]); const Camera& c = cam[(size_t)i]; const f32 th = tanf(c.fovy * DEG * 0.5f); E.push_back({q.pt(c.pos), q.dir(c.fwd()), 540 / th, 1 / sqrtf(1 + th * th * 4.2f)}); }
                s.imp.assign(n, 0); if (!s.cloth) s.px.assign(n, 0); parallelFor((n + 1023) / 1024, [&](size_t bl) { for (size_t v = bl * 1024; v < mmin(n, bl * 1024 + 1024); v++) { f32 m = 0; for (auto& e : E) { const Vec3 d = p[v] - e.p; const f32 l2 = len(d); if (l2 > 0.05f && dot(d, e.f) > l2 * e.c) m = mmax(m, e.k / l2); } s.imp[v] = (s.cloth ? o.cloth : o.body) * mclamp(sq(m / 770), 1.0f, 8.0f); if (!s.cloth) s.px[v] = m * s.size; } }, 1);
            }
        }
        // 八個姿勢剛好都夾住的地方（腋下、手肘內側、大腿根），別的時刻會張開；當作看不到丟掉的話，手一伸，那裡就是一個三角形的洞。
        // 所以再看一次靜止的樣子：手腳都張開，穿在裡面的還是蓋著。只有這時候看得到的留下來，但是減得很粗
        for (size_t i = 0; i < S.size(); i++) { const Mesh& M = S[i].mesh(); const Vec3 far = Vec3((f32)S[i].actor * 10, S[i].rigid >= 0 ? -50.0f : 0.0f, 0); for (size_t v = 0; v < M.p.size(); v++) P[lk[i].at + v] = M.p[v] + far, N[lk[i].at + v] = M.n[v]; } V.build(P, std::move(V.idx));
        for (size_t si = 0; si < S.size(); si++) if (S[si].rigid < 0) {
            Look& l = lk[si]; const size_t n = S[si].mesh().p.size(); const Vec3 *p = P.data() + l.at, *g = N.data() + l.at; l.calm.assign(n, 0);
            parallelFor((n + 255) / 256, [&](size_t bl) { for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) if (!l.hit[v]) for (int e = 0; e < 16; e++) l.calm[v] += !V.hit(p[v] + g[v] * 0.0008f, norm(g[v] * 1.05f + sphere(hash3((u32)v, (u32)e, 23))), 3.0f); }, 1);
        }
        parallelFor(S.size(), [&](size_t si) {
            Surf& s = S[si]; const Look& l = lk[si]; const Mesh& M = s.mesh(); const size_t n = M.p.size(); s.vis.resize(n); for (size_t v = 0; v < n; v++) s.vis[v] = l.hit[v] ? (f32)l.hit[v] / (NS * 6) : l.calm.empty() ? 0 : (f32)l.calm[v] / 16 * CALM; for (size_t j = 0; j < l.near.size(); j++) if (!l.hit[l.near[j]]) s.vis[l.near[j]] = (f32)l.more[j] / (f32)(NS * 48);
            for (size_t j = 0; j < l.big.size(); j++) for (int e = 0; e < 3; e++) { f32& x = s.vis[M.idx[l.big[j] + (u32)e]]; x = mmax(x, (f32)l.seen[j] / 64); }
            for (int it = 0; it < 2; it++) { std::vector<f32> q = s.vis; for (size_t i = 0; i < M.idx.size(); i += 3) { f32 x = 0; for (int e = 0; e < 3; e++) x = mmax(x, s.vis[M.idx[i + (size_t)e]]); for (int e = 0; e < 3; e++) q[M.idx[i + (size_t)e]] = mmax(q[M.idx[i + (size_t)e]], x * 0.9f); } s.vis.swap(q); }      // 往旁邊擴兩圈：抽樣的姿勢之間還會再動一點
            // 布再多留三公分，減得很粗：手臂夾得最緊的地方，靜止的樣子也看不到。只多留外面那一層：貼在外層背後的裡層也多留的話，減面以後會從肩膀的稜線冒出來，黑黑的一條
            if (s.rigid < 0) {
                f64 l = 0; size_t k = 0; for (size_t i = 0; i < M.idx.size(); i += 3 * 97) if (s.kind(M.aux[M.idx[i]] & 255) == K_CLOTH) l += dist(M.p[M.idx[i]], M.p[M.idx[i + 1]]), k++; const int rings = k ? (int)mclamp(ceilf(0.03f / mmax(1e-4f, (f32)(l / (f64)k))), 0.0f, 24.0f) : 0; std::vector<u8> on(n), was; for (size_t v = 0; v < n; v++) on[v] = s.vis[v] > 0;
                std::vector<u8> lining(n, 0); { std::vector<u32> T; for (size_t i = 0; i < M.idx.size(); i += 3) if (s.kind(M.aux[M.idx[i]] & 255) == K_CLOTH) T.insert(T.end(), &M.idx[i], &M.idx[i] + 3);
                    if (rings && !T.empty()) { Bvh R; R.build(M.p, T); parallelFor((n + 255) / 256, [&](size_t bl) { for (size_t v = bl * 256; v < mmin(n, bl * 256 + 256); v++) if (!on[v]) { const Vec3 d = -M.n[v]; f32 far = 1e-4f; for (int k = 0; k < 4 && far < 0.02f; k++) { const Hit h = R.ray(M.p[v] + d * far, d, 0.02f - far); if (!h.ok()) break; if (dot(R.triN(h.tri), d) > 0) { const u32* t = &T[R.order[h.tri] * 3]; lining[v] = on[t[0]] || on[t[1]] || on[t[2]]; break; } far += h.t + 1e-4f; } } }, 1); } }
                for (int it = 0; it < rings; it++) { was = on; for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; if (was[t[0]] + was[t[1]] + was[t[2]] && s.kind(M.aux[t[0]] & 255) == K_CLOTH) for (int e = 0; e < 3; e++) if (!lining[t[e]]) on[t[e]] = 1; } } for (size_t v = 0; v < n; v++) if (on[v] && !(s.vis[v] > 0)) s.vis[v] = CALM * 0.5f;
            }
            for (size_t v = 0; v < n; v++) s.imp[v] *= mclamp(s.vis[v] * 6, 0.05f, 1.0f);
        }, 1);
    }
    // 嘴常常只張開一下子，八個姿勢剛好都是閉著的，裡面就會被當成看不到：兩三格量一次嘴唇分多開，張得最開的那一格再看一次
    { struct Lips { size_t s; CastFace f; f32 wide = 0.0008f, t = -1; }; std::vector<Lips> L; for (size_t i = 0; i < S.size(); i++) if (S[i].skinned && S[i].rigid < 0) { const Mesh& M = S[i].mesh(); std::vector<u8> skin(M.p.size()); for (size_t v = 0; v < skin.size(); v++) skin[v] = S[i].kind(M.aux[v] & 255) == K_SKIN; if (const CastFace f = faceOf(M, skin, Vec3()); f.bone >= 0 && f.up >= 0) L.push_back({i, f}); }
      std::vector<Vec3> p; auto at = [&](Lips& l) { p.resize(S[l.s].mesh().p.size()); put(S[l.s], p.data(), nullptr); return dist(p[(size_t)l.f.up], p[(size_t)l.f.low]) - l.f.shut; }; if (!L.empty()) for (int f = 0; f < N; f += mmax(1, N / 96)) { F.evalActors(timeOf(f)); for (auto& l : L) if (const f32 w = at(l); w > l.wide) l.wide = w, l.t = timeOf(f); }
      for (auto& l : L) if (l.t >= 0) { F.evalActors(l.t); at(l); std::vector<Mat34> B; F.actors[(size_t)S[l.s].actor]->skinBones(B); S[l.s].gapeAt = l.t; lookIn(S[l.s], l.f, p, norm(B[(size_t)l.f.bone].dir(Vec3(0, 0, -1))), l.wide); if (o.verbose) printf("  角色 %d：嘴在第 %.1f 秒張得最開（%.1f 公釐），口腔留著\n", S[l.s].actor, l.t, l.wide * 1000); } }
    if (o.verbose) printf("  人物：%zu 塊、%zu 叢頭髮，看得到多少 %.1f 秒\n", S.size(), H.size(), nowSec() - t0); if (o.told && !S.empty()) o.told("人物哪裡看得到算好了，接著減面");
    size_t heavy = 0; for (auto& s : S) heavy += s.mesh().tris(); if (!light()) return false;
    if (rig) { const f64 q = nowSec(); lightFirst(S, ts, *rig, put); if (heavy > 5000000) rig.reset(); if (o.verbose) { size_t n = 0, k = 0; for (auto& s : S) for (f32 v : s.vis) n++, k += v > 0; printf("  先看光在哪裡變化 %.1f 秒（%zu 個頂點，看得到的 %zu 個）\n", nowSec() - q, n, k); } }      // 人很多：先還給系統，烘光的時候再接一次
    // 三、減面：主要的樣子之外，另外幾個姿勢的位置也當成屬性，關節和衣褶才留得住
    const f64 t1 = nowSec(); auto shave = [&](size_t si) {
        Surf& s = S[si]; const Mesh& M = s.mesh(); const size_t n = M.p.size(); const int main = NS / 2; std::vector<int> OP{0, 2, 5, 7}; if (s.gape) OP.push_back(NS);      /* 嘴張得最開的樣子也要對：兩片嘴唇閉著時貼在一起，少了它，上唇的點會抄到下唇的動作，嘴一張就被拉下來擋住牙齒 */ bool woven = false; for (u32 x : M.aux) woven |= s.kind(x & 255) == K_CLOTH; const int KP = s.rigid >= 0 ? 0 : 3 * (int)OP.size(), K = 10 + KP + (woven ? 2 : 0);      /* 十個樣子、四個姿勢、布的花紋座標 */ auto weave = [&](u32 slot) { if (s.kind(slot) != K_CLOTH) return 0.0f; const f32 two = slot < s.mats->size() ? (*s.mats)[slot].x2 : 0; return two > 0 ? mclamp(1.2f / two, 4.0f, 40.0f) : 4.0f; };      /* 花紋偏一公尺等於多少誤差：有條紋、格子的看多寬。花紋在接縫（背後正中、袖子）會跳掉，那一條窄帶自然留得住；沒顧到的話，跳掉的地方會攤成好幾公分寬，擠出一圈圈的線 */ const f32 wn = 0.55f, wc = 1.0f, wa = 0.3f, wm = 0.5f; ReduceOpt q; q.rate = o.rate; q.least = 1; q.nrm = 0;
        const std::vector<Vec3>& P0 = s.skinned ? M.p : s.at[(size_t)main]; std::vector<f32> eyeD(n, 1); { std::vector<Vec3> e; Box3 bb; for (size_t v = 0; v < n; v++) if (s.kind(M.aux[v] & 255) == K_EYE) { bb.add(P0[v]); if (v % 5 == 0) e.push_back(P0[v]); } if (!e.empty()) for (size_t v = 0; v < n; v++) { const Vec3 p = P0[v]; if (len2(vmax(vmax(bb.lo - p, p - bb.hi), Vec3(0))) > sq(0.15f)) continue; f32 m = 1; for (auto& q : e) m = mmin(m, len2(p - q)); eyeD[v] = sqrtf(m); } } const Teeth bite = teethOf(s); std::vector<u8> slot(n); for (size_t v = 0; v < n; v++) slot[v] = (u8)M.aux[v]; if (bite.n) for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; if (!bite.of[t[0]] && s.kind(M.aux[t[0]] & 255) == K_SKIN && dist(P0[t[0]], bite.mouth) < 0.09f) for (int e = 1; e < 3; e++) if (s.kind(M.aux[t[e]] & 255) == K_PLAIN) slot[t[e]] = (u8)M.aux[t[0]]; } std::vector<u32> idx, map(n, ~0u), back, tag, thin; for (size_t i = 0; i < M.idx.size(); i += 3) { const u32 *t = &M.idx[i]; if (bite.n && bite.of[t[0]]) continue; if (s.vis[t[0]] <= 0 && s.vis[t[1]] <= 0 && s.vis[t[2]] <= 0) continue; if (s.kind(M.aux[t[0]] & 255) == K_HAIR) { thin.insert(thin.end(), t, t + 3); continue; } for (int e = 0; e < 3; e++) { if (map[t[e]] == ~0u) { map[t[e]] = (u32)back.size(); back.push_back(t[e]); } idx.push_back(map[t[e]]); } }
        std::vector<Vec3> nn(n); for (size_t i = 0; i < M.idx.size(); i += 3) { const u32 *t = &M.idx[i]; const Vec3 g = cross(P0[t[1]] - P0[t[0]], P0[t[2]] - P0[t[0]]); for (int e = 0; e < 3; e++) nn[t[e]] += g; } for (size_t v = 0; v < n; v++) nn[v] = s.skinned ? M.n[v] : norm(nn[v]);
        // 接縫：位置相同、編號不同的頂點先併起來（不然兩邊各自減，會裂開）；法線差太多、併不得的，讓它們幾乎不能動
        // 道具和匯入的模型：法線不一樣就是故意的（倒角、一面一面的樣子），不併；除非細到有幾萬個這樣的點，那就併起來取平均
        std::vector<f32> stiff(back.size(), 1); { std::map<std::array<i32, 3>, std::vector<u32>> g; for (u32 k = 0; k < (u32)back.size(); k++) { const Vec3 p = P0[back[k]] * 1e5f; g[{(i32)lrintf(p.x), (i32)lrintf(p.y), (i32)lrintf(p.z)}].push_back(k); } std::vector<u32> rep(back.size()); for (u32 k = 0; k < (u32)rep.size(); k++) rep[k] = k; f32 join = 0.6f; if (s.crisp) { size_t split = 0; for (auto& e : g) for (u32 k : e.second) split += dot(nn[back[k]], nn[back[e.second[0]]]) < 0.9995f; if (split < 40000) join = 0.9995f; } for (auto& e : g) { auto& l = e.second; for (size_t i = 1; i < l.size(); i++) { bool ok = false; for (size_t j = 0; j < i && !ok; j++) { const u32 a = back[l[i]], b = back[l[j]]; bool same = true; if (KP) for (int k2 : OP) same &= len2(s.at[(size_t)k2][a] - s.at[(size_t)k2][b]) < 1e-6f; if (same && rep[l[j]] == l[j] && slot[a] == slot[b] && dot(nn[a], nn[b]) > join) rep[l[i]] = l[j], ok = true; } if (!ok) for (u32 k : l) stiff[k] = 40; } } if (s.crisp && join < 0.9f) { std::vector<Vec3> m(back.size()); for (u32 k = 0; k < (u32)rep.size(); k++) m[rep[k]] += nn[back[k]]; for (u32 k = 0; k < (u32)rep.size(); k++) if (rep[k] == k) nn[back[k]] = norm(m[k]); } for (u32& i : idx) i = rep[i]; }
        { std::vector<Vec3> bp; std::vector<u8> ok; for (u32 v : back) { const int kd = s.kind(M.aux[v] & 255); bp.push_back(P0[v]); ok.push_back((kd == K_SKIN || kd == K_COAT) && eyeD[v] > 0.012f && !(s.gape && wetIn(M.aux[v], P0[v], bite.mouth))); } const size_t k = plug(idx, bp, ok); if (k && o.verbose) printf("  角色 %d 第 %d 塊：皮膚上補了 %zu 個洞\n", s.actor, s.part, k); }
        // 皮膚和毛皮的接口（頭接脖子）：開口那一圈往內折、藏在另一片底下不到一公釐，減面後會露出來一點。法線抄旁邊那一層的，露出來也看不出來
        { std::map<u64, int> E; for (size_t i = 0; i < idx.size(); i += 3) for (int e = 0; e < 3; e++) { u32 a = idx[i + (size_t)e], b = idx[i + (size_t)((e + 1) % 3)]; if (a > b) std::swap(a, b); E[(u64)a << 32 | b]++; } std::vector<u8> rim(back.size(), 0); for (auto& e : E) if (e.second == 1) rim[(size_t)(e.first >> 32)] = rim[(size_t)(e.first & 0xffffffffu)] = 1;
          for (int it = 0; it < 4; it++) { const std::vector<u8> was = rim; for (size_t i = 0; i < idx.size(); i += 3) if (was[idx[i]] || was[idx[i + 1]] || was[idx[i + 2]]) for (int e = 0; e < 3; e++) rim[idx[i + (size_t)e]] = 1; }
          std::vector<u32> solid; for (size_t i = 0; i < idx.size(); i += 3) { const int kd = s.kind(M.aux[back[idx[i]]] & 255); if ((kd == K_COAT || kd == K_SKIN) && !rim[idx[i]] && !rim[idx[i + 1]] && !rim[idx[i + 2]]) for (int e = 0; e < 3; e++) solid.push_back(back[idx[i + (size_t)e]]); }
          if (!solid.empty()) { Bvh C; C.build(P0, solid); for (u32 k = 0; k < (u32)back.size(); k++) { const u32 v = back[k]; const int kd = s.kind(M.aux[v] & 255); if (!rim[k] || (kd != K_COAT && kd != K_SKIN)) continue; Vec3 on, gn; u32 tri = 0; if (C.closest(P0[v], 0.008f, &on, &gn, &tri) >= 0.008f) continue; const u32* t = &solid[C.order[tri] * 3]; if ((M.aux[t[0]] & 255) != (M.aux[v] & 255)) continue; const Vec3 m = norm(M.n[t[0]] + M.n[t[1]] + M.n[t[2]]); if (dot(m, nn[v]) > -0.85f) nn[v] = m; } } }
        std::vector<f32> fuss = dear(P0, M.idx, s.rigid >= 0);
        // 細長的帶子（韁繩）只有四公釐厚，誤差照一般的布算，一成的地方會塌到不到一公釐：側著看就斷成幾截。面積只有外框的幾分之一的，多算幾倍重
        if (s.cloth) { f32 A = 0; Box3 bb; for (size_t i = 0; i < M.idx.size(); i += 3) A += len(cross(P0[M.idx[i + 1]] - P0[M.idx[i]], P0[M.idx[i + 2]] - P0[M.idx[i]])) / 2; for (auto& x : P0) bb.add(x); const f32 k = sq(mclamp(0.25f * len2(bb.hi - bb.lo) / mmax(1e-6f, A), 1.0f, 5.0f)); for (f32& x : fuss) x *= k; }
        std::vector<Vec3> room; if (s.skinned && s.rigid < 0) { std::vector<u8> body(n, 0); for (size_t v = 0; v < n; v++) { const u32 kd = s.kind(M.aux[v] & 255); body[v] = kd == K_SKIN || kd == K_COAT || kd == K_EYE || kd == K_HAIR; } std::vector<u32> all; for (size_t i = 0; i < M.idx.size(); i += 3) if (s.kind(M.aux[M.idx[i]] & 255) != K_HAIR) all.insert(all.end(), {M.idx[i], M.idx[i + 1], M.idx[i + 2]}); std::vector<f32> tight; room = apart(P0, M.n, all, body, tight); for (size_t v = 0; v < n; v++) if (!body[v]) fuss[v] *= 1 + 5 * tight[v]; }      // 薄薄的領子、袖口：面多留一點，邊才是圓的
        std::vector<Vec3> p; std::vector<f32> a, imp; auto U = [](u32 v, int b) { return ((v >> b) & 255) / 255.0f; };
        auto row = [&](u32 v, std::vector<Vec3>& p, std::vector<f32>& a, std::vector<u32>& tag) { p.push_back(room.empty() ? P0[v] : P0[v] + room[v]); const u32 c = M.c[v], x = M.aux[v]; const f32 look = s.lit.empty() ? 0 : sqrtf(luma(Vec3(srgbToLin(U(c, 0)), srgbToLin(U(c, 8)), srgbToLin(U(c, 16)))) * 1.6f) * s.lit[v] * o.light, z[10] = {nn[v].x * wn, nn[v].y * wn, nn[v].z * wn, U(c, 0) * wc * 0.5f, U(c, 8) * wc, U(c, 16) * wc * 0.4f, U(c, 24) * wa, U(x, 8) * wm, U(x, 16) * wm, look}; a.insert(a.end(), z, z + 10); if (KP) for (int k : OP) { const Vec3 w = s.at[(size_t)k][v]; a.push_back(w.x * q.wPos); a.push_back(w.y * q.wPos); a.push_back(w.z * q.wPos); } if (woven) { const f32 k = weave(x & 255); a.push_back(M.uv[v].x * k); a.push_back(M.uv[v].y * k); } tag.push_back(slot[v]); };
        for (u32 v : back) { row(v, p, a, tag); const u32 kd = s.kind(slot[v]); imp.push_back(s.imp[v] * stiff[imp.size()] * (kd == K_EYE ? o.skin * 200 : kd == K_SKIN ? o.skin * mmax(mlerp(o.eyes, 1.0f, msmooth(0.005f, 0.028f, eyeD[v])), mlerp(o.face, 1.0f, msmooth(0.10f, 0.14f, eyeD[v]))) : kd == K_COAT ? 1.0f : fuss[v])); }      // 眼睛和眼皮最多人看
        const std::vector<f32> tight = rounder(s, back, p, idx, a, K, KP, tag, imp, q, o.verbose);
        if (!idx.empty()) reduceMesh(p, idx, a, K, tag, imp, q); for (size_t v = 0; v < p.size(); v++) { const f32 k = sqrtf(tight[tag[v] >> 8]); tag[v] &= 255; if (k > 1) for (int e = 0; e < K; e++) if (e < 10 || e >= 10 + KP) a[v * (size_t)K + (size_t)e] *= k; } if (s.skinned && s.rigid < 0 && !idx.empty()) { const size_t k = cover(p, idx, tag, s.shell); if (k && o.verbose) printf("  角色 %d 第 %d 塊：布上蓋住 %zu 個針孔\n", s.actor, s.part, k); unfold(p, idx, a, K, tag, wn, s.shell); } 
        // 牙齒：看得到一點的，整顆拿來減到剩 TOOTH 個三角形，還是一個完整的殼。看得到的那一截分到的多；牙根那圈開口埋在牙齦裡，不必保護。法線、顏色不要緊，形狀對就好
        std::vector<u32> whole; if (bite.n) {
            const size_t TOOTH = 22; const f32 g = 0.1f; const std::vector<u32> rep = weldIds(M.p); std::vector<std::vector<u32>> T(bite.n + 1); std::vector<u32> seen(bite.n + 1, 0); size_t kept = 0; for (size_t v = 0; v < n; v++) seen[bite.of[v]] += s.vis[v] > 0; for (size_t i = 0; i < M.idx.size(); i += 3) if (const u32 k = bite.of[M.idx[i]]; k && seen[k]) T[k].insert(T[k].end(), &M.idx[i], &M.idx[i] + 3);
            auto soft = [&](std::vector<f32>& z, f32 k) { for (size_t i = 0; i < z.size(); i++) if (const int e = (int)(i % (size_t)K); e < 10 || e >= 10 + KP) z[i] *= k; };
            for (auto& t : T) if (!t.empty()) {
                std::map<u32, u32> at; std::vector<u32> i0, t0; std::vector<Vec3> p0; std::vector<f32> a0, w0; std::vector<u8> own; for (u32 v0 : t) { const u32 v = rep[v0]; const auto it = at.emplace(v, (u32)p0.size()); if (it.second) { row(v, p0, a0, t0); w0.push_back(s.vis[v] > 0 || s.vis[v0] > 0 ? 1.0f : 0.1f); own.push_back(bite.of[v0] > 0); } i0.push_back(it.first->second); }
                { std::array<f32, 7> m{}; f32 k = 0; for (size_t v = 0; v < own.size(); v++) if (own[v]) { k++; for (size_t e = 0; e < 7; e++) m[e] += a0[v * (size_t)K + 3 + e]; } for (size_t v = 0; v < own.size(); v++) { t0[v] = M.aux[t[0]] & 255; if (!own[v] && k > 0) for (size_t e = 0; e < 7; e++) a0[v * (size_t)K + 3 + e] = m[e] / k; } } soft(a0, g);
                std::map<u64, int> E; for (size_t i = 0; i < i0.size(); i++) { const u32 b = i0[i], c = i0[i / 3 * 3 + (i + 1) % 3]; E[(u64)mmin(b, c) << 32 | mmax(b, c)]++; } std::vector<u8> root(p0.size(), 0); for (auto& e : E) if (e.second == 1) root[(size_t)(e.first >> 32)] = root[(size_t)(e.first & 0xffffffffu)] = 1;
                std::vector<Vec3> p1; std::vector<u32> i1, t1; std::vector<f32> a1; ReduceOpt q1 = q; q1.least = TOOTH; for (q1.rate = 1e-11f; q1.rate < 1e-2f; q1.rate *= 3) { p1 = p0; i1 = i0; t1 = t0; a1 = a0; reduceMesh(p1, i1, a1, K, t1, w0, q1, root); if (i1.size() / 3 <= TOOTH) break; }      // 交換率從很小的開始往上找，才會從最不要緊的邊收起
                soft(a1, 1 / g); const u32 b = (u32)p.size(); p.insert(p.end(), p1.begin(), p1.end()); a.insert(a.end(), a1.begin(), a1.end()); tag.insert(tag.end(), t1.begin(), t1.end()); for (u32 i : i1) idx.push_back(b + i); whole.insert(whole.end(), t.begin(), t.end()); kept++;
            }
            if (kept && o.verbose) printf("  角色 %d：看得到的牙齒 %zu 顆，整顆留\n", s.actor, kept);
        }
        Finder B; std::vector<u32> vis; for (size_t i = 0; i < M.idx.size(); i += 3) { const u32* t = &M.idx[i]; if (map[t[0]] != ~0u && map[t[1]] != ~0u && map[t[2]] != ~0u) vis.insert(vis.end(), t, t + 3); } vis.insert(vis.end(), whole.begin(), whole.end()); B.build(P0, vis); B.aux = &M.aux; if (KP) for (int k : OP) B.P.push_back(s.at[(size_t)k].data());
        const size_t NQ = B.P.size(); std::vector<Vec3> qs(p.size() * NQ); for (size_t v = 0; v < p.size(); v++) { qs[v * NQ] = p[v]; const f32* z = &a[v * (size_t)K + 10]; for (size_t k = 1; k < NQ; k++, z += 3) qs[v * NQ + k] = Vec3(z[0], z[1], z[2]) / q.wPos; }      // 減完面的每一點在各個姿勢的位置
        Mesh& R = s.m; R.idx = idx; R.p = p; for (size_t v = 0; v < p.size(); v++) {
            const Src r = B.find(&qs[v * NQ], 0.2f, nullptr, tag[v]); const u32* t = r.v; s.src.push_back(r);
            const f32* z = &a[v * (size_t)K]; auto Bt = [](f32 x) { return (u32)(msat(x) * 255 + 0.5f); }; R.n.push_back(norm(Vec3(z[0], z[1], z[2]))); R.c.push_back(Bt(z[3] / wc * 2) | Bt(z[4] / wc) << 8 | Bt(z[5] / wc / 0.4f) << 16 | (s.kind(tag[v]) == K_EYE ? 0u : Bt(z[6] / wa) << 24)); f32 dry = 0; for (int e = 0; e < 3; e++) dry += U(M.aux[t[e]], 24) * r.w[e]; R.aux.push_back(tag[v] | Bt(z[7] / wm) << 8 | Bt(z[8] / wm) << 16 | Bt(dry) << 24);
            const u32 kd = s.kind(tag[v]); Vec2 uv; if (kd == K_COAT || kd == K_HAIR) { Vec3 T; for (int e = 0; e < 3; e++) T += octDec(M.uv[t[e]]) * r.w[e]; uv = octEnc(norm(T)); } else if (kd == K_EYE) { for (int e = 0; e < 3; e++) { const Vec2 q = M.uv[t[e]]; const f32 l = sinf(mmin(q.x, PI / 2)); uv = uv + Vec2(cosf(q.y * TAU) * l, sinf(q.y * TAU) * l) * r.w[e]; } } /* 眼睛：原本是（離瞳孔幾度、繞一圈的位置），換成眼球正面的平面座標，面少也不會歪 */ else if (kd == K_CLOTH) uv = Vec2(z[10 + KP], z[11 + KP]) * (1 / weave(tag[v])); else for (int e = 0; e < 3; e++) uv = uv + M.uv[t[e]] * r.w[e]; R.uv.push_back(uv);
        }
        // 量光時每個頂點負責隔壁那幾個三角形靠自己的一半（離得越近份量越重）：先挑好幾個地方，記下在原本網格的哪裡。遠近分層取，每個頂點抽到的分布都一樣：
        // 完全隨機的話，三角形很大的東西（管子）隔壁兩個頂點一個抽到洞口、一個抽到深處，看起來就是一條條亮紋
        { const size_t nv = p.size(); std::vector<std::vector<u32>> own(nv); for (size_t i = 0; i < idx.size(); i++) own[idx[i]].push_back((u32)i); s.jit.resize(nv * JIT); for (size_t v = 0; v < nv; v++) for (u32 k = 0; k < (u32)JIT; k++) {
            Src& r = s.jit[v * JIT + k]; r = s.src[v]; if (own[v].empty()) continue; const u32 h = hash3((u32)v, k, 31); const u32 c = own[v][(size_t)k * own[v].size() / JIT], t0 = c / 3 * 3, e0 = c - t0; const f32 bv = 0.5f - sinf(asinf(1 - 2 * ((f32)((k * 5 + 3) % JIT) + hashf(hash32(h + 1))) / JIT) / 3), u = ((f32)((k * 3 + 1) % JIT) + hashf(hash32(h + 2))) / JIT * (1 - bv);
            Vec3 q[6]; const size_t n1 = idx[t0 + (e0 + 1) % 3], n2 = idx[t0 + (e0 + 2) % 3]; for (size_t e = 0; e < NQ; e++) q[e] = qs[v * NQ + e] * bv + qs[n1 * NQ + e] * u + qs[n2 * NQ + e] * (1 - bv - u); bool ok; const Src z = B.find(q, 0.1f, &ok, tag[v]); if (ok) r = z; } }
        // 眉毛、睫毛：一根一根的細帶子。每根留根部、三分之一、三分之二各兩點和尖端，直接用原本的頂點
        if (!thin.empty()) {
            std::vector<u32> up(n); for (size_t v = 0; v < n; v++) up[v] = (u32)v; std::function<u32(u32)> top = [&](u32 v) { while (up[v] != v) v = up[v] = up[up[v]]; return v; }; for (size_t i = 0; i < thin.size(); i += 3) { up[top(thin[i])] = top(thin[i + 1]); up[top(thin[i])] = top(thin[i + 2]); }
            std::map<u32, std::vector<u32>> hair; { std::vector<u8> seen(n, 0); for (u32 v : thin) if (!seen[v]) { seen[v] = 1; hair[top(v)].push_back(v); } }
            for (auto& h : hair) { auto T = [&](u32 v) { return (M.aux[v] >> 8) & 255; }; auto& V2 = h.second; std::sort(V2.begin(), V2.end(), [&](u32 a, u32 b) { return T(a) != T(b) ? T(a) < T(b) : a < b; }); if (V2.size() < 3) continue; const u32 a = V2[0], b = V2[1], e = V2.back(); std::vector<u32> k{a, b}; u32 was = 0; for (int want : {85, 170}) { u32 m = 0; for (u32 v = 2; v + 1 < (u32)V2.size(); v++) if (T(V2[v]) == T(V2[v + 1]) && T(V2[v]) > was && T(V2[v]) < 250 && (!m || abs((int)T(V2[v]) - want) < abs((int)T(V2[m]) - want))) m = v; if (m && abs((int)T(V2[m]) - want) < 60) { k.push_back(V2[m]); k.push_back(V2[m + 1]); was = T(V2[m]); } } k.push_back(e);
                const u32 b0 = (u32)R.p.size(); for (u32 v : k) { R.p.push_back(P0[v]); R.n.push_back(M.n[v]); R.c.push_back(M.c[v]); R.aux.push_back(M.aux[v]); R.uv.push_back(M.uv[v]); s.src.push_back({{v, v, v}, {1, 0, 0}}); for (int e2 = 0; e2 < JIT; e2++) s.jit.push_back(s.src.back()); } const u32 n2 = (u32)k.size() / 2; for (u32 i = 0; i < n2; i++) s.twin.push_back({b0 + i * 2, b0 + i * 2 + 1}); for (u32 i = 0; i + 1 < n2; i++) { const u32 z = b0 + i * 2; R.tri(z, z + 1, z + 3); R.tri(z, z + 3, z + 2); } R.tri(b0 + n2 * 2 - 2, b0 + n2 * 2 - 1, b0 + n2 * 2); }
        }
        if (bite.any) { std::vector<u8> kd(R.p.size()); for (size_t v = 0; v < kd.size(); v++) kd[v] = (u8)s.kind(R.aux[v] & 255); dimIn(R, kd, bite.mouth, s.gape); }
    };
    // 減面的帳本一個頂點要一千多個位元組，一個人就要好幾百 MB：從大的開始，記憶體夠才多一塊一起做。要用的姿勢（主要的樣子、另外四個）那時候才擺
    { const f64 ROOM = 1.5e9; std::vector<f64> need(S.size(), 0); parallelFor(S.size(), [&](size_t i) { const Surf& s = S[i]; const Mesh& M = s.mesh(); std::vector<u8> on(M.p.size(), 0); size_t v = 0, t = 0; for (size_t q = 0; q < M.idx.size(); q += 3) { const u32* c = &M.idx[q]; if (s.vis[c[0]] <= 0 && s.vis[c[1]] <= 0 && s.vis[c[2]] <= 0) continue; t++; for (int e = 0; e < 3; e++) if (!on[c[e]]) on[c[e]] = 1, v++; } need[i] = (f64)v * 1250 + (f64)t * 150 + (f64)M.p.size() * 150; }, 1);
      std::vector<size_t> ord(S.size()); for (size_t i = 0; i < ord.size(); i++) ord[i] = i; std::stable_sort(ord.begin(), ord.end(), [&](size_t a, size_t b) { return need[a] > need[b]; });
      while (!ord.empty()) { std::vector<size_t> now, rest; f64 room = ROOM; for (size_t i : ord) if (now.empty() || need[i] <= room) now.push_back(i), room -= need[i]; else rest.push_back(i); ord.swap(rest);
          for (size_t k : {0, 2, NS / 2, 5, 7}) { bool any = false; for (size_t i : now) any |= S[i].rigid < 0; if (!any) break; F.evalActors(ts[k]); for (size_t i : now) { Surf& s = S[i]; if (s.rigid >= 0) continue; s.at.resize((size_t)NS); s.at[k].resize(s.mesh().p.size()); put(s, s.at[k].data(), nullptr); } }
          for (size_t i : now) if (Surf& s = S[i]; s.gape) { F.evalActors(s.gapeAt); s.at.resize((size_t)NS + 1); s.at[(size_t)NS].resize(s.mesh().p.size()); put(s, s.at[(size_t)NS].data(), nullptr); }
          parallelFor(now.size(), [&](size_t k) { shave(now[k]); }, 1); for (size_t i : now) S[i].at = {}; } }
    for (auto& s : S) { auto& I = s.m.idx; size_t n = 0; for (size_t i = 0; i < I.size(); i += 3) if (I[i] != I[i + 1] && I[i + 1] != I[i + 2] && I[i] != I[i + 2]) { for (size_t e = 0; e < 3; e++) I[n + e] = I[i + e]; n += 3; } I.resize(n); }      // 併點之後變成一條線的三角形
    size_t nv = 0, nt = 0; for (auto& s : S) { nv += s.m.p.size(); nt += s.m.tris(); if (o.verbose) { std::map<u32, size_t> k; for (size_t i = 0; i < s.m.idx.size(); i += 3) k[s.kind(s.m.aux[s.m.idx[i]] & 255)]++; printf("    %s/%d：%zu → %zu 三角形、%zu 頂點；種類", F.actors[(size_t)s.actor]->id.c_str(), s.rigid >= 0 ? 100 + s.rigid : s.part, s.mesh().tris(), s.m.tris(), s.m.p.size()); for (auto& e : k) printf(" %u×%zu", e.first, e.second); printf("\n"); } }
    if (o.verbose) printf("  減面後 %zu 三角形、%zu 頂點（%.1f 秒）\n", nt, nv, nowSec() - t1); if (o.told && !S.empty()) o.told(o.probe && o.glowRays > 0 ? "人物減好面了，接著把每一格變成資料、量身上的光" : "人物減好面了，接著把每一格變成資料");
    // 四、每一格都算一遍，記下留下來的頂點、骨頭和引導髮在哪裡。一個人十秒就要一百多 MB，所以一批一批角色來：這一批的變形（六）收好、頂點放掉，才換下一批。骨頭（五）要看全部的人，第一批的時候就一起記
    const f64 t2 = nowSec(); std::vector<std::vector<Mat34>> BM(NF); std::vector<Vec3> tmp; size_t nb = 0; std::vector<size_t> ab; std::vector<u8> thing; std::vector<Vec3> core(F.actors.size()); for (auto& a : F.actors) { ab.push_back(nb); std::vector<Mat34> M; a->skinBones(M); thing.push_back(M.empty()); nb += M.size(); } for (auto& s : S) if (s.rigid >= 0) s.bone0 = nb++; else s.bone0 = ab[(size_t)s.actor];
    C.path.resize(NF * F.actors.size()); std::vector<Vec3> head(NF * F.actors.size()); std::vector<std::vector<size_t>> lot; { f64 room = 0; std::vector<f64> big(F.actors.size(), 0); for (auto& s : S) big[(size_t)s.actor] += (f64)s.m.p.size() * NF * 12; for (auto& h : H) big[(size_t)h.actor] += (f64)h.n * NF * 12; for (size_t a = 0; a < big.size(); a++) { if (lot.empty() || big[a] > room) lot.push_back({}), room = o.room; lot.back().push_back(a); room -= big[a]; } }
    auto pose = [&](size_t b) {
        std::vector<u8> on(F.actors.size(), 0); for (size_t a : lot[b]) on[a] = 1; for (auto& s : S) if (on[(size_t)s.actor]) s.path.resize(s.m.p.size() * NF); for (auto& h : H) if (on[(size_t)h.actor]) { h.path.resize(h.n * NF); h.root.resize((size_t)h.d->guides * NF); }
        auto keep = [&](Surf& s, Vec3* q) { if (s.m.p.empty()) return; tmp.resize(s.mesh().p.size()); put(s, tmp.data(), nullptr); for (size_t v = 0; v < s.src.size(); v++) { const Src& r = s.src[v]; q[v] = tmp[r.v[0]] * r.w[0] + tmp[r.v[1]] * r.w[1] + tmp[r.v[2]] * r.w[2]; } };
        for (int f = 0; f < N; f++) {
            const f32 t = timeOf(f); F.evalActors(t); if (!b) { auto& B = BM[(size_t)f]; for (auto& a : F.actors) { std::vector<Mat34> M; a->skinBones(M); B.insert(B.end(), M.begin(), M.end()); } for (auto& s : S) if (s.rigid >= 0) B.push_back(F.actors[(size_t)s.actor]->rigid(s.rigid) * s.undo); }
            for (auto& s : S) { if (on[(size_t)s.actor]) keep(s, s.path.data() + (size_t)f * s.m.p.size()); if (!b && !f) { s.first.resize(s.m.p.size()); keep(s, s.first.data()); } }
            for (auto& h : H) if (on[(size_t)h.actor]) F.actors[(size_t)h.actor]->writeGuides(h.part, {&h.path[(size_t)f * h.n], &h.root[(size_t)f * h.d->guides]});
            if (!b) for (size_t a = 0; a < F.actors.size(); a++) { C.path[(size_t)f * F.actors.size() + a] = F.actors[a]->root(t); Xf x; F.actors[a]->where("", t, &x);
                if (!f && thing[a]) { Vec3 lo(1e9f), hi(-1e9f); for (auto& s : S) if (s.actor == (int)a) for (auto& p : s.first) lo = vmin(lo, p), hi = vmax(hi, p); if (hi.x >= lo.x) core[a] = x.inv(Vec3((lo.x + hi.x) * 0.5f, lo.y + (hi.y - lo.y) * 0.8f, (lo.z + hi.z) * 0.5f)); }      // 沒有骨架的東西（車子、門）原點常常在地上：代表點用外框中間偏上，跟拍的鏡頭才不會看著地面
                head[(size_t)f * F.actors.size() + a] = x.pt(core[a]); }
        }
        if (o.verbose) for (auto& s : S) if (s.cloth && !s.path.empty()) {              // 檢查：同一片布上的兩個點，不該在別的時刻離得很遠
            const size_t n = s.m.p.size(); struct Bad { f32 r; u32 a, b; int f; f32 l0, l1; }; std::vector<Bad> z; for (size_t i = 0; i < s.m.idx.size(); i += 3) for (int e = 0; e < 3; e++) { const u32 x = s.m.idx[i + (size_t)e], y = s.m.idx[i + (size_t)((e + 1) % 3)]; const f32 l0 = dist(s.m.p[x], s.m.p[y]); Bad q{0, x, y, 0, l0, 0}; for (int f = 0; f < N; f += 9) { const f32 l = dist(s.path[(size_t)f * n + x], s.path[(size_t)f * n + y]), r = l / (l0 + 0.004f); if (r > q.r) q.r = r, q.f = f, q.l1 = l; } if (q.r > 2) z.push_back(q); }
            std::sort(z.begin(), z.end(), [](const Bad& a, const Bad& b) { return a.r > b.r; }); printf("    %s/%d：%zu 條邊裡有 %zu 條在別的時刻拉長兩倍以上", F.actors[(size_t)s.actor]->id.c_str(), s.part, s.m.idx.size(), z.size()); for (size_t k = 0; k < mmin<size_t>(4, z.size()); k++) printf("；%u-%u 第 %d 格 %.1f→%.1f mm", z[k].a, z[k].b, z[k].f, z[k].l0 * 1000, z[k].l1 * 1000); printf("\n"); }
        // 有的東西（韁繩）三角形繞的方向和自己的法線相反：畫面上布的法線是照繞的方向算的，反了就會拿到背面的光
        { std::vector<Vec3> p, q; for (auto& s : S) if (s.cloth && !s.path.empty()) { const auto& I = s.mesh().idx; p.resize(s.mesh().p.size()); q.resize(p.size()); put(s, p.data(), q.data()); f64 sum = 0; for (size_t i = 0; i < I.size(); i += 3) sum += dot(cross(p[I[i + 1]] - p[I[i]], p[I[i + 2]] - p[I[i]]), q[I[i]] + q[I[i + 1]] + q[I[i + 2]]); if (sum < 0) for (size_t i = 0; i < s.m.idx.size(); i += 3) std::swap(s.m.idx[i + 1], s.m.idx[i + 2]); } }
        faceOut(S, C.path, NF, o.verbose); tuckUnder(S, F.actors.size(), NF, o.verbose);
        for (auto& s : S) if (on[(size_t)s.actor]) { const size_t n = s.m.p.size(); s.p0 = s.m.p; s.five.resize(n * FIVE); for (size_t i = 0; i < FIVE; i++) std::copy_n(s.path.data() + i * (NF - 1) / (FIVE - 1) * n, n, s.five.data() + i * n); }
    };
    pose(0);
    for (auto& s : S) if (s.rigid >= 0) { f32 lo = 1e9f, hi = 0; for (auto& B : BM) { const f32 d = cbrtf(fabsf(B[s.bone0].det())); lo = mmin(lo, d); hi = mmax(hi, d); } if (hi > 1.02f * lo) steps.notes.push_back(strf("%s 身上有一樣東西會變大變小（%.0f%%～%.0f%%）：大小固定成平均值", F.actors[(size_t)s.actor]->id.c_str(), lo * 100, hi * 100)); }
    if (o.verbose) printf("  %d 格都算過一遍（%.1f 秒）%s\n", N, nowSec() - t2, lot.size() > 1 ? strf("；頂點分 %zu 批", lot.size()).c_str() : "");
    // 五、骨頭：只留用得到的，自己找誰當父骨頭最省
    const f64 t3 = nowSec(); std::vector<u8> used(nb, 0); std::vector<Vec3> mid(nb); std::vector<f32> mw(nb, 0);
    for (auto& s : S) for (size_t v = 0; v < s.m.p.size(); v++) {              // 蒙皮：來源三個頂點的權重合起來，留最重的四根，四捨五入成 1/32
        Skin4 q; if (s.rigid >= 0) { q.j[0] = (u16)s.bone0; q.w[0] = 1; } else if (s.skinned) { std::map<u16, f32> w; const Src& r = s.src[v]; for (int e = 0; e < 3; e++) { const Skin4& k = s.rest->skin[r.v[e]]; for (int g = 0; g < 4; g++) if (k.w[g] > 0) w[k.j[g]] += k.w[g] * r.w[e]; } std::vector<std::pair<f32, u16>> z; for (auto& e : w) z.push_back({e.second, e.first}); std::sort(z.rbegin(), z.rend()); if (z.size() > 4) z.resize(4); f32 t = 0; for (auto& e : z) t += e.first; int left = CAST_WEIGHTS; for (size_t e = 0; e < 4; e++) { q.j[e] = 0; q.w[e] = 0; if (e >= z.size()) continue; const int k = (int)(z[e].first / t * CAST_WEIGHTS + 0.5f); q.j[e] = (u16)(s.bone0 + z[e].second); q.w[e] = (f32)k; left -= k; } q.w[0] += (f32)left; for (f32& e : q.w) e /= CAST_WEIGHTS; } else continue;
        s.m.skin.push_back(q); for (int e = 0; e < 4; e++) if (q.w[e] > 0) { used[q.j[e]] = 1; mid[q.j[e]] += s.m.p[v] * q.w[e]; mw[q.j[e]] += q.w[e]; }
    }
    for (size_t b = 0; b < nb; b++) if (mw[b] > 0) mid[b] = mid[b] / mw[b];
    if (std::find(used.begin(), used.end(), 1) == used.end()) { used.push_back(1); mid.push_back(Vec3()); mw.push_back(1); nb++; for (int f = 0; f < N; f++) BM[(size_t)f].push_back(mat34(C.path[(size_t)f * F.actors.size()])); }      // 全都是布或線：拿第一個角色走路的位置當骨頭
    std::vector<u32> ub; for (u32 b = 0; b < nb; b++) if (used[b]) ub.push_back(b); const size_t U = ub.size(); std::vector<std::vector<Xf>> X(U, std::vector<Xf>(NF)); for (size_t i = 0; i < U; i++) for (size_t f = 0; f < NF; f++) X[i][f] = xfOf(BM[f][ub[i]]);
    // 骨頭 a 掛在 p 底下要花多少：轉得多抖、還剩多少平移（抽 64 組，每組連續三格看加速度）
    auto rough = [&](size_t a, i32 p) {
        const int T = 64; static thread_local std::vector<Xf> L; static thread_local std::vector<Quat> q; L.resize(T * 3); q.resize(T * 3); const Vec3 c0 = mid[ub[a]]; Vec3 c = c0, d; for (int i = 0; i < T; i++) for (int e = 0; e < 3; e++) { const size_t f = (size_t)(i * (N - 3) / T + e); const Xf& x = X[a][f]; L[(size_t)(i * 3 + e)] = p < 0 ? x : inverse(X[(size_t)p][f]) * x; q[(size_t)(i * 3 + e)] = L[(size_t)(i * 3 + e)].q; } const f32 sc = L[0].s; if (p >= 0) pivotOf(L.data(), q.data(), L.size(), sc, c0, c, d);
        f64 s = 0; for (int i = 0; i < T; i++) { Vec3 e[3]; const Xf* r = &L[(size_t)(i * 3)]; for (int k = 0; k < 3; k++) e[k] = r[k].pt(c0) - rot(r[k].q, c0 - c) * sc - d; const Vec3 w = turnLog(conj(r[1].q) * r[0].q) + turnLog(conj(r[1].q) * r[2].q); s += len(e[0] + e[2] - e[1] * 2.0f) + (p < 0 ? 0.0f : 0.25f * mmax(0.0f, len(e[1]) - 0.0005f)) + 0.08f * len(w); } return s / T;
    };
    std::vector<i32> par(U, -1), order; std::vector<f64> best(U); std::vector<u8> in(U, 0); parallelFor(U, [&](size_t a) { best[a] = rough(a, -1) * 1.5; }, 1);
    for (size_t it = 0; it < U; it++) { size_t b = ~(size_t)0; for (size_t a = 0; a < U; a++) if (!in[a] && (b == ~(size_t)0 || best[a] < best[b])) b = a; in[b] = 1; order.push_back((i32)b); parallelFor(U, [&](size_t a) { if (in[a]) return; const f64 c = rough(a, (i32)b); if (c < best[a]) best[a] = c, par[a] = (i32)b; }, 1); }
    std::vector<i32> to(U); for (size_t i = 0; i < U; i++) to[(size_t)order[i]] = (i32)i; std::vector<i32> remap(nb, -1); for (size_t i = 0; i < U; i++) remap[ub[i]] = to[i]; for (auto& s : S) for (auto& k : s.m.skin) for (int e = 0; e < 4; e++) k.j[e] = k.w[e] > 0 ? (u16)remap[k.j[e]] : 0;
    C.bones.resize(U); C.track.resize(U); C.turn.assign(NF * U, Quat()); C.slide.assign(NF * U, Vec3()); std::vector<f32> reach(U, 0.05f);
    // 每根骨頭帶著多遠的東西跑（含子骨頭帶的）：轉錯一點點，最遠的地方差多少
    { std::vector<Vec3> w0(U); for (size_t i = 0; i < U; i++) w0[i] = X[(size_t)order[i]][0].pt(mid[ub[(size_t)order[i]]]); auto grow = [&](i32 b, Vec3 p) { while (b >= 0) { reach[(size_t)b] = mmax(reach[(size_t)b], dist(p, w0[(size_t)b])); const i32 q = par[(size_t)order[(size_t)b]]; b = q < 0 ? -1 : to[(size_t)q]; } }; for (auto& s : S) if (s.skinned) for (size_t v = 0; v < s.m.p.size(); v++) for (int e = 0; e < 4; e++) if (s.m.skin[v].w[e] > 0) grow(s.m.skin[v].j[e], s.first[v]); }
    std::vector<Xf> D(NF * U); f64 worst = 0; int nw[3] = {0, 0, 0}, ns = 0;      // D：解開後的骨頭（x → p + 轉 x × s），子骨頭照它算
    for (size_t i = 0; i < U; i++) {
        const size_t a = (size_t)order[i]; CastBone& B = C.bones[i]; BoneTrack& T = C.track[i]; B.parent = par[a] < 0 ? -1 : to[(size_t)par[a]]; f64 ls = 0; for (size_t f = 0; f < NF; f++) ls += log(X[a][f].s / (B.parent < 0 ? 1 : D[f * U + (size_t)B.parent].s)); B.s = (f32)exp(ls / N);
        std::vector<Xf> L(NF); for (size_t f = 0; f < NF; f++) L[f] = B.parent < 0 ? X[a][f] : inverse(D[f * U + (size_t)B.parent]) * X[a][f]; Quat mean(0, 0, 0, 0); for (size_t f = 0; f < NF; f++) { if (f && dot(L[f].q, L[f - 1].q) < 0) L[f].q = {-L[f].q.x, -L[f].q.y, -L[f].q.z, -L[f].q.w}; mean = {mean.x + L[f].q.x, mean.y + L[f].q.y, mean.z + L[f].q.z, mean.w + L[f].q.w}; } mean = norm(mean); T.mean = mean;
        const f32 st = 0.0007f / reach[i]; std::vector<f32> v(NF * 4); f32 big = 0; for (size_t f = 0; f < NF; f++) { const Vec3 r = turnLog(conj(mean) * L[f].q); v[f * 4] = r.x; v[f * 4 + 1] = r.y; v[f * 4 + 2] = r.z; big = mmax(big, len(r)); }
        T.way = big < st * 0.5f ? 0 : big < 2.5f ? 1 : 2; if (T.way == 2) for (size_t f = 0; f < NF; f++) { v[f * 4] = L[f].q.x; v[f * 4 + 1] = L[f].q.y; v[f * 4 + 2] = L[f].q.z; v[f * 4 + 3] = L[f].q.w; } if (T.way) for (u32 e = 0; e < T.way + 2; e++) { T.a[e] = trackOf(&v[e], N, 4, T.way == 2 ? st * 0.5f : st); trackTo(T.a[e], &v[e], N, 4); } nw[T.way]++;
        std::vector<Quat> q(NF); for (size_t f = 0; f < NF; f++) { const f32* x = &v[f * 4]; q[f] = T.way == 0 ? mean : T.way == 1 ? norm(mean * turnExp(Vec3(x[0], x[1], x[2]))) : norm(Quat(x[0], x[1], x[2], x[3])); }
        // 繞哪一點轉：讓「剩下的平移」最小。x_p = d + e + 轉 (x − c) s，在中心 c0 上要對得起來
        const Vec3 c0 = mid[ub[a]]; Vec3 c = c0, d; if (B.parent >= 0) pivotOf(L.data(), q.data(), NF, B.s, c0, c, d);
        f32 far = 0; for (size_t f = 0; f < NF; f++) { const Vec3 e = L[f].pt(c0) - rot(q[f], c0 - c) * B.s - d; v[f * 4] = e.x; v[f * 4 + 1] = e.y; v[f * 4 + 2] = e.z; far = mmax(far, len(e)); } B.c = c; B.d = d; B.slide = B.parent < 0 || far > 0.0008f; if (B.slide) { ns++; for (int e = 0; e < 3; e++) { T.e[e] = trackOf(&v[(size_t)e], N, 4, 0.0007f); trackTo(T.e[e], &v[(size_t)e], N, 4); } }
        for (size_t f = 0; f < NF; f++) { C.turn[f * U + i] = q[f]; const Vec3 e = B.slide ? Vec3(v[f * 4], v[f * 4 + 1], v[f * 4 + 2]) : Vec3(); C.slide[f * U + i] = e; Xf w(d + e - rot(q[f], c) * B.s, q[f], B.s); if (B.parent >= 0) { const Xf& p = D[f * U + (size_t)B.parent]; w = Xf(p.pt(w.p), norm(p.q * w.q), p.s * w.s); } D[f * U + i] = w; if (f % 7 == 0) worst = mmax(worst, (f64)dist(w.pt(c0), X[a][f].pt(c0))); }
    }
    if (o.verbose) { int roots = 0; for (auto& b : C.bones) roots += b.parent < 0; printf("  骨頭 %zu → %zu 根（%d 根直接掛在世界）：不轉 %d、轉 %d、大轉 %d、會滑 %d；最多差 %.2f mm（%.1f 秒）\n", nb, U, roots, nw[0], nw[1], nw[2], ns, worst * 1000, nowSec() - t3); }
    // 六、變形：換到骨頭的座標之後，剩下的動作用主成分表示
    const f64 t4 = nowSec(); struct Grp { std::vector<std::pair<Surf*, std::vector<u32>>> s; Tress* h = nullptr; std::vector<Vec3> r; std::vector<f32> w; std::vector<Vec3> mu; size_t n = 0; f32 tol = 0.0004f, rate = 0, qstep = 0; int K = 12; u32 comp = 0, comps = 0; i32 bone = -1; std::vector<f32> basis; const char* what = ""; std::vector<Track> curve; };
    std::vector<std::vector<f32>> near(F.actors.size(), std::vector<f32>(NF, 1)); for (size_t a = 0; a < near.size(); a++) for (size_t f = 0; f < NF; f++) { const Camera c = F.camera(timeOf((int)f)); near[a][f] = mclamp(540 / tanf(c.fovy * DEG * 0.5f) / mmax(0.3f, dist(c.pos, head[f * F.actors.size() + a])) / 400, 1.0f, 3.0f); }      // 特寫的時候差一公分很明顯，遠遠的看不出來
    std::vector<Mat34> DM(NF * U); for (size_t k = 0; k < NF * U; k++) DM[k] = mat34(D[k]);
    auto calm = [&](const Vec3* P, size_t n) { size_t bi = 0; f64 bv = 1e300; const size_t sk = 1 + n / 200; std::vector<f64> cost(U); parallelFor(U, [&](size_t b) { f64 v = 0; for (size_t i = 0; i < n; i += sk) { Vec3 mu; f64 q = 0; int m = 0; for (size_t f = 0; f < NF; f += 5) { const Vec3 x = D[f * U + b].inv(P[f * n + i]) * D[f * U + b].s; mu += x; q += len2(x); m++; } mu = mu / (f32)m; v += q / m - len2(mu); } cost[b] = v; }, 1); for (size_t b = 0; b < U; b++) if (cost[b] < bv) bv = cost[b], bi = b; return (i32)bi; };      // 在哪根骨頭的座標裡變化最小
    // 每點的份量：面積 × 看得到多少 × 鏡頭最近時有多近。誤差的單位是「1080p 畫面上一個像素」的 1/400（near 已經乘進去）
    auto weigh = [&](const Surf& s) { const size_t n = s.m.p.size(); std::vector<f32> w(n, 1e-7f); for (size_t i = 0; i < s.m.idx.size(); i += 3) { const u32* t = &s.m.idx[i]; const f32 A = len(cross(s.path[t[1]] - s.path[t[0]], s.path[t[2]] - s.path[t[0]])) / 6; for (int q = 0; q < 3; q++) w[t[q]] += A; } if (s.cloth) for (size_t v = 0; v < n; v++) { const Src& r = s.src[v]; w[v] *= (s.imp[r.v[0]] * r.w[0] + s.imp[r.v[1]] * r.w[1] + s.imp[r.v[2]] * r.w[2]) / o.cloth; } return w; };
    std::vector<Grp> kind[3];                                                 // 表情、布、頭髮：曲線照這個先後排
    auto melt = [&](size_t b) {
    std::vector<u8> on(F.actors.size(), 0); for (size_t a : lot[b]) on[a] = 1; std::vector<Grp> G; std::vector<int> of; for (size_t a : lot[b]) { Grp g; g.what = "表情"; g.K = 16; g.tol = 0.0002f; g.qstep = o.faceStep; for (auto& s : S) if (s.actor == (int)a && !s.cloth && !s.m.p.empty() && s.rigid < 0) g.s.push_back({&s, {}}); if (!g.s.empty()) G.push_back(std::move(g)), of.push_back(0); }
    for (auto& s : S) if (on[(size_t)s.actor] && s.cloth && !s.m.p.empty()) {
        // 細長的東西（韁繩、綁帶）：只有幾公釐厚，兩面各差一點點就忽粗忽細，側著看會斷掉。誤差算得重，格子也細
        f32 A = 0; Box3 bb; for (size_t i = 0; i < s.m.idx.size(); i += 3) { const u32* t = &s.m.idx[i]; A += len(cross(s.path[t[1]] - s.path[t[0]], s.path[t[2]] - s.path[t[0]])) / 2; } for (size_t v = 0; v < s.m.p.size(); v++) bb.add(s.path[v]); const f32 full = A / mmax(1e-6f, len2(bb.hi - bb.lo)), thin = mclamp(0.25f / mmax(1e-6f, full), 1.0f, 6.0f); if (o.verbose) printf("  布（%s/%d）：面積 %.2f m²、只有外框的 %.2f，份量 ×%.1f\n", F.actors[(size_t)s.actor]->id.c_str(), s.part, A, full, thin);
        s.m.skin.assign(s.m.p.size(), Skin4()); for (auto& b : bandsOf(s, NF, weigh(s), mmax((size_t)1, (s.m.p.size() + (size_t)o.band / 2) / (size_t)o.band))) { Grp g; g.what = "布"; g.K = o.comps; g.rate = o.clothRate / sq(thin); g.qstep = o.clothStep / mmin(thin, 3.0f); g.s.push_back({&s, std::move(b)}); G.push_back(std::move(g)); of.push_back(1); } }
    for (auto& h : H) if (on[(size_t)h.actor]) { Grp g; g.h = &h; g.what = "頭髮"; g.K = o.hairComps; g.tol = 0.0015f; g.qstep = o.hairStep; G.push_back(std::move(g)); of.push_back(2); }
    for (auto& g : G) {
        // 每個頂點每一格在骨頭座標裡的位置
        for (auto& e : g.s) {
            Surf& s = *e.first; const size_t n = s.m.p.size(); std::vector<u32> L = std::move(e.second); e.second.clear(); if (!s.cloth) for (u32 v = 0; v < (u32)n; v++) L.push_back(v); const size_t l = L.size();
            if (s.cloth) { std::vector<Vec3> sub(l * NF); for (size_t f = 0; f < NF; f++) for (size_t k = 0; k < l; k++) sub[f * l + k] = s.path[f * n + L[k]]; Skin4 k; k.j[0] = (u16)calm(sub.data(), l); for (u32 v : L) s.m.skin[v] = k; }
            std::vector<Vec3> R(l * NF), mu(l); parallelFor(NF, [&](size_t f) { for (size_t i = 0; i < l; i++) { const u32 v = L[i]; const Skin4& k = s.m.skin[v]; Mat34 m; for (auto& r : m.m) for (f32& x : r) x = 0; for (int q = 0; q < 4; q++) if (k.w[q] > 0) { const Mat34& d = DM[f * U + k.j[q]]; for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) m.m[r][c] += d.m[r][c] * k.w[q]; } const Vec3 x = m.col(0), y = m.col(1), z = m.col(2), p = s.path[f * n + v] - m.col(3); const f32 dt = dot(x, cross(y, z)); R[f * l + i] = fabsf(dt) > 1e-9f ? Vec3(dot(p, cross(y, z)), dot(p, cross(z, x)), dot(p, cross(x, y))) / dt : s.m.p[v]; } }, 8);
            for (size_t f = 0; f < NF; f++) for (size_t i = 0; i < l; i++) mu[i] += R[f * l + i] / (f32)N; std::vector<f32> dev(l, 0), mx(l, 0);
            if (!s.cloth) for (auto& t : s.twin) { const u32 a = t.first, b = t.second; for (size_t f = 0; f < NF; f++) { Vec3 &x = R[f * l + a], &y = R[f * l + b]; const Vec3 d = (x - mu[a] + y - mu[b]) * 0.5f; x = mu[a] + d; y = mu[b] + d; } }      // 一根睫毛的左右兩邊一起動：不然各自四捨五入，粗細會跳
            for (size_t f = 0; f < NF; f++) for (size_t i = 0; i < l; i++) { const f32 d = len2(R[f * l + i] - mu[i]); dev[i] += d / (f32)N; mx[i] = mmax(mx[i], d); } const std::vector<f32> wt = weigh(s); std::vector<u32> pk;
            for (size_t i = 0; i < l; i++) { s.m.p[L[i]] = mu[i]; if (s.cloth || dev[i] > sq(0.0004f) || mx[i] > sq(0.0016f)) e.second.push_back(L[i]), pk.push_back((u32)i); } const size_t m = pk.size(); if (!m) continue; std::vector<Vec3> r((g.n + m) * NF); for (size_t f = 0; f < NF; f++) { if (g.n) memcpy((void*)&r[f * (g.n + m)], &g.r[f * g.n], g.n * sizeof(Vec3)); for (size_t k = 0; k < m; k++) r[f * (g.n + m) + g.n + k] = R[f * l + pk[k]] - mu[pk[k]]; } g.r.swap(r); for (u32 v : e.second) g.w.push_back(wt[v]); g.n += m;
        }
        if (g.h) { Tress& h = *g.h; g.n = h.n; g.bone = calm(h.path.data(), h.n); g.r.resize(h.n * NF); g.mu.assign(h.n, Vec3()); for (size_t f = 0; f < NF; f++) for (size_t v = 0; v < h.n; v++) g.r[f * h.n + v] = D[f * U + (size_t)g.bone].inv(h.path[f * h.n + v]); for (size_t f = 0; f < NF; f++) for (size_t v = 0; v < h.n; v++) g.mu[v] += g.r[f * h.n + v] / (f32)N; for (size_t f = 0; f < NF; f++) for (size_t v = 0; v < h.n; v++) g.r[f * h.n + v] -= g.mu[v]; g.w.assign(h.n, 1); }
        if (!g.n) continue; const size_t n = g.n; const std::vector<f32>& tw = near[(size_t)(g.h ? g.h->actor : g.s[0].first->actor)]; std::vector<f64> K(NF * NF), ev; f64 W = 0, tot = 0; for (f32 w : g.w) W += w; parallelFor(NF, [&](size_t a) { for (size_t b = 0; b <= a; b++) { const Vec3 *x = &g.r[a * n], *y = &g.r[b * n]; f64 q = 0; for (size_t v = 0; v < n; v++) q += (f64)dot(x[v], y[v]) * g.w[v]; K[a * NF + b] = q * tw[a] * tw[b]; } }, 4); for (size_t a = 0; a < NF; a++) { tot += K[a * NF + a]; for (size_t b = 0; b < a; b++) K[b * NF + a] = K[a * NF + b]; }
        symEig(N, K, ev); std::vector<int> by(NF); for (int i = 0; i < N; i++) by[(size_t)i] = i; std::sort(by.begin(), by.end(), [&](int a, int b) { return ev[(size_t)a] > ev[(size_t)b]; }); f64 left = tot; int k = 0; const f64 bits = (f64)n * 3 * 1.05 + (f64)N * 3.2; while (k < g.K && k < N && (g.rate > 0 ? ev[(size_t)by[(size_t)k]] / N * 160000 > g.rate * bits || !k : left > sq((f64)g.tol) * W * N)) left -= ev[(size_t)by[(size_t)k++]]; g.comps = (u32)k; g.basis.assign((size_t)k * n * 3, 0);
        std::vector<Track> tk((size_t)k); parallelFor((size_t)k, [&](size_t q) { const f64 sN = sqrt((f64)N); std::vector<f32> c(NF); for (size_t f = 0; f < NF; f++) c[f] = (f32)(K[f * NF + (size_t)by[q]] * sN) / tw[f]; f64 cc = 0; for (f32 x : c) cc += sq((f64)x); const f32 one = (f32)sqrt(cc / N + 1e-18); f32* B = &g.basis[q * n * 3]; for (size_t f = 0; f < NF; f++) { const f32 z = c[f] * sq(tw[f]) * one / (f32)N; c[f] /= one; const f32* r = &g.r[f * n].x; for (size_t v = 0; v < n * 3; v++) B[v] += z * r[v]; } f64 e = 0; for (size_t v = 0; v < n * 3; v++) e += sq((f64)B[v]) * g.w[v / 3]; tk[q] = trackOf(c.data(), N, 1, mclamp((f32)(g.qstep * 0.5 / sqrt(e / W + 1e-18)), 0.002f, 1.0f)); }, 1);
        g.curve = std::move(tk); g.r = {}; if (o.verbose) { printf("  %s（%s", g.what, F.actors[(size_t)(g.h ? g.h->actor : g.s[0].first->actor)]->id.c_str()); if (!g.h) printf("/%d", g.s[0].first->part); printf("）：%zu 點、變化 %.1f mm → %d 條曲線，差 %.2f 像素\n", n, sqrt(tot / W / N) * 1000, k, sqrt(mmax(0.0, left) / W / N) * 400); }
    }
    for (size_t i = 0; i < G.size(); i++) kind[of[i]].push_back(std::move(G[i]));
    for (auto& s : S) if (on[(size_t)s.actor]) s.path = {};
    for (auto& h : H) if (on[(size_t)h.actor]) { h.path = {}; h.root = std::vector<HairRootGpu>(h.root.begin() + (std::ptrdiff_t)(NF / 2 * h.d->guides), h.root.begin() + (std::ptrdiff_t)((NF / 2 + 1) * h.d->guides)); }
    };
    melt(0); for (size_t b = 1; b < lot.size(); b++) { pose(b); melt(b); } outward(S, o.verbose); aim(S); for (auto& s : S) if (s.skinned) for (u32 k = 0; k < (u32)mmin(s.mats->size(), (size_t)256); k++) if (u32& f = mats[s.mat - o.matBase + k].flags; f & 1) f |= 2;
    std::vector<Grp> G; for (auto& k : kind) for (auto& g : k) { g.comp = (u32)C.curve.size(); for (auto& t : g.curve) C.curve.push_back(std::move(t)); G.push_back(std::move(g)); }
    // 七、收成資料
    std::vector<Surf*> partOf; std::vector<const Tress*> tressOf;
    auto stepOf = [](u32 k) { return k == K_COAT || k == K_HAIR ? 1.0f / 31 : k == K_EYE ? 1.0f / 200 : k == K_CLOTH ? 0.002f : k == K_WOOD || k == K_LEAF || k == K_GRASS ? 1.0f / 127 : 0.0f; };
    for (auto& s : S) {
        if (s.m.p.empty()) continue; CastPart P; P.actor = s.actor; P.mat = s.mat; P.cloth = (u8)(s.cloth ? 1 + s.wraps : 0); for (auto& m : *s.mats) P.uvStep.push_back(stepOf(m.kind)); { bool other = false; for (u32 x : s.m.aux) other |= s.kind(x & 255) != K_HAIR; if (other) for (size_t k = 0; k < mmin<size_t>(32, s.mats->size()); k++) if ((*s.mats)[k].kind == K_HAIR) P.thin |= 1u << k; } const size_t n = s.m.p.size(); std::vector<u32> mv; f32 qstep = 1; for (auto& g : G) { size_t k = 0; for (auto& e : g.s) { const size_t m = e.second.size(); if (e.first == &s && m) { P.band.push_back({(u32)mv.size(), (u32)m, g.comp, g.comps}); mv.insert(mv.end(), e.second.begin(), e.second.end()); for (u32 q = 0; q < g.comps; q++) { const f32* x = &g.basis[(q * g.n + k) * 3]; P.basis.insert(P.basis.end(), x, x + m * 3); } qstep = g.qstep; } k += m; } }
        std::vector<u32> nw2(n, ~0u); u32 c = 0; for (u32 v : mv) nw2[v] = c++; P.moving = c; for (u32& v : nw2) if (v == ~0u) v = c++; Mesh& R = P.mesh; R.p.resize(n); R.n.resize(n); R.c.resize(n); R.aux.resize(n); R.uv.resize(n); R.skin.resize(n); for (size_t v = 0; v < n; v++) { const u32 q = nw2[v]; R.p[q] = s.m.p[v]; R.n[q] = s.m.n[v]; R.c[q] = s.m.c[v]; R.aux[q] = s.m.aux[v]; R.uv[q] = s.m.uv[v]; R.skin[q] = s.m.skin[v]; } for (u32 v : s.m.idx) R.idx.push_back(nw2[v]); { std::vector<Src> q(n), j(n * JIT); for (size_t v = 0; v < n; v++) { q[nw2[v]] = s.src[v]; std::copy_n(&s.jit[v * JIT], JIT, &j[nw2[v] * JIT]); } s.src.swap(q); s.jit.swap(j); if (!s.flip.empty()) { std::vector<u8> z(n); for (size_t v = 0; v < n; v++) z[nw2[v]] = s.flip[v]; s.flip.swap(z); } } partOf.push_back(&s);
        steps.part.push_back(qstep); if (s.cloth) { std::vector<Vec3> q(n); for (size_t i = 0; i < R.idx.size(); i += 3) { const u32* t = &R.idx[i]; const Vec3 m = cross(R.p[t[1]] - R.p[t[0]], R.p[t[2]] - R.p[t[0]]); for (int e = 0; e < 3; e++) q[t[e]] += m; } for (size_t v = 0; v < n; v++) R.n[v] = norm(q[v]); }
        P.ready(); C.parts.push_back(std::move(P));
    }
    for (auto& g : G) if (g.h) {
        const Tress& h = *g.h; const HairDesc& d = *h.d; CastHair Q; Q.actor = h.actor; Q.mat = h.mat + d.mat; Q.mat2 = h.mat + d.mat2; Q.comp = g.comp; Q.comps = g.comps; Q.pts = d.pts; Q.segs = d.segs; Q.bone = (u32)g.bone; Q.clump = d.clump; Q.waveLen = d.waveLen; Q.width = d.width; Q.taper = d.taper; Q.rest = g.mu; Q.basis = g.basis; Q.count = (u32)d.strands.size();
        const size_t f0 = NF / 2; std::vector<Quat> gq(d.guides); for (u32 k = 0; k < d.guides; k++) { const HairRootGpu& r = h.root[k]; const Quat b = conj(D[f0 * U + (size_t)g.bone].q); Q.n.push_back(norm(rot(b, r.n))); Q.len.push_back(r.len); gq[k] = norm(b * r.q); }
        // 頭皮上撒點長出來的？（權重照「離三根引導髮多近」算得回來）
        const size_t ns = d.strands.size(); std::vector<Vec3> rt(ns); f64 miss[2] = {0, 0}, k1 = 0, k2 = 0; for (size_t i = 0; i < ns; i++) { const auto& s = d.strands[i]; Vec3 G3[3], p = rot(gq[s.g[0]], s.off); for (int e = 0; e < 3; e++) { G3[e] = g.mu[(size_t)s.g[e] * d.pts]; p += G3[e] * s.w[e]; } rt[i] = p; for (int z = 0; z < 2; z++) { f32 w[3], t = 0; for (int e = 0; e < 3; e++) { w[e] = hairPull(len2(p - G3[e]), z && s.rnd <= 255); t += w[e]; } for (int e = 0; e < 3; e++) miss[z] += fabsf(w[e] / t - s.w[e]); } const Vec3 N = Q.n[s.g[0]], v = p - G3[0]; const f32 c = dot(v, N), r2 = len2(v) - c * c; k1 -= (f64)c * r2; k2 += (f64)r2 * r2; }
        const int tight = miss[1] < miss[0]; const f64 bad = miss[tight]; const bool real = bad / (f64)ns < 0.08; std::vector<u32> pick(ns); for (u32 i = 0; i < (u32)ns; i++) pick[i] = i; if (real) { std::sort(pick.begin(), pick.end(), [](u32 a, u32 b) { const u32 x = hash32(a * 11 + 3), y = hash32(b * 11 + 3); return x != y ? x < y : a < b; }); size_t left[2] = {(size_t)o.seeds, (size_t)o.beardSeeds}, all[2] = {0, 0}; std::vector<u32> some; for (u32 i : pick) { const int c = d.strands[i].rnd > 255; all[c]++; if (left[c]) left[c]--, some.push_back(i); } pick.swap(some); Q.beard = (f32)all[1] / (f32)ns; Q.pull = 1 + (u32)tight; Q.bulge = (f32)(k1 / mmax(1e-12, k2)); f64 s = 0; const size_t K = mmin((size_t)400, pick.size()); for (size_t i = 0; i < K; i++) { f32 m = 1; for (u32 j : pick) if (j != pick[i]) m = mmin(m, len2(rt[j] - rt[pick[i]])); s += sqrtf(m); } Q.spread = (f32)(s / (f64)K * 0.8); }
        std::map<std::array<u32, 4>, std::vector<u32>> tf; for (u32 i : pick) { const auto& s = d.strands[i]; tf[{s.g[0], s.g[1], s.g[2], (u32)(s.rnd > 255)}].push_back(i); } if (real) for (auto& e : tf) for (u32 i : e.second) Q.seed.push_back(rt[i]);
        if (o.verbose) printf("  頭髮 %s：權重差 %.3f → %s；頭皮彎 %.1f、髮根 %zu 個、間距 %.1f mm\n", F.actors[(size_t)h.actor]->id.c_str(), bad / (f64)ns, real ? "存髮根" : "照分布擲", Q.bulge, Q.seed.size(), Q.spread * 1000);
        std::vector<f32> q[8]; for (auto& s : d.strands) { const Vec3 off = rot(gq[s.g[0]], s.off); const f32 v[8] = {s.w[1], s.w[1] > 1e-4f ? s.w[2] / s.w[1] : 0, off.x, off.y, off.z, s.len, s.wave, s.fz}; for (int e = 0; e < 8; e++) q[e].push_back(v[e]); }
        for (int e = 0; e < 8; e++) { std::sort(q[e].begin(), q[e].end()); for (int i = 0; i < 17; i++) Q.q[e][i] = q[e][(size_t)(mclamp((f32)i / 16, 0.003f, 0.997f) * (f32)(q[e].size() - 1))]; } for (auto& e : tf) Q.tuft.push_back({{e.first[0], e.first[1], e.first[2]}, (u32)e.second.size(), e.first[3] != 0}); steps.hair.push_back(g.qstep); tressOf.push_back(&h); C.hairs.push_back(std::move(Q));
    }
    for (size_t a = 0; a < F.actors.size(); a++) { CastActor q; q.id = F.actors[a]->id; std::vector<Vec3> p(NF); for (size_t f = 0; f < NF; f++) p[f] = head[f * F.actors.size() + a]; q.bone = calm(p.data(), 1); for (size_t f = 0; f < NF; f++) q.at += D[f * U + (size_t)q.bone].inv(p[f]) / (f32)N; C.actors.push_back(q); }
    C.solve();
    if (o.probe && !light()) return false; if (rig && o.probe && !bakeGlow(F, C, *rig, partOf, tressOf, put, o)) return false;      // 八、身上的光
    if (o.verbose) printf("  變形和光 %.1f 秒；人物全部 %.1f 秒\n", nowSec() - t4, nowSec() - t0);
    return true;
}

}  // namespace i2m
