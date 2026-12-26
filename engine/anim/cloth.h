// 布：質點＋距離約束（XPBD，小步長）。裁片用格子描述（可以挖掉一部分、把兩條邊縫起來），
// 碰撞對象是跟著骨頭走的圓錐膠囊和軀幹的距離場，布和布之間用格子雜湊互推。
// 整段先算完存成逐格快取；算圖時再細分成平滑的表面。
#pragma once
#include "rig.h"

namespace i2m {
struct ClothCollider { int bone; Vec3 a, b; f32 ra, rb; };                    // 靜止姿勢的模型座標
struct ClothPiece {
    std::string name; u32 mat = 0; size_t v0 = 0, vn = 0; std::vector<u32> tri; std::vector<Vec2> uv; int subdiv = 1; f32 drag = 4; int under = -1, nu = 0, nv = 0;      // under：哪一片布一定在它裡面（圍著身體的那一片；用有正負號的距離分裡外）
    // 細分的權重：細頂點＝粗頂點的加權和
    std::vector<u32> so, si; std::vector<f32> sw; Mesh out;                   // out：細分後的拓樸（uv、顏色、材質）
};
struct Cloth {
    struct Dist { u32 a, b; f32 rest, comp; };
    struct Pin { u32 i; int bone; Vec3 at; f32 k; };                          // k＝1 釘死，<1 是彈簧
    struct SkinPin { u32 i; int n; int bone[8]; Vec3 at[8]; f32 w[8]; };      // 釘死在皮膚上：好幾根骨頭各自帶到的位置，加權平均（和蒙皮同一個算法）
    struct Strut { u32 a, b; f32 min; };                                      // 單向撐條：兩點不能靠得比 min 近（布有硬度，不會整段捲成一團）；離遠了不管
    struct Leash { u32 i, to; f32 d; };                                       // 離釘點最遠多遠（布不會被拉長）
    std::vector<Vec3> x; std::vector<f32> w, drag, thick; std::vector<Vec2> pat; std::vector<int> piece; std::vector<u8> nocol;
    std::vector<Dist> dist; std::vector<Pin> pins; std::vector<SkinPin> skinPins; std::vector<Leash> leash; std::vector<Strut> struts; std::vector<ClothPiece> pieces;
    std::vector<ClothCollider> caps; std::function<f32(Vec3)> torso; int hipBone = -1; std::vector<f32> torsoOff;      // torso：軀幹的距離場（靜止座標）；torsoOff：每個質點離身體多遠
    // 軀幹怎麼彎：每個高度上脊椎四節各佔多少（照皮膚的權重）。貼身的衣服照皮膚彎，碰撞的表面就得一起彎，不然腰一扭，裡面那件會從外面那件戳出來
    struct Spine { int bone[4] = {-1, -1, -1, -1}; f32 y0 = 0, h = 0.01f; std::vector<f32> w; void at(f32 y, f32* o) const { const int n = (int)w.size() / 4; const f32 u = mclamp((y - y0) / h, 0.0f, n - 1.001f); const int i = (int)u; for (int k = 0; k < 4; k++) o[k] = mlerp(w[(size_t)(i * 4 + k)], w[(size_t)(i * 4 + 4 + k)], u - i); } } spine;
    std::vector<f32> hold; std::vector<Vec3> holdAt;                          // hold：很弱的力（1/s²），把布拉回剪裁時相對骨盆的位置，免得裙襬一直捲在膝上
    int substeps = 14; f32 gravity = 9.8f, friction = 0.35f, gap = 0.0095f, sc = 1;      // sc：模擬座標 × sc＝世界座標（身高不是預設的時候）

    // 加一片 nu×nv 的格子。pos：初始位置；pattern：裁片座標（公尺，決定原長）；keep：這一格要不要。wrapU：首尾相接。回傳每個格點的質點編號（-1＝沒有）
    std::vector<int> grid(const std::string& name, u32 mat, int nu, int nv, bool wrapU, const std::function<Vec3(int, int)>& pos, const std::function<Vec2(int, int)>& pattern, const std::function<bool(int, int)>& keep, f32 dragK, f32 shear, f32 bend, f32 off, int subdiv, const std::function<f32(int, int, int, int)>& rest = nullptr);      // rest：兩個格點的原長（裁片攤不平的時候用，例如一圈平均放寬的裙子）；不給就用 pattern 的距離
    void sew(int a, int b) { if (a >= 0 && b >= 0) dist.push_back({(u32)a, (u32)b, 0.001f, 0}); }
    // 直的方向每隔 rows 排加一根撐條；ratio(橫向 0–1)：最短可以縮到原長的幾成（0＝這裡不加）
    void stiffen(int piece, int rows, const std::function<f32(f32)>& ratio) { const ClothPiece& c = pieces[(size_t)piece]; for (int k = 3; k + rows < c.nv; k++) for (int i = 0; i < c.nu; i++) { f32 r = ratio((f32)i / (c.nu - 1)); if (r <= 0) continue; u32 a = (u32)(c.v0 + (size_t)(k * c.nu + i)), b = a + (u32)(rows * c.nu); struts.push_back({a, b, len(x[a] - x[b]) * r}); } }
    void finish();                                                            // 著色分批、牽繩、細分權重
    void simulate(const Skeleton& sk, const World& W, const std::function<void(f32, Pose&)>& poseAt, f32 preroll, const std::function<Vec3(f32)>& origin);
    // 快取：每格相對於 origin 的 16 位元座標
    f32 fps = 24, t0 = 0; int frames = 0; std::vector<Vec3> org; std::vector<i16> q; bool save(const std::string& p) const; bool load(const std::string& p, const World& w);
    void sample(f32 t, std::vector<Vec3>& out) const;
    void write(const ClothPiece& pc, const std::vector<Vec3>& pts, SkinOut o) const;
private:
    std::vector<std::vector<Dist>> batch_; std::vector<std::vector<Strut>> sbatch_;
    struct Grid { Vec3 lo; f32 h = 0.01f; int n[3] = {0, 0, 0}; std::vector<f32> d; f32 at(Vec3 p) const; } tg_;                 // 軀幹距離場烘成的格子
};
}  // namespace i2m
