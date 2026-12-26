// 減面（給瀏覽器版）：剩下同樣多的三角形，看起來要最像原本。
// 每個頂點記著「原本那一片的形狀、法線、顏色、苔、光怎麼變化」，收合一條邊之後會差多少 × 面積，就是畫面上會錯多少。
// 全場景用同一個交換率（一個三角形值多少誤差），位元組自然花在看得見的地方；石縫雖然細，明暗差很多，所以留得住。
#pragma once
#include "../geo/mesh.h"

namespace i2m {

struct ReduceOpt {
    f32 rate = 1e-5f;                                                         // 少一個頂點，最多可以換多少誤差（公尺² × 亮度差²）：越大越省
    f32 wPos = 25;                                                            // 位置偏 1 公尺，等於亮度差多少（1/0.04：偏 4 公分＝全黑變全白）
    size_t least = 16;                                                        // 至少留幾個三角形
    int nrm = -1;                                                             // 屬性裡從第幾個數開始是法線（三個）；有給的話，三角形不可以轉到和法線相反的那一面
};
// p、idx：網格；at：每個頂點 K 個數（已經乘上各自的重要性），會跟著算出收合後最好的值；tag：不一樣的不能收在一起；imp：每個頂點的重要性（空的＝都是 1）
// hid：埋在土裡、石頭底下，從哪裡都看不到的頂點：那裡的破碎邊緣不必保護
void reduceMesh(std::vector<Vec3>& p, std::vector<u32>& idx, std::vector<f32>& at, int K, std::vector<u32>& tag, const std::vector<f32>& imp, const ReduceOpt& o, const std::vector<u8>& hid = {});

void lookReduce(Mesh& m, f32 rate, const std::vector<f32>& imp = {}, f32 paint = 1, const std::vector<u8>& hid = {});      // 一般網格：法線、顏色、苔、髒、縫都算進去。imp：每個頂點的重要性；paint：顏色和法線的細節有多要緊（粗的那一份先求形狀對）

// 把整圈都看不到的小破洞補起來（石縫底下、土裡）：洞補了，那一帶才收得掉。新加的頂點接在 hid、imp 後面。回傳補了幾個
size_t closeHoles(Mesh& m, std::vector<u8>& hid, std::vector<f32>& imp, f32 most = 1.5f);

}  // namespace i2m
