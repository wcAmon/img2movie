// 模型＝網格＋材質槽＋（可有可無的）骨架與標記點。生成器把一段 JSON 變成一個模型。
#pragma once
#include <map>

#include "../core/json.h"
#include "../geo/sdf.h"
#include "../gfx/render.h"

namespace i2m {

struct Bone { std::string name; int parent = -1; Vec3 at; };                 // at：靜止姿勢下關節的位置（模型座標；靜止時旋轉都是 0）
struct Skeleton {
    std::vector<Bone> b;
    int find(const std::string& n) const { for (size_t i = 0; i < b.size(); i++) if (b[i].name == n) return (int)i; return -1; }
    int add(const std::string& n, int parent, Vec3 at) { b.push_back({n, parent, at}); return (int)b.size() - 1; }
    bool empty() const { return b.empty(); }
};
struct Part { Mesh mesh; Vec3 pivot; f32 wind = 0.02f; bool clear = false; };                    // 會各自擺動的一塊（樹的一根大枝、一串垂藤）；材質槽和本體共用。clear：玻璃、水、發光的部分（不擋光）
struct Mark { int bone = 0; Vec3 p; };                                        // 具名的點（眼睛、手心、馬銜環…），跟著骨頭走

struct Model {
    Mesh mesh;
    std::vector<Part> parts;
    std::vector<Material> mats;
    std::vector<std::string> matNames;
    Skeleton skel;
    std::map<std::string, Mark> marks;
    f32 wind = 0;                                                             // 會不會被風吹（植物）：頂端擺動的幅度（弧度）
    bool save(const std::string& path) const;                                 // 快取檔
    bool load(const std::string& path);
};

struct Ground;                                                                // 地形（gen/ground.h）
struct PlacedMesh { std::string id; const Model* model; Mat34 xf; };          // 已經擺好的東西（常春藤要爬在它們上面）
struct GenCtx {
    std::map<std::string, Material> materials;
    std::map<std::string, std::vector<Vec3>> paths;                           // 具名路線（世界座標）
    const Ground* ground = nullptr;
    std::vector<PlacedMesh> placed;
    std::string dir;                                                          // 影片資料夾
    std::function<const Model*(const Json& ref, const std::string& where)> model;         // 影片裡的模型（名字或 { make: … }）；給 group 與會動的物件用
    std::vector<std::string> errors;
    void error(const std::string& where, const std::string& what) { errors.push_back(where + "：" + what); }
    std::vector<std::string> notes;                                           // 提醒：做得出來，但很可能不是想要的
    void note(const std::string& where, const std::string& what) { notes.push_back(where + "：" + what); }
    f32 num(const Json& j, const char* key, f32 d, f32 lo, f32 hi, const std::string& where) { const f32 v = j.f(key, d); if (v >= lo && v <= hi) return v; error(where + "." + key, strf("%g 超出範圍；要在 %g–%g 之間", v, lo, hi)); return d; }      // 讀一個數字，太離譜就說出來
    u32 slot(Model& m, const std::string& name, const std::string& where = "");           // 材質名 → 這個模型的材質槽
    u32 slot(Model& m, const std::string& name, Vec3 color, const std::string& where);      // 同一種材質換底色（第二色照原本的深淺比例）
};
typedef void (*GenFn)(GenCtx&, const Json& def, Model& out, const std::string& where);
struct GenInfo { GenFn fn; const char* help; bool world; };                   // world：直接產生在世界座標（鋪石、藤蔓）
std::map<std::string, GenInfo>& generators();
struct GenReg { GenReg(const char* name, GenFn f, const char* help, bool world = false) { generators()[name] = {f, help, world}; } };
bool generate(GenCtx& c, const Json& def, Model& out, const std::string& where);
Material parseMaterial(const Json& j, const Material& base, GenCtx* c = nullptr, const std::string& where = "");
std::map<std::string, Material> stdMaterials();                               // 內建材質庫：影片檔裡同名的會蓋掉它

// 骨架姿勢：每根骨頭的世界變換（相對於靜止姿勢：p' = w.pt(p - rest.at)）
struct Pose { std::vector<Xf> w; };
struct SkinOut { Vec3* p; Renderer::DynMap::A* a; };
std::vector<Mat34> boneMats(const Model& m, const Pose& pose);                // 靜止姿勢 → 世界
void skinMesh(const Model& m, const Pose& pose, SkinOut out);                 // 線性混合蒙皮，法線與順毛方向一起轉
void skinMesh(const Model& m, const std::vector<Mat34>& bones, SkinOut out);    // 骨頭矩陣直接給（GLB）
void skinMesh(const Model& m, const std::vector<Mat34>& bones, SkinOut out, const std::vector<Vec3>& p, const std::vector<Vec3>& n, const std::vector<Vec2>& uv);      // 蒙皮之前的位置、法線、uv 另外給（臉有表情的時候）

}  // namespace i2m
