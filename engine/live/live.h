// 走得進去的場景：全部的東西都是清單。
//   顯示卡拿到「第幾筆」就自己長出一片葉子、一段莖、一根草（web/live/glsl/plant.vert.glsl），幾百棵樹共用幾萬筆紀錄。
//   CPU 每一格只決定兩件事：哪些小叢看得到、每一叢畫幾筆。這個檔不碰顯示卡，瀏覽器（WASM）和原生程式編的是同一份。
#pragma once
#include "source.h"

namespace i2m {

enum LiveKind : u8 { LK_LEAF, LK_IVY, LK_PINNA, LK_STEM, LK_BLADE, LK_FUZZ, LK_SOLID, LK_COUNT };
enum LiveShape : u8 { LS_SOLID, LS_LEAF7, LS_LEAF13, LS_PINNA, LS_LEAF2, LS_LEAF1, LS_STEM, LS_BLADE4, LS_BLADE2, LS_BLADE1, LS_FUZZ, LS_COUNT };      // 顯示卡上真正畫的形狀，也是畫的先後（會擋住東西的先畫）
const u32 LIVE_PACK = 128;                                                    // 一叢最多幾筆

struct LiveCluster {                                                          // 小叢：空間上靠在一起的一群，一起決定要不要畫
    Vec3 c; f32 r = 0;                                                        // 外接球（模型座標）
    Vec3 o; f32 size = 0;                                                     // 紀錄裡的位置從這裡算起；葉：平均長、莖：最粗的半徑、草：平均寬
    u32 first[3] = {0, 0, 0}; u16 n[3] = {0, 0, 0}; u8 kind = 0, cls = 0;     // 從第幾筆開始、幾筆（莖有三種精細度）。cls：葉和草是第幾層、固定網格是用哪一個程式畫（liveGroup）
    f32 h = 0; u32 cnt = 0, box = 0xffffff;                                   // 草的平均高、莖的平均半徑；固定網格的索引個數；外接盒的半長：x | y << 8 | z << 16，各是 r 的 255 分之幾
};
static_assert(sizeof(LiveCluster) == 64);
struct LiveModel {
    Vec3 c; f32 r = 0; Vec3 h; f32 bend = 0; u32 wind = 0, mat = 0, style = 0, limb = 0;      // h：外接盒的半長（中心也是 c）；bend：樹枝最多吹得動多少。wind：0 不動、1 整株錯切、2 樹枝各自轉。mat、style、limb：在共用的表裡從第幾個開始
    u32 at[LK_COUNT][14] = {};                                                // 每種、每層的小叢從第幾個開始；最後一格是結尾
    u8 classes[LK_COUNT] = {}; u8 pad = 0;
};
struct LiveItem { f32 m[12]; Vec3 c; f32 r; f32 s; u32 tint, seed, model; f32 wind; u32 light, mask; f32 cal; };      // 放好的一件：矩陣（列優先）、世界座標的外接球、放大幾倍；光從第幾個頂點開始（減掉模型的起點）；光點的校正
struct LiveItemRec { f32 m[12]; u32 tint, seed; f32 wind; u32 kind; };        // 一件東西在貼圖裡的四格：矩陣三列；顏色、亂數、風吹得動多少、怎麼動（LiveModel::wind）| 光點的校正 × 100 << 8
static_assert(sizeof(LiveItemRec) == 64);
struct LiveGroup { Vec3 c; f32 r; u32 first, n; f32 big; u32 pad; };          // 靠在一起的十幾件，一起先檢查一次
struct LiveRec { u32 w[4]; };                                                 // 顯示卡讀的一筆

struct LeafField { Vec3 lo; f32 cell = 1; int n[3] = {1, 1, 1}; std::vector<u8> v{255}; };      // 全場景的葉子一起算的遮蔽（leafField）：格子的角落、一格多大、幾格；(v / 255)² 是剩幾成
struct LiveScene {
    LeafField field;
    std::vector<LiveRec> leaf, stem, blade, fuzz;
    std::vector<u32> vtx, idx;                                                // 固定網格：每個頂點 LIVE_VTX 個 u32
    std::vector<Vec4> limb; std::vector<f32> style;                           // 枝的支點與風；葉子的樣式（一筆 8 個數）
    std::vector<LiveCluster> cl; std::vector<LiveModel> models; std::vector<LiveItem> items; std::vector<LiveGroup> groups;
    // 加一個模型：植物的紀錄＋其餘的網格（limb：每個頂點是第幾塊枝；flat：布的平面座標一格多大）。matKind：每個材質槽的種類；group：用哪一個程式畫
    u32 add(const Foliage& f, const Mesh* solid, const std::vector<u8>& solidLimb, f32 flat, const std::vector<u32>& matKind, const std::vector<u32>& group, const std::vector<Vec4>& limbs, u32 matBase, f32 back = 1);
    void place(const Mat34& m, u32 model, Vec3 tint, u32 seed, f32 wind, u32 light, u32 mask, f32 cal = 1);
    void finish();                                                            // 全部放好之後：照位置排、分組
    std::vector<u32> potOf() const;                                          // 盆栽是分開的好幾件：葉子、盆、莖、墊在葉子裡的球。每一件屬於哪個盆（盆是第幾件）；不是盆栽的是 ~0
    std::vector<LiveItemRec> itemRecs() const;
};
const u32 LIVE_VTX = 5;                                                       // x|y、z|枝、法線、顏色、槽|苔|縫|乾
const f32 LIVE_STEP = 1.0f / 2048;                                            // 位置的一格（公尺）

void liveBuild(const LiveSrc& src, LiveScene& out, bool all = true);          // 內容 → 分好叢的清單。all：連 LeafField 也算（最大的場景一百多毫秒）

// 葉子之間互相遮多少（0 位元組：載入時算）：某個位置比周圍四十公分的空間暗多少
struct LeafShade {
    Vec3 lo; int n[3] = {1, 1, 1}; f32 cell = 1; std::vector<f32> v;
    LeafShade() {}
    LeafShade(const std::vector<LeafRec>& L, const Box3& bb);
    LeafShade(const std::vector<Vec4>& p, const Box3& bb, f32 least, f32 most, f32 R, f32 dark) { cast(p, bb, least, most, R, dark); }
    size_t id(int x, int y, int z) const { return ((size_t)z * n[1] + y) * n[0] + x; }
    void at(Vec3 p, int* k) const { const Vec3 q = (p - lo) / cell; for (int i = 0; i < 3; i++) k[i] = mclamp((int)(q[i] + 0.5f), 0, n[i] - 1); }      // 最近的一格
    void fall(const std::vector<f32>& a, int R, f32 dark);                    // a：每一格有多少擋光的面積 → v：剩多少光，再除以周圍 R 格的平均（0：不除）
    f32 get(Vec3 p) const;
private:
    void cast(const std::vector<Vec4>& p, const Box3& bb, f32 least, f32 most, f32 R, f32 dark);      // p：位置、擋光的面積；格子至少多大、最多幾格；和周圍 R 公尺比；周圍暗到剩 dark 以下的當作剩 dark
    void blur(std::vector<f32>& a, int ax, int R) const;
};

struct LiveQuality {
    f32 leafPx = 6, leafNear = 16, pinnaNear = 34, leafTri = 9;               // 葉子在畫面上至少幾個像素長（再小就少畫幾片、放大補回來）；多大才用完整的形狀；小於多少只用一個三角形
    f32 bladePx = 1.3f, blade2 = 22, blade4 = 60;                             // 草葉至少幾個像素寬；多高才分兩節、四節
    f32 stemPx = 0.35f, stemTol = 0.6f, minPx = 3;                            // 莖的半徑小於這麼多像素就不畫；換粗的走線容許差幾個像素；整件小於幾個像素就不畫
    f32 soft = 0;                                                             // 影子圖用：離地每一公尺，影子邊緣糊掉多少公尺（那麼小的葉子不必一片片畫）
    f32 line = 0;                                                             // 莖在畫面上至少畫多粗（半徑，像素；plant.vert.glsl 的 uEye.w）：比這個細的少畫幾根，蓋住的面積才和真的一樣
    f32 leafLow = 2, most = 2.4e6f;                                           // 東西少的時候 leafPx 可以降到多低、一格大約畫幾個三角形（LiveCull::leafFit）
    f32 open = 0.8f, veil = 5, win = 1.2f, gap = 2;                           // 前面的東西擋住它，只剩幾成看得穿：這麼多以上照常畫，越少畫得越粗，最多粗幾倍；是一整個開口（窗、拱門）而不是零星的小洞時，最多粗幾倍；很大一叢、只知道裡面某處有開口時，最多粗幾倍
};
struct LiveView {
    f32 pl[6][4]; Vec3 eye; f32 ppm = 1000;                                   // 六個面（朝內）；眼睛；一公尺外的一公尺是幾個像素（影子圖：一公尺幾格）
    u32 ortho = 0, bit = 1, np = 6; LiveQuality q;                           // bit：這種視角看得到哪一類（1 鏡頭、2 會擋光）
    f32 ovp[16] = {}, px = 1, py = 1, move = 0, slack = 0, side[4] = {}; u32 occ = 0;      // 遮擋：讀回來的那一格深度是用哪個矩陣畫的、投影的兩個係數、鏡頭從那時起挪了多遠、結果還要沿用到再挪多遠；side：轉頭之後左、右、下、上多看到多寬（裁切空間）；occ：要不要用
    const u32* off = nullptr; u32 offN = 0;                                  // 這幾件不畫（擋在鏡頭和人中間的盆栽）
};
struct LiveInst { u32 first, item, base, mn; Vec3 o; f32 s; };                // 顯示卡的一叢：第一筆 | (這一叢有幾筆 - 1) << 24、哪一件（位置在另一張不變的貼圖裡）、樣式起點 | 枝起點 << 16、材質起點 | 畫幾筆 × 256 << 16；位置的起點、放大多少
static_assert(sizeof(LiveInst) == 32);
struct LiveDraw { u32 shape, per, first, count, idx, cnt, matKind; f32 d; };    // 一次繪製：每件幾筆（8 的倍數）、從第幾件開始、幾件；固定網格另外有索引範圍
const int LIVE_WIND = 32;                                                     // 風的小貼圖：這麼多格，鋪滿整個場景
void liveWind(Vec3 dir, f32 strength, f32 gust, f32 speed, Vec2 lo, f32 step, f32 t, f32* out);      // 和電影版同一個公式（World::windAt）；out：LIVE_WIND² 個 (x, z)
struct LiveCull {
    std::vector<LiveInst> inst; std::vector<LiveDraw> draws;
    f64 tris = 0; u32 seen = 0;
    void depth(const u8* q, u32 w, u32 h, bool more = false);                 // 前一兩格的深度，一小格四個數（web/live/glsl/far.frag.glsl）：整個躲在別的東西後面的不必畫，只從幾個小洞露出來的畫粗一點。more：鏡頭沒動，和前幾張合起來看（哪一張看得穿就算看得穿）
    void run(const LiveScene& s, const LiveView& v);                          // 鏡頭沒動就不必重算
    f32 leafFit(f32 lo, f32 hi, f32 most, f32 room = 1) const;                // 照上一次挑到的東西算：葉子畫到幾個像素（lo–hi），整格的三角形大約是 most 個；全部用 hi 畫就已經這麼多的時候，再多半成。room：兩個都乘這麼多
    bool hidden(const LiveView& v, Vec3 c, f32 r) const { return holes(v, c, Vec3(r * v.px, r * v.py, r), true).open <= 0; }      // 這顆球是不是整個躲在別的東西後面（只看 v 裡「遮擋」那幾項）
private:
    typedef f32 F4 __attribute__((vector_size(16))); typedef i32 I4 __attribute__((vector_size(16))); struct Q4 { F4 v; }; struct Ref { u32 item, cl; f32 n, s, d; }; std::vector<Ref> b_[LS_COUNT][8]; std::vector<u32> ord_;
    struct Lev { int w, h; std::vector<f32> z, o; }; std::vector<Lev> lev_; std::vector<Q4> far_;      // far_：每一小格四個距離，由遠到近；lev_：最遠的那個（z）和第四個（o：一半以上看得穿），一層一層縮小
    struct Pack { F4 x, y, z, r, size, hx, hy, hz; }; struct Layer { u32 at, a, e; u8 kind; f32 most, hi, lo; }; std::vector<Pack> pack_; std::vector<Layer> layer_; std::vector<u32> model_; const LiveScene* of_ = nullptr; size_t clusters_ = 0; f32 load_[32] = {}, px_ = 6; f64 leaves_ = 0;      // 每個模型從第幾層開始；most：這一層最大的；hi、lo：要畫的比例降到多少，這一層開始變少、全部不見。load_：看得到的葉子在畫面上多長（每大一倍分四格）的各有幾片；px_、leaves_：上一次的 leafPx、葉子用了幾個三角形
    struct Hole { f32 open; bool win, gap = false; };                         // 看得穿幾成；win：有哪一小格一半以上看得穿（一整個開口，不是零星的小洞）；gap：範圍很大，抽樣的那幾格沒有，但縮小的圖說裡面某處有
    void prep(const LiveScene& s); Hole look(const LiveView& V, f32 x0, f32 x1, f32 y0, f32 y1, f32 zn, bool whole) const; Hole holes(const LiveView& V, Vec3 c, Vec3 e, bool whole) const;      // e：裁切空間裡橫、直、遠近各伸出去多少
};

}  // namespace i2m
