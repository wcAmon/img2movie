// 算圖器：把網格、實例、材質、天空變成一格畫面。
// 一格的流程：上傳動態網格 → 重建加速結構 → 路徑追蹤（累積很多次）→ 去噪 → 泛光與調色 → 讀回。
#pragma once
#include "../core/image.h"
#include "../geo/mesh.h"
#include "sky.h"
#include "soft.h"
#include "vk.h"

namespace i2m {

enum MatKind : u32 { K_PLAIN, K_STONE, K_GROUND, K_BARK, K_LEAF, K_GRASS, K_SKIN, K_HAIR, K_COAT, K_CLOTH, K_LEATHER, K_METAL, K_EYE, K_HOOF, K_MOSS, K_PETAL, K_WOOD, K_TILE, K_GLASS, K_WATER, K_LIGHT, K_COUNT };
extern const char* const MAT_KIND_NAME[K_COUNT];
struct Material {                                           // 和 common.glsl 的 Mat 同一個排法
    Vec3 base{0.5f, 0.5f, 0.5f}; f32 rough = 0.8f;
    Vec3 base2{0.3f, 0.3f, 0.3f}; f32 metal = 0;
    f32 bump = 1, scale = 1, moss = 0, trans = 0;
    f32 sheen = 0, spec = 1, x1 = 0, x2 = 0;
    Vec3 c3{0.05f, 0.08f, 0.02f}; f32 x3 = 0;
    u32 kind = K_PLAIN, flags = 0, pad[2] = {0, 0};         // flags 1：只用在封閉的殼上，背面永遠看不到（只有瀏覽器版用，打包時才填）
};
struct Lamp { Vec3 at; f32 radius = 0.05f; Vec3 power{1, 1, 1}; f32 cosIn = -1; Vec3 dir{0, -1, 0}; f32 cosOut = -1; };      // 和 common.glsl 的 Lamp 同一個排法。照度＝power / 距離²；cosOut = -1：四面八方
struct Camera {
    Vec3 pos{0, 1.6f, 5}; Quat q;                           // 看向 -Z
    f32 fovy = 35;                                          // 垂直視角（度）
    f32 lens = 0, focus = 5;                                // 光圈半徑（公尺；0＝全清楚）、對焦距離
    f32 exposure = 1;                                       // 乘在整部片的曝光上（逆光或陰影裡的鏡頭各自調）
    Vec3 fwd() const { return rot(q, Vec3(0, 0, -1)); }
    Vec3 right() const { return rot(q, Vec3(1, 0, 0)); }
    Vec3 up() const { return rot(q, Vec3(0, 1, 0)); }
};
struct FogDesc { f32 density = 0, base = 0, height = 8, g = 0.6f, maxDist = 80, ambient = 1, noise = 0, noiseScale = 0.3f; Vec3 color{1, 1, 1}; };
struct GradeDesc { f32 exposure = 1, bloom = 0.05f, vignette = 0.3f, grain = 0.02f, contrast = 1, saturation = 1, warmth = 0, tint = 0; Vec3 lift{0, 0, 0}, gain{1, 1, 1}; };

struct RInst {                                              // 一個要畫的東西
    int mesh = 0;
    Mat34 xf, prev;
    u32 matBase = 0, seed = 0;
    Vec3 tint{1, 1, 1};
    u8 mask = 7;                                            // 1 鏡頭看得到、2 會擋光、4 反彈光看得到
};
struct RenderOpt {
    int bounces = 4;
    bool fogSky = true, fast = false;                       // fast：即時模式
    f32 clampIndirect = 12;

    int debug = 0;                                          // 1 顏色 2 法線 3 深度 4 漫射光 5 鏡面 6 霧
    f32 denoise = 1;                                        // 0＝不去噪
};
// 起點可以挪一挪的材質：path.glsl 裡「第一下打到背面＝起點在實心東西裡」的那幾種。布、皮件、金屬是薄片或細皺，挪了會跑到背面，量到的是自己擋自己的暗
constexpr bool bakeRoams(u32 k) { return k == K_STONE || k == K_GROUND || k == K_BARK || k == K_PLAIN || k == K_WOOD || k == K_TILE || k == K_SKIN || k == K_COAT; }
struct BakePoint { Vec3 p; u32 mode = 0; Vec3 n{0, 1, 0}; f32 r = 0; };      // 和 bake.comp 的 BP 同一個排法。mode 0：表面上的點（只收 n 這一側的光）；1：空間裡的點
struct BakeLight { Vec3 c[4]; f32 inside = 0, near = 0, open = 1; Vec3 glow; f32 sky = 0; };      // 亮度 ≈ c[0] + c[1]·x + c[2]·y + c[3]·z（表面的點只看 c[0]：cos 加權的平均）；inside：幾成的光線一開始就在實心的東西裡；near：大約離最近的東西多遠；open：幾成的光線跑得出八公分；glow：c[0] 裡面，發光的東西直接照過來的那份；sky：空間裡的點四面八方平均看得到多亮的天空（1＝整片天空的平均；被擋住的方向算 0.06）
struct RenderStats { f64 msUpload = 0, msBuild = 0, msTrace = 0, msFilter = 0, msTotal = 0, msBake = 0; size_t tris = 0, insts = 0; };      // msBake：烘光到現在一共用了顯示卡幾毫秒（只加不歸零）

// 髮絲：靜態資料（每條跟哪幾根引導髮）只傳一次，之後每格只傳引導髮，由 hair.comp 展開
struct HairStrandGpu { u32 g[3]; f32 w[3]; Vec3 off; f32 len, curl, wave, fz, wp, tw; u32 rnd; };
struct HairRootGpu { Quat q; Vec3 n; f32 len; };
struct HairDesc { std::vector<HairStrandGpu> strands; u32 guides = 0, pts = 0, segs = 0, mat = 0, mat2 = 0; f32 clump = 0, waveLen = 1, width = 0, taper = 0; };
struct HairMap { Vec3* pts; HairRootGpu* roots; };

class Renderer {
public:
    Vk vk;
    bool init(std::string* err);
    ~Renderer();

    // 資源
    int addMesh(const Mesh& m, bool dynamic = false);       // 回傳網格編號
    void buildStatic();                                     // 把還沒建的靜態網格建好加速結構並壓縮
    void clearScene();                                      // 丟掉全部網格
    void setMaterials(const std::vector<Material>& m);
    void setSky(const SkyMap& s);
    void setSunSize(f32 deg) { sunSize_ = deg; }            // 太陽視半徑（度）
    void resize(int w, int h);                              // 內部解析度
    bool history = false;                                   // 要不要留上一格的畫面做時間累積（RenderOpt::fast 需要；要在第一次 resize 之前設）

    // 動態網格：拿到這一格要寫的位置與屬性（直接寫進上傳區），寫完呼叫 frameScene
    struct DynMap { Vec3* p; struct A { u32 n, c, uv, aux; }* a; size_t count; };
    DynMap mapDynamic(int mesh);
    int addHair(const HairDesc& d);
    HairMap mapHair(int mesh);                              // 引導髮的點（guides×pts 個，世界座標）與每根的根部
    void readPositions(int mesh, std::vector<Vec3>& out);   // 把顯示卡上的頂點讀回來（測試與匯出用，慢）
    void setCamera(const Camera& c, const Camera* prev = nullptr);
    void setAir(const FogDesc& f, f32 time);
    void setGrade(const GradeDesc& g) { grade_ = g; }
    void setLamps(const std::vector<Lamp>& l) { lamps_ = l; if (lamps_.size() > 16) lamps_.resize(16); }      // 最多 16 盞；每格都可以換
    void setGlows(const std::vector<Lamp>& l) { glows_ = l; if (glows_.size() > 24) glows_.resize(24); }      // 發亮的東西（燈泡、燈籠、招牌）收成的光球：只有烘光用得到

    void frameScene(const std::vector<RInst>& insts, bool changed = true, bool still = false);     // 送出：上傳＋重建加速結構（不等）。still：這一格沒有東西在動
    void trace(int firstSample, int count, bool clear, const RenderOpt& o, u32 seed = 1);
    void bake(const std::vector<BakePoint>& pts, int samples, std::vector<BakeLight>& out, const RenderOpt& o, size_t first = 0);     // 事先算好每個點收到的天空光和反彈光；要在 frameScene 之後。first：pts[0] 是全部裡面的第幾點（亂數照它挑，分成幾批算結果都一樣）
    const Vec4* bakeSum(const BakePoint* pts, size_t n, int samples, const RenderOpt& o, size_t first = 0, int kin = 0);      // 同一件事，拿到的是還沒除過的總和（bake.comp 的 BO，一點五個 Vec4，下一次呼叫之前有效）。kin：每 2^kin 點是同一個地方，合用一組亂數（first 要是 2^kin 的倍數）
    void finish(int samples, const RenderOpt& o, int outW, int outH, bool resetHistory = false);     // 去噪、後製、準備讀回
    void readback(Image& out);                              // 等顯示卡做完，拿到 8 位元畫面
    // 即時播放用：finish 之後先 flip，CPU 就能去準備下一格；等下一格也送出了再 collect 上一格
    int flip() { int s = slot_; slot_ ^= 1; return s; }
    void collect(int ticket, Image& out);
    bool thrift = false;                                    // 省記憶體（打包用：一次只有一格，每一格都等做完）：動態網格的上傳區只留一份、不留上一格的位置，建加速結構的暫存大家共用一塊。加東西之前就要設
    int maxRefit = 10;                                      // 動態網格的加速結構最多連續「更新」幾次就重建一次（0＝每次都重建）
    void rebuildAll() { for (auto& g : gm_) g.refits = 1 << 20; }                          // 跳時間：形狀差太多，下一格全部重建
    void wait();
    bool pick(int x, int y, Vec3* world, f32* depth);       // 某個像素看到的位置（點擊對焦用）；要在 finish 之後
    RenderStats stats;
    int w() const { return w_; }
    int h() const { return h_; }
    size_t meshTris(int m) const { return (size_t)gm_[(size_t)m].nt; }
    size_t totalTris() const { size_t s = 0; for (auto& g : gm_) s += g.nt; return s; }

private:
    struct GMesh {
        Buf pos, pos2, attr, idx, blas, scratch;
        VkAccelerationStructureKHR as = VK_NULL_HANDLE;
        VkDeviceAddress asAddr = 0;
        u32 nv = 0, nt = 0;
        bool dynamic = false, built = false, dirty = false; int refits = 0; VkDeviceSize need = 0;      // need：建加速結構要多少暫存
        std::unique_ptr<Mesh> host;                         // 還沒上傳的靜態網格／動態網格的初始內容
        Buf up[2];                                          // 動態：上傳區，兩格輪流
        bool hair = false; HairDesc hd; Buf strands, guide; // 髮絲
        Buf rest;                                           // 動態：靜止時的形狀。花紋從這裡取樣，才會跟著身體走
        Buf node, tri, par[2]; std::vector<u32> level, ix; Box3 box;      // vk.soft：樹、照樹葉排好的三角形、更新時的參數；每一層的起點、三角形（重排樹要用）、這一刻的範圍
    };
    std::vector<GMesh> gm_;
    Buf mats_, insts_[2], tinst_[2], tlasBuf_, tlasScratch_, scratch_, frameU_[2], out_, read_[2], instGpu_;
    VkAccelerationStructureKHR tlas_ = VK_NULL_HANDLE;
    u32 tlasCap_ = 0, instCap_ = 0, matCount_ = 0;
    Img img_[24], noiseN_, noiseW_, sky_;
    VkSampler sampRepeat_ = VK_NULL_HANDLE, sampSky_ = VK_NULL_HANDLE, sampClamp_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ = VK_NULL_HANDLE;
    VkDescriptorPool dp_ = VK_NULL_HANDLE;
    VkDescriptorSet ds_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkPipeline pt_ = VK_NULL_HANDLE, bake_ = VK_NULL_HANDLE, hair_ = VK_NULL_HANDLE, flt_ = VK_NULL_HANDLE, post_ = VK_NULL_HANDLE;
    VkFence fence_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkCommandBuffer cb_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkQueryPool qp_ = VK_NULL_HANDLE;
    int slot_ = 0;                                          // 兩格輪流用的資源
    bool recording_ = false, inflight_[2] = {false, false};
    int w_ = 0, h_ = 0, outW_ = 0, outH_ = 0;
    std::vector<Lamp> lamps_, glows_; Buf lampB_[2];
    Camera cam_, prevCam_; FogDesc fog_; GradeDesc grade_; SkyMap skyInfo_; f32 time_ = 0, sunSize_ = 0.6f;
    bool ready_ = false, dsDirty_ = true;
    // vk.soft 用的：靜態網格的樹、動態網格這一格的包圍盒、上層的樹
    VkPipeline refit_ = VK_NULL_HANDLE; Buf softNode_[2], softInst_[2], softTop_, softWho_; int softDeep_ = 0;
    u64 softStatic(const std::vector<size_t>& ids);
    void softShape(GMesh& g, SoftTree& t, const std::vector<Vec3>& p, const std::vector<u32>& ix);
    bool softRefit(VkCommandBuffer cb);
    void softPlace(VkCommandBuffer cb, const std::vector<RInst>& insts);
    void createImages();
    void makeNoise();
    void writeFrame(int samples0, int count, const RenderOpt& o, u32 seed, bool glow = false);
    void updateDescriptors();
    VkPipeline pipeline(const u32* code, size_t bytes);
    VkCommandBuffer cmd();                                  // 目前這一格的指令緩衝（需要時開始錄）
    void buildTlas(VkCommandBuffer cb, u32 n);
    void traceSliced(int samples0, int count, bool clear);
    Buf bakeIn_, bakeAcc_, bakeRd_; f64 bakeRate_ = 2000;   // 烘光用的（一直留著）；最近一次量到每毫秒追幾條
    std::vector<f32> bandMs_; int bandW_ = 0;               // 每 8 排畫素、每個取樣要幾毫秒（切小塊送的時候估多久用）
    void uploadImage(Img& im, const void* data, size_t bytes);
    void freeMesh(GMesh& g);
};
u32 packHalf2(Vec2 v);
u32 packSnorm2(Vec2 v);

}  // namespace i2m
