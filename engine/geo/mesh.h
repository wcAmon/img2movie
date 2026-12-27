// 三角網格與基本形狀。所有模型——石頭、樹葉、皮膚、布——最後都是這個東西。
#pragma once
#include <unordered_map>

#include "../core/math.h"

namespace i2m {

// 頂點顏色：rgb 是「螢幕色」編碼（著色器會轉回線性），a 是材質自己定義的參數（多半是「苔／髒」的量）
inline u32 packRgba(Vec3 lin, f32 a = 0) {
    auto e = [](f32 x) { return (u32)mclamp(linToSrgb(msat(x)) * 255 + 0.5f, 0.0f, 255.0f); };
    return e(lin.x) | e(lin.y) << 8 | e(lin.z) << 16 | (u32)(msat(a) * 255 + 0.5f) << 24;
}
inline Vec3 unpackRgb(u32 c) { return {srgbToLin((c & 255) / 255.0f), srgbToLin(((c >> 8) & 255) / 255.0f), srgbToLin(((c >> 16) & 255) / 255.0f)}; }
// aux：材質槽（加上實例的 matBase 就是材質編號）＋三個自由參數
inline u32 packAux(u32 mat, f32 a = 0, f32 b = 0, f32 c = 0) { return (mat & 255) | (u32)(msat(a) * 255 + 0.5f) << 8 | (u32)(msat(b) * 255 + 0.5f) << 16 | (u32)(msat(c) * 255 + 0.5f) << 24; }
// 單位向量 ↔ 兩個數（八面體映射）；頭髮與毛皮把「順毛的方向」存在 uv
Vec2 octEnc(Vec3 n);
Vec3 octDec(Vec2 e);

struct Skin4 { u16 j[4] = {0, 0, 0, 0}; f32 w[4] = {1, 0, 0, 0}; };

struct Mesh {
    std::vector<Vec3> p, n;
    std::vector<u32> c, aux;
    std::vector<Vec2> uv;
    std::vector<u32> idx;
    std::vector<Skin4> skin;                                // 空的＝沒有蒙皮

    size_t verts() const { return p.size(); }
    size_t tris() const { return idx.size() / 3; }
    u32 vert(Vec3 P, Vec3 N, Vec2 UV = Vec2(), u32 C = 0x00ffffff, u32 A = 0) { p.push_back(P); n.push_back(N); uv.push_back(UV); c.push_back(C); aux.push_back(A); return (u32)p.size() - 1; }
    void tri(u32 a, u32 b, u32 d) { idx.push_back(a); idx.push_back(b); idx.push_back(d); }
    void quad(u32 a, u32 b, u32 d, u32 e) { tri(a, b, d); tri(a, d, e); }
    void append(const Mesh& o, const Mat34& m = Mat34());
    void append(const Mesh& o, const Mat34& m, u32 mat);    // 換成指定的材質槽
    void transform(const Mat34& m);
    void setMat(u32 mat) { for (auto& a : aux) a = (a & ~255u) | (mat & 255); }
    void setColor(Vec3 lin, f32 a = 0) { u32 v = packRgba(lin, a); for (auto& x : c) x = v; }
    void smoothNormals();                                   // 面積加權的平滑法線（依索引共用的頂點）
    void flatShade(f32 deg = 30);                           // 夾角超過 deg 的邊切開
    void weld(f32 eps = 1e-5f);                             // 合併位置相同的頂點（法線重算）
    void flip();
    void compact();                                         // 丟掉沒有用到的頂點
    void removeTris(const std::function<bool(Vec3 centroid, Vec3 normal)>& kill);
    Box3 bounds() const;
};

// ── 基本形狀（中心在原點，除非另外說明） ──
Mesh mkBox(Vec3 size);
Mesh mkSphere(f32 r, int seg = 24, int rings = 12);
Mesh mkEllipsoid(Vec3 r, int seg = 24, int rings = 12);
Mesh mkGrid(f32 w, f32 d, int nx, int nz);                  // 平躺在 y=0，法線朝上
Mesh mkLathe(const std::vector<Vec2>& prof, int seg, f32 a0 = 0, f32 a1 = TAU);        // prof：(半徑, 高)，由下往上
// 沿曲線的管子：每個點自己的半徑；side＝幾邊形；frames 用平行移動避免扭轉。uv＝(繞一圈 0..1, 沿長度的公尺)
Mesh mkTube(const std::vector<Vec3>& path, const std::vector<f32>& rad, int side, bool cap = true, f32 flatten = 1, Vec3 upHint = Vec3());
// 沿曲線掃出一個截面（截面在 (側, 上) 平面，逆時針）；up 決定截面怎麼立著
Mesh mkSweep(const std::vector<Vec3>& path, const std::vector<Vec2>& section, bool closedSection, Vec3 up, bool cap = true);
Mesh mkExtrude(const std::vector<Vec2>& poly, f32 depth);   // xy 平面的多邊形往 z 擠出（可以是凹的）
std::vector<u32> triangulate(const std::vector<Vec2>& poly);   // 耳切法

// ── CPU 射線查詢 ──
struct Hit { f32 t = 1e30f; u32 tri = ~0u; f32 u = 0, v = 0; bool ok() const { return tri != ~0u; } };
struct Bvh {
    struct Node { Vec3 lo; u32 left; Vec3 hi; u32 count; };
    std::vector<Node> nodes;
    std::vector<u32> order;
    std::vector<Vec3> tv;                                   // 每個三角形三個頂點，已經照 order 排好
    void build(const Mesh& m);
    void build(const std::vector<Vec3>& p, const std::vector<u32>& idx);
    Hit ray(Vec3 o, Vec3 d, f32 tmax = 1e30f) const;
    f32 closest(Vec3 p, f32 maxD, Vec3* q, Vec3* n, u32* tri = nullptr) const;     // 回傳距離；沒有就回 maxD
    bool empty() const { return nodes.empty(); }
    Vec3 triN(u32 orderedTri) const { return norm(cross(tv[orderedTri * 3 + 1] - tv[orderedTri * 3], tv[orderedTri * 3 + 2] - tv[orderedTri * 3])); }
};

// 髮絲的根離引導髮的根多遠（距離的平方）→ 跟著它幾分。tight：短髮多半跟著最近的那一根，才會一撮一撮的。影片和瀏覽器都用這一條
inline f32 hairPull(f32 d2, bool tight) { return tight ? 1 / sq(d2 + 1.5e-5f) : 1 / (d2 + 4e-5f); }
}  // namespace i2m
