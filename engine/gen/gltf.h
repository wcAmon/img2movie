// 讀 GLB（glTF 2.0 的單檔格式，Blender 用「匯出 → glTF 2.0」就是它）：節點、網格、材質、骨架、動畫、攝影機。
// 只是「檔案格式」：模型是人（或 agent）在 Blender 裡做的，這裡沒有任何從文字或圖片生成 3D 的模型。
#pragma once
#include "model.h"

namespace i2m {

struct Gltf {
    struct Node { std::string name; int parent = -1, mesh = -1, skin = -1, cam = -1; Vec3 t, s{1, 1, 1}; Quat r; Mat34 m; bool fixed = false; };       // fixed：檔案直接寫矩陣
    struct Skin { std::vector<int> joint; std::vector<Mat34> inv; };
    struct Cam { std::string name; f32 fovy = 40; };
    struct Chan { int node = 0, what = 0, interp = 0; std::vector<f32> t, v; };           // what：0 位置、1 旋轉、2 大小；interp：0 線性、1 階梯、2 三次
    struct Anim { std::string name; f32 len = 0; std::vector<Chan> ch; };
    std::vector<Node> node; std::vector<int> order;                           // order：父在子前
    std::vector<std::string> meshName; std::vector<Mesh> mesh;                // 每個網格合成一塊；aux 的材質槽＝mats 的編號
    std::vector<Material> mats; std::vector<std::string> matNames;
    std::vector<Skin> skin; std::vector<Cam> cam; std::vector<Anim> anim;
    std::vector<u8> together; f32 togetherLen = 0;                            // 沒指定動畫時一起播的那幾段（各動各的節點，不互相打架）
    std::vector<std::string> notes;                                           // 讀得進來但有東西被忽略
    struct Paint { int w = 0, h = 0; std::vector<u8> px; Vec2 off, sc{1, 1}; }; bool keepTex = false; std::vector<Paint> paint;      // keepTex：網格不切細、顏色不烘到頂點，貼圖（RGBA）照材質的編號放在 paint

    bool load(const std::string& path, std::string* err, bool geometry = true, GenCtx* c = nullptr, const Json* opt = nullptr);     // opt：materials { "檔案裡的名字": "材質名" }、texDetail
    int clip(const std::string& name) const;                                  // 名稱或編號；空白＝第一段；找不到回 -1
    void pose(int clip, f32 t, std::vector<Mat34>& world) const;              // clip < 0：播 together 那幾段；clip ≥ 段數：靜止姿勢
};
Xf toXf(const Mat34& m);                                                      // 去掉縮放，只留位置與方向

}  // namespace i2m
