// 影片＝一個 JSON 檔。這裡把它讀進來、把模型都生出來、擺好，然後回答一個問題：「第 t 秒的時候，每樣東西在哪裡？」
// 答案只跟 t 有關（沒有「上一格」），所以暫停、倒退、重播、跳到任何地方都不需要特別處理。
#pragma once
#include "../gen/gltf.h"
#include "../gen/ground.h"

namespace i2m {

struct WindDesc { Vec3 dir{1, 0, 0}; f32 strength = 1, gust = 0.6f, speed = 3; };
struct World {                                                                // 演員看得到的世界
    const Ground* ground = nullptr;
    WindDesc wind;
    std::map<std::string, Polyline> paths;
    Bvh floorBvh;                                                             // 標了 floor 的東西（石階、石板）
    std::string dir, cacheDir;
    f32 duration = 10, fps = 24;
    bool useCache = true, partial = false;                                    // partial：只載入了幾個角色（--actors），提到別的角色找不到是正常的
    f32 simFrom = 0, simTo = 1e9f;                                            // 只模擬這一段（預覽單格時不用從頭算；快取分開存）
    f32 simT0() const { return mclamp(simFrom, 0.0f, duration); }
    f32 simSpan() const { return mclamp(simTo, 0.0f, duration) - simT0(); }
    f32 floor(f32 x, f32 z, f32 yHint) const;                                 // 腳踩得到的高度
    Vec3 windAt(Vec3 p, f32 t) const;                                         // 風速（方向×強度，含陣風），大約 0–2
};

// 會動的角色。prepare 可以很慢（烘布料），eval 之後的查詢都只跟那個時間有關
struct Actor {
    std::string id;
    std::vector<Material> mats;                                               // 這個角色的材質槽
    struct DynPart { size_t verts = 0; const Mesh* rest = nullptr; const HairDesc* hair = nullptr; };       // hair：這一塊是髮絲，改用 writeGuides（由顯示卡展開）
    struct Rigid { const Model* model = nullptr; u32 seed = 1; Vec3 tint{1, 1, 1}; u8 mask = 7; };                // 整塊移動、不變形的東西
    virtual ~Actor() {}
    virtual bool init(GenCtx& c, const Json& def, World& w, const std::string& where) = 0;
    // 開拍前分三步，每一步都是全部的角色做完才進下一步，所以誰寫在前面結果都一樣
    virtual void link(const std::vector<std::unique_ptr<Actor>>& all) { (void)all; }      // 1. 認人：站在誰上面、拿在誰手上、看著誰
    virtual void leans(std::vector<const Actor*>& on) const { (void)on; }      //    自己在哪裡要靠誰才算得出來（不能繞一圈回到自己）
    virtual void aim(bool done) { (void)done; }                               // 2. 照別人的動作算出要看的方向、手要碰的點，抽成表。false：算新的；true：大家都算完了，一起換上
    virtual void prepare(World& w, const std::vector<std::unique_ptr<Actor>>& all) { (void)w; (void)all; }      // 3. 布和頭髮的模擬
    virtual std::vector<DynPart> parts() const = 0;
    virtual void eval(f32 t) = 0;                                             // 算好第 t 秒的姿勢
    virtual void write(int part, SkinOut out) = 0;                            // 把頂點寫出去（out 可能是顯示卡的上傳區：只寫不讀）
    virtual void writeGuides(int part, HairMap out) { (void)part; (void)out; }
    virtual void skinBones(std::vector<Mat34>& M) const { (void)M; }              // 有蒙皮的那一塊，現在這一刻每根骨頭「靜止 → 世界」的矩陣（打包給瀏覽器用）
    virtual std::vector<Rigid> rigids() const { return {}; }
    virtual bool given() const { return false; }                              // 形狀是檔案給的（不是引擎長出來的人和馬）：硬邊、一面一面的樣子都要照原樣
    virtual Mat34 rigid(int i) const { (void)i; return Mat34(); }             // 現在這一刻在哪裡
    virtual bool mark(const std::string& name, Vec3* p) const = 0;            // 具名的點（head、hand.R、bit…）
    virtual bool frame(const std::string& name, Xf* x) const { (void)name; (void)x; return false; }                // 同一個點，連方向（拿東西用）
    virtual bool contact(Vec3 p, f32 reach, Vec3* on, Vec3* n) const { (void)p; (void)reach; (void)on; (void)n; return false; }      // 離 p 最近的衣服表面（現在這一刻）與朝外的法向
    virtual Xf root(f32 t) const = 0;                                         // 走在路線上的平滑位置與朝向（跟拍用，不會上下晃）
    virtual bool where(const std::string& name, f32 t, Xf* x) const { (void)name; *x = root(t); return true; }      // 具名的點在第 t 秒的位置和方向：只算骨架，link 之後就能問，不必先 prepare、eval。沒寫名字是這個角色的代表點（人和馬：頭）
    virtual int order() const { return 0; }                                   // prepare／eval 的先後（馬先、人後、韁繩最後）
};
typedef std::unique_ptr<Actor> (*ActorFn)();
struct ActorInfo { ActorFn fn; const char* help; };
std::map<std::string, ActorInfo>& actorKinds();
struct ActorReg { ActorReg(const char* n, ActorFn f, const char* h) { actorKinds()[n] = {f, h}; } };

struct CamKey { f32 t = 0; Json at, look, focus; f32 fov = 40, lens = 0, roll = 0, exposure = 1; };      // lens：光圈半徑（公尺）；檔案裡也可以寫 fstop（f 值，24 mm 高的底片）
struct Shot { f32 from = 0, to = 0; std::string name; std::vector<CamKey> keys; f32 shake = 0, ease = 0; std::shared_ptr<Gltf> glb; int glbNode = -1; f32 glbShift = 0; };      // glb：Blender 匯出的攝影機

struct LampDef { Json at, look; Vec3 power{1, 1, 1}; f32 radius = 0.05f, in = 0, out = 0, flicker = 0, from = -1e9f, to = 1e9f; };      // out > 0：聚光燈（外錐角，度）
struct Film {
    Json doc;
    std::string path, dir, title;
    int width = 1920, height = 1080; f32 fps = 24, duration = 10;
    SkyDesc sky; FogDesc fog; GradeDesc grade; int bounces = 4; f32 denoise = 1;
    int spp = 64, slices = 4; f32 shutter = 0.5f;                             // 輸出影片的預設畫質：每格取樣數、動態模糊切幾片、快門開多久（格）
    std::string refImage; f32 refTime = 0;
    Vec4 explore{0, 0, 0, 0};                                                 // 走得進去的版本：人可以走的範圍（x 起、z 起、x 到、z 到）；全是 0＝從鏡頭和路線猜
    std::vector<Shot> shots; std::vector<LampDef> lamps;
    GenCtx ctx; Ground ground; bool hasGround = false; World world;
    std::map<std::string, std::unique_ptr<Model>> models; std::vector<std::pair<std::string, std::string>> made;      // made：這次新做、剛放進快取的模型（寫在檔案的哪裡、快取檔）
    std::map<std::string, std::string> outer;                                 // 每個模型讀了哪些外面的檔案（outside 的結果）。字型是 mmap 讀的，FileLog 看不到，打包的快取要靠這個才知道換過了
    struct Item { const Model* model; std::string id; Mat34 xf; u32 seed; Vec3 tint; f32 wind; u8 mask; };
    std::vector<Item> items;
    std::vector<std::unique_ptr<Actor>> actors;
    std::vector<std::string> warnings;
    std::vector<std::string> only;                                            // 不是空的：只載入這幾個角色
    std::vector<std::pair<std::string, std::string>> overrides;               // 「sky.skyPower」→「6」：讀檔後先改掉再用（試參數，不動原檔）

    bool load(const std::string& path);                                       // 讀檔＋生成；錯誤在 ctx.errors
    bool open(const Json& d, const std::string& path);                        // 內容直接給；path 只用來找旁邊的檔案
    bool ok() const { return ctx.errors.empty(); }
    bool parseShots(const Json& list, std::vector<Shot>& out, const std::string& where);      // film.json 的 shots，或播放器裡存的鏡頭檔
    int shotAt(f32 t) const;
    Camera camera(f32 t);                                                     // 會呼叫 evalActors
    Xf actorRoot(const std::string& id, f32 t) const;                         // 角色走在路上的平滑位置（沒有這個角色就是原點）
    void evalActors(f32 t);
    void evalLamps(f32 t, std::vector<Lamp>& out);                            // 這一刻的燈（會動的、會閃的都算好）
    bool point(const Json& j, f32 t, Vec3* out);                              // 位置：[x,y,z]、"woman.head"、{ "of": "woman", "offset": [右,高,前] }

private:
    std::map<std::string, std::shared_ptr<Gltf>> glbs;
    f32 evalT_ = -1e9f;
    const Model* model(const Json& ref, const std::string& where, std::string* name);
    std::string outside(const Json& def, const std::string& where); std::vector<std::string> told;      // told：說過的字型就不再說
    void place(const Json& j, size_t idx);
    void scatter(const Json& j, const std::string& where);
};

// 把影片接到算圖器：上傳網格、每格準備實例
struct GlowPt { Vec3 p, n, e; f32 a; };                                       // 發亮的一小片：位置、方向、亮度 × 面積、面積
struct Stage {
    Renderer* r = nullptr; Film* f = nullptr;
    bool attach(Renderer& r, Film& f, std::string* err);
    void frame(f32 t);                                                        // 動態網格＋實例都就緒，送給算圖器
    std::vector<RInst> insts;
    bool glowing() const { return !glow_.empty() || !glowRig_.empty(); }       // 有沒有發亮的東西
private:
    struct Static { Mat34 xf; Vec3 pivot; f32 wind; u8 kind; u32 seed; };     // kind 0 不動、1 錯切（草）、2 繞支點轉（樹枝）
    std::vector<Static> st_; size_t nStatic_ = 0;
    struct RigidI { size_t actor; int k; size_t inst; Vec3 pivot; bool first; }; std::vector<RigidI> rig_;
    std::vector<std::vector<int>> dyn_; std::vector<std::vector<u8>> hair_;     // 每個角色每一塊的網格編號、是不是髮絲
    std::vector<GlowPt> glow_; struct GlowRig { size_t rig; std::vector<GlowPt> v; }; std::vector<GlowRig> glowRig_;      // 不動的、跟著角色走的
    f32 last_ = -1e9f; bool moved_ = false;                                   // moved_：上一次送出時東西有動過（停下來的第一格要把「上一格的位置」改成現在）
};
struct RenderJob { int w = 1920, h = 1080, spp = 64, slices = 1; f32 shutter = 0.5f; int batch = 8; int debug = 0; };
void renderFrame(Stage& s, f32 t, const RenderJob& j, Image& out, const Camera* cam = nullptr);

}  // namespace i2m
