// 減面（給瀏覽器版）：剩下同樣多的三角形，看起來要最像原本。
// 每個頂點記著「原本那一片的形狀、法線、顏色、苔、光怎麼變化」，收合一條邊之後會差多少 × 面積，就是畫面上會錯多少。
// 全場景用同一個交換率（一個三角形值多少誤差），位元組自然花在看得見的地方；石縫雖然細，明暗差很多，所以留得住。
#pragma once
#include <functional>

#include "../geo/mesh.h"

namespace i2m {

struct ReduceOpt {
    f32 rate = 1e-5f;                                                         // 少一個頂點，最多可以換多少誤差（公尺² × 亮度差²）：越大越省
    f32 wPos = 25;                                                            // 位置偏 1 公尺，等於亮度差多少（1/0.04：偏 4 公分＝全黑變全白）
    size_t least = 16;                                                        // 至少留幾個三角形
    bool rim = false;                                                         // 場景用：內部的點可以收到邊緣的點上（邊緣不動），本來就細長的三角形只要沒有變得更扁也可以收。倒圓角的箱子是六張各自的網格在圓角中線相接，不這樣收不掉
    int nrm = -1;                                                             // 屬性裡從第幾個數開始是法線（三個）；有給的話，三角形不可以轉到和法線相反的那一面
};
// p、idx：網格；at：每個頂點 K 個數（最多 32 個；已經乘上各自的重要性），會跟著算出收合後最好的值；tag：不一樣的不能收在一起；imp：每個頂點的重要性（空的＝都是 1）
// hid：埋在土裡、石頭底下，從哪裡都看不到的頂點：那裡的破碎邊緣不必保護
void reduceMesh(std::vector<Vec3>& p, std::vector<u32>& idx, std::vector<f32>& at, int K, std::vector<u32>& tag, const std::vector<f32>& imp, const ReduceOpt& o, const std::vector<u8>& hid = {});

void lookReduce(Mesh& m, f32 rate, const std::vector<u32>& kinds = {}, const std::vector<f32>& imp = {}, f32 paint = 1, const std::vector<u8>& hid = {}, const std::vector<f32>& more = {});      // more：每個頂點另外幾個要顧到的數（烘好的光，已經乘上重要性；最多 13 個）。一般網格：法線、顏色、苔、髒、縫都算進去。kinds：每個材質槽的種類（木頭的紋路、布的平面座標要另外照顧）。imp：每個頂點的重要性；paint：顏色和法線的細節有多要緊（粗的那一份先求形狀對）

// 印刷品、小字的細節比場景裡其他東西細得多：頂點自己帶一個交換率（aux 的最高八位，一格差 2 的 1/6 次方；0＝沒有），減面和打包時位置的格子都照它，在大場景裡才不會糊掉
u32 fineAux(f32 rate);
f32 fineRate(u32 aux, u32 kind);                                              // 沒帶、或這種材質那八位另有用途，就是 0

// 太長的邊對半切，切到每條邊都不超過兩端 lim 的平均：大片的平面才存得下光的變化。imp、hid、lim 跟著長（可以是空的）
// lim 是 COVER 的頂點埋在別的東西裡：只看另一端。more(n)：第 n 個以後是新切出來的，重新量它們的 lim
// bare(a, b)：兩端都是 COVER 的邊，中間有沒有露出來（兩張海報之間的那條牆）；有就切，切到露出來的地方有自己的頂點
constexpr f32 COVER = 1e6f;
void splitLong(Mesh& m, std::vector<f32>& lim, std::vector<f32>& imp, std::vector<u8>& hid, size_t most = 400000, const std::function<void(u32)>& more = nullptr, const std::function<bool(u32, u32)>& bare = nullptr);
// 細的網格上的數搬到粗的：細的每個頂點照它管的面積，分給它落在的那個粗三角形的三個角（只抄最近的一點，會抄到石縫裡的黑）
struct MeshOnto {
    MeshOnto(const Mesh& fine, const Mesh& rough);
    std::vector<Vec3> light(const Vec3* e) const;
private:
    const Mesh &a, &b; std::vector<u32> tri, alone, near; std::vector<Vec3> bar; std::vector<f32> w;
};

// 把整圈都看不到的小破洞補起來（石縫底下、土裡）：洞補了，那一帶才收得掉。新加的頂點接在 hid、imp 後面。回傳補了幾個
size_t closeHoles(Mesh& m, std::vector<u8>& hid, std::vector<f32>& imp, f32 most = 1.5f);

}  // namespace i2m
