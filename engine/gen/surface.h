// 網格的距離場，和「跟著皮膚走」的表面對應。
#pragma once
#include "../geo/sdf.h"

namespace i2m {

// 網格 → 有號距離（外面是正的）。bake 之後查的是格子：表面附近 5 公釐一格、三線性內插，遠處用粗格
struct MeshField {
    std::vector<Vec3> p, n, en; std::vector<u32> idx; Bvh bvh;                // 判內外用的法線：最近的點落在角上用 n（夾角加權），落在邊上用 en（兩側的面加起來；第 3t+k 個是第 t 個三角形第 k 條邊）
    void build(std::vector<Vec3> P, std::vector<u32> I);
    f32 exact(Vec3 x, f32 maxD = 1e9f, u32* tri = nullptr, Vec3* bary = nullptr) const;      // tri、bary：最近的那個三角形（idx 的第幾個）和重心座標
    void bake(f32 h = 0.005f, f32 band = 0.045f, f32 margin = 0.35f);
    f32 operator()(Vec3 x) const;
    size_t bytes() const { return fine.size() * 4 + coarse.size() * 4 + block.size() * 4; }
private:
    static constexpr int B = 8, C = B + 1;                                    // 一塊 8×8×8 格；邊界上的點兩塊都存，查的時候不必跨塊
    Vec3 org; f32 h = 0; int nb[3] = {0, 0, 0}, nc[3] = {0, 0, 0}; std::vector<i32> block; std::vector<f32> fine, coarse;
};
std::vector<Vec3> meshNormals(const std::vector<Vec3>& p, const std::vector<u32>& idx);      // 夾角加權

// 兩個接法相同的網格 a（標準身體）、b（這個人）：a 旁邊的一點，換到 b 的同一塊皮膚旁邊。
// 取附近的一小塊皮膚，每個頂點各自當成剛體把點帶過去，再依遠近加權平均；所以離皮膚多遠會維持住，跨過腋下、胯下時也是慢慢過渡
struct SurfaceWrap {
    void build(const std::vector<Vec3>& a, const std::vector<Vec3>& b, const std::vector<u32>& idx, const std::vector<u8>& group);      // group：每個頂點屬於哪些部位（位元），0＝不當樣本
    Vec3 pt(Vec3 x, u32 allow = 255, Quat* turn = nullptr) const;             // allow：可以跟著哪些部位走
    void apply(Mesh& m, const std::function<u32(Vec3)>& allow) const;         // 位置和法線一起換
    bool empty() const { return s.empty(); }
private:
    struct S { Vec3 a, b; Quat q; f32 w; u32 g; }; std::vector<S> s; std::vector<u32> cell; Vec3 lo; f32 h = 0.02f; int n[3] = {0, 0, 0};
};

}  // namespace i2m
