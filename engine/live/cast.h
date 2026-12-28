// 會動的東西（人、馬、韁繩…）變成資料。打包時把每一格都算好、壓小；播放時不需要當初的生成器、骨架規則和布料模擬。
//   骨頭：每一根相對於另一根怎麼轉（一格一個旋轉）
//   表面：減過面的網格＋每個頂點跟哪幾根骨頭；表情、布、韁繩另外有「變形」：少數幾條隨時間變的曲線 × 每個頂點往哪裡動
//   頭髮：引導髮也是變形；幾萬根髮絲只存分布，播放時自己擲
// 只跟時間有關（沒有「上一格」），所以暫停、倒退、拖時間軸都一樣。這個檔不碰顯示卡，瀏覽器（WASM）和原生程式編的是同一份。
#pragma once
#include "../geo/mesh.h"

namespace i2m {

// 一條隨時間變的曲線：每 64 格做一次餘弦轉換，四捨五入成整數。打包程式要閉迴路（子骨頭照「解開後」的父骨頭算），所以拆成兩步
struct Track { f32 step = 0; std::vector<i32> q; };                           // step 0：整條都是 0
Track trackOf(const f32* v, int n, int stride, f32 step);                     // v[i * stride]，i < n
void trackTo(const Track& k, f32* v, int n, int stride);
Vec3 turnLog(Quat q); Quat turnExp(Vec3 r);                                   // 旋轉 ↔ 軸 × 角度
struct BoneTrack { Quat mean; u32 way = 0; Track a[4], e[3]; };                // way：0 不轉、1 相對於平均的軸角（三條）、2 四元數（四條）

const int CAST_WEIGHTS = 32;                                                  // 蒙皮的權重分成幾格
const u32 CAST_GLOWS = 60;                                                    // 身上的光最多幾條曲線：glow.frag.glsl 的 uGlow 要一樣大，小了不會報錯，只會讀到別條曲線
const f32 CAST_GLOW = 1.0f / 80;                                              // 身上的光：係數一格多大（記的是「露出幾成」開根號，暗處才不會糊成一團）
struct CastBone { i32 parent = -1; Vec3 c, d; f32 s = 1; bool slide = false; };      // 這根骨頭：x → parent 的 [ d + e + 轉 (x − c) × s ]；e 只有 slide 的才有
struct CastBand { u32 first, count, comp, comps; };                          // 第幾個頂點起的幾個，用第幾條起的幾條曲線。布切成幾小塊，每塊自己一組：裙擺和領口的動作差很多
struct CastPart {
    Mesh mesh;                                                                // 靜止的樣子；skin 的骨頭編號是全場的。會變形的頂點排在最前面
    std::vector<f32> uvStep;                                                  // 每個材質槽的 uv 一格多大（0：不用 uv）
    u32 mat = 0, moving = 0;                                                  // 材質在總表裡從第幾個開始；前幾個頂點會變形
    std::vector<CastBand> band; std::vector<f32> basis;                       // 會變形的頂點照塊排；basis 一塊接一塊，每塊 comps × count × 3：曲線是 1 的時候往哪裡動幾公尺
    u8 cloth = 0; i32 actor = 0;                                              // cloth：法線照變形後的樣子重算，正面朝外；3＝圍成一圈的裙子、2＝圍在身上的（分得出內外側），1＝帶子、旗子
    std::vector<i16> glow;                                                    // 每個頂點的天空光和反彈光露出幾成：glows 個係數（LiveCast::glow 的曲線各佔多少）。布接著還有一輪背面的
    u32 thin = 0; bool isThin(u32 aux) const { return (aux & 255) < 32 && (thin >> (aux & 255) & 1); }      // 哪幾個材質槽是細帶子（眉毛、睫毛）：不存光，載入時抄最近的皮膚的（borrow）
    void borrow(u32 G);
    std::vector<u32> tri; std::vector<Vec3> g0;                               // 載入時算的（ready）：碰得到變形頂點的三角形；靜止時三角形法線的平均
    void ready();
};
struct CastStrand { u32 g[3]; f32 w[3]; Vec3 off; f32 len, curl, wave, fz, wp, tw; u32 rnd; };      // 和 gfx/render.h 的 HairStrandGpu 同一個排法
struct CastHair {
    u32 mat = 0, mat2 = 0, comp = 0, comps = 0, pts = 0, segs = 0, bone = 0; i32 actor = 0; f32 clump = 0, waveLen = 1, width = 0, taper = 0;
    std::vector<Vec3> rest, n; std::vector<f32> len, basis;                   // 引導髮：每根 pts 個點、根部法線、長度（在 bone 的靜止座標裡）；basis：comps × 點 × 3
    struct Tuft { u32 g[3]; u32 n; bool matte; }; std::vector<Tuft> tuft;                 // 哪三根引導髮之間有幾根髮絲（有 seed 的：幾個髮根）
    u32 pull = 0; f32 bulge = 0, spread = 0, beard = 0; std::vector<Vec3> seed;      // pull > 0：頭皮上撒點長出來的頭髮。存一批真的髮根（照 tuft 的次序接在一起），離三根引導髮多近決定權重（hairPull；2＝短髮）；bulge：頭皮有多彎；spread：髮根的間距。不夠用時，在相鄰三個同類的髮根之間再長；beard：鬍子（第二種材質）佔全部髮絲的幾成（髮根存得比較密，不能照個數算）
    f32 q[8][17] = {};                                                        // 分布（17 個分位數）：w1、w2/w1、off 的 x、y、z（以上只有 pull = 0 才用）、長、捲、毛躁
    std::vector<i16> glow;                                                    // 引導髮的每一點：四面八方來的光露出幾成
    u32 count = 0;                                                            // 原本有幾根
    f32 shown() const { return width * 2 / PI; }                              // 一根看起來多寬：影片的髮絲是一路扭轉的扁帶子（hair.comp 的 tw），從哪個方向看平均都只露出寬度的 2/π；永遠正對著看的細帶子就要這麼窄
    void roll(u32 n, std::vector<CastStrand>& out) const;                     // 擲出 n 根，先後次序是亂的：只畫前面一部分也均勻
};
struct CastCam { Vec3 p; Quat q; f32 fov = 40, lens = 0, focus = 5, exposure = 1; };
struct CastShot { std::string name; f32 from = 0, to = 0; u32 first = 0, n = 0; };      // 這個鏡頭自己的格子：cam 裡從第幾個開始、幾個（頭一格是 floor(from × fps)）
struct CastActor { std::string id; i32 bone = 0; Vec3 at; };                 // 跟拍的代表點：哪根骨頭上的哪一點（頭）
struct CastFrame {                                                            // 某一刻
    std::vector<Mat34> bone;                                                  // 靜止 → 世界
    std::vector<Vec3> p, n;                                                   // 會變形的頂點，全部的 part 接在一起：表情是靜止座標（之後還要乘骨頭），布是世界座標
    std::vector<Vec3> guide;                                                  // 引導髮的點，世界座標，全部接在一起
    std::vector<Xf> root;                                                     // 每個角色走在路上的平滑位置與朝向
};
struct LiveCast {
    f32 fps = 24; int frames = 0;
    std::vector<CastBone> bones; std::vector<CastPart> parts; std::vector<CastHair> hairs; std::vector<CastActor> actors; std::vector<CastShot> shots;
    std::vector<Quat> turn; std::vector<Vec3> slide;                           // frames × bones
    std::vector<f32> coef; u32 comps = 0;                                     // frames × comps
    std::vector<BoneTrack> track; std::vector<Track> curve;                   // 骨頭和變形的曲線，壓過的樣子（包裡存的就是這個；turn、slide、coef 是解開後的值）
    std::vector<CastCam> cam; std::vector<Xf> path;                           // 每格的電影鏡頭；frames × actors
    // 身上的光（太陽直射以外的）：打包時每隔 glowEvery 格擺好姿勢、真的從每個點往外追光，存的是「露出幾成」＝量到的 ÷ 附近的光點說這個方向該有多亮，
    // 收成少數幾條隨時間變的曲線。所以馬肚子底下、裙子之間都是對的；哪一面亮、皺褶的明暗由畫面上當下的法線決定，布變成什麼樣子都對得上
    u32 glows = 0; int glowEvery = 3; std::vector<Track> glowCurve; std::vector<f32> glow;      // glows × 3（紅綠藍）條；解開後：時刻 × glows × 3
    int glowCount() const { return frames > 1 ? (frames - 2) / glowEvery + 2 : 1; }
    void light(f32 t, f32* out) const;                                        // 這一刻的 glows × 3 個數。露出幾成＝（Σ 係數 × CAST_GLOW × 曲線）²
    void solve();                                                             // track、curve → turn、slide、coef
    f32 seconds() const { return frames > 1 ? (frames - 1) / fps : 0; }
    void eval(f32 t, CastFrame& o) const;
    void stand(f32 t, CastFrame& o) const;                                    // 只算骨頭和站在哪裡（eval 的前半，省掉會變形的表面和頭髮）：鏡頭和走路要知道東西在哪，不必等畫圖的那一份
    CastCam camera(f32 t, int* shot = nullptr) const;                         // 換鏡頭的地方不內插
    bool takeTime(const void* d, size_t n);                                   // 收下時間軸那一包；比它先到的表面和頭髮留著
    bool linked(const std::vector<f32>& mats, u32 castMat) const;             // 全部收齊之後、播放之前看一次：骨頭、角色、曲線、材質的編號都有這個東西
};
// 三種包：時間軸（骨頭、曲線、鏡頭）、一塊表面、一叢頭髮。各自解得開，先到的先用
struct CastTimeCost { f64 turn = 0, slide = 0, curve = 0, path = 0, cam = 0, glow = 0; };
std::string packCastTime(const LiveCast& c, CastTimeCost* cost = nullptr);      bool unpackCastTime(const void* d, size_t n, LiveCast& c);
struct CastCost { f64 mesh = 0, skin = 0, basis = 0, glow = 0; };
std::string packCastPart(const CastPart& p, f32 step, f32 bstep, CastCost* cost = nullptr);      bool unpackCastPart(const void* d, size_t n, CastPart& p);      // step：位置的一格；bstep：變形的一格（公尺）
std::string packCastHair(const CastHair& h, f32 bstep);      bool unpackCastHair(const void* d, size_t n, CastHair& h);
// 臉在哪裡：不必存，看唇色就知道。靜止的人是正的：臉朝 -z，嘴唇的正中間是 x = 0
struct CastFace { i32 bone = -1, up = -1, low = -1; Vec3 eye; f32 shut = 0; };      // 跟著哪根骨頭（-1：這一塊沒有臉）；嘴唇正中間的上下兩點（-1：找不到）；兩眼中間往前四公分的那一點；嘴閉著的時候那兩點離多遠
CastFace faceOf(const Mesh& M, const std::vector<u8>& skin, Vec3 at);       // skin：哪些頂點是皮膚；at：跟拍的代表點

}  // namespace i2m
