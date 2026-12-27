// 動作的共用零件：骨架姿勢、沿路線走、髮束模擬、程式化髮絲的輸出、逐格快取。
#pragma once
#include "../gen/horse.h"
#include "../gen/human.h"
#include "../scene/film.h"

namespace i2m {

struct Rig {                                                                  // 骨架的「局部旋轉」→ 世界姿勢
    const Skeleton* s = nullptr; std::vector<Quat> r; std::vector<Vec3> off; Xf root;
    void init(const Skeleton& sk) { s = &sk; r.assign(sk.b.size(), Quat()); off.assign(sk.b.size(), Vec3()); }
    void reset() { std::fill(r.begin(), r.end(), Quat()); std::fill(off.begin(), off.end(), Vec3()); root = Xf(); }
    void solve(Pose& p, size_t from = 0) const;                               // root 是「模型座標 → 世界」
};
struct Follow {                                                               // 沿路線走：走了幾公尺 ↔ 時間
    const Polyline* line = nullptr; f32 start = 0, side = 0, sc = 1; std::vector<Vec2> speed{{0, 1.1f}};      // sc：路線的座標要乘多少才是世界座標（把人放大縮小用）
    f32 dist(f32 t) const;                                                    // 第 t 秒走到幾公尺（速度曲線積分）
    Vec3 dir(f32 d) const { const Vec3 v = xz(line->at(d + 0.25f / sc) - line->at(d - 0.25f / sc)); return len2(v) > 1e-8f ? norm(v) : line->dir(d); }      // 朝哪裡走：前後各 25 公分連起來，連續地轉（Polyline::dir 在每個折點會跳半度，離路中線越遠看得越清楚）
    Xf at(const World& w, f32 d, f32 smooth) const;                           // 走了 d 公尺時的位置與朝向；高度取前後 smooth 公尺的平均
    Vec3 on(f32 d, f32 across) const { return line->at(d) + cross(dir(d), Vec3(0, 1, 0)) * across; }         // 路上 d 公尺、偏右 across 公尺的地方（高度是路線自己的）
};

// 逐格快取：每格 n 個點，世界座標。查詢時在兩格之間內插
struct PointCache {
    size_t n = 0; f32 fps = 24, t0 = 0; int frames = 0; std::vector<Vec3> p;
    void init(size_t n_, const World& w) { n = n_; fps = w.fps; t0 = w.simT0(); f32 dur = w.simSpan(); frames = (int)ceilf(dur * fps) + 3; p.resize(n * (size_t)frames); }
    Vec3* frame(int f) { return &p[(size_t)f * n]; }
    void sample(f32 t, std::vector<Vec3>& out) const;
    bool save(const std::string& path) const; bool load(const std::string& path, size_t n_, const World& w);
};
struct HairSimOpt { f32 gravity = 9.8f, damp = 2.5f, wind = 1.0f, bend = 0.15f; int sub = 6; f32 preroll = 1.2f; f32 shape = 0; int shapeN = 6; };      // shape：剛離開頭皮的那幾段有多想維持梳好的形狀
// 引導髮：一串質點，根部釘在骨頭上。collide 把點推出身體
void simHair(const HairSet& h, const Skeleton& sk, const World& w, const std::function<void(f32, Pose&)>& poseAt, const std::function<void(const Pose&, const HairRoot&, Vec3&)>& collide, const HairSimOpt& o, PointCache& out, const std::function<void(const Pose&, const HairRoot&, f32, Vec3&)>& cover = {});      // cover：和會動的東西（衣服）碰撞，多給時間
size_t badHair(const PointCache& c, int pts);                                 // 有幾條引導髮算壞了（NaN）
Mesh hairMesh(const HairSet& h);                                              // 拓樸與不變的屬性
void writeHair(const HairSet& h, const std::vector<Vec3>& guides, const Skeleton& sk, const Pose& pose, SkinOut out);
HairDesc hairDesc(const HairSet& h);                                          // 給顯示卡展開用的靜態資料（和 writeHair 同一個算法）
void hairGuides(const HairSet& h, const std::vector<Vec3>& guides, const Pose& pose, HairMap out);
std::string cacheKey(const World& w, const std::string& what, const std::string& deps);
std::string hashOf(const void* p, size_t n);                                  // 一塊記憶體的指紋（十六進位）
// 骨架在模擬的這段時間裡怎麼動的指紋：看著誰、手跟著什麼、踩在哪裡都已經算在裡面，快取不必一項一項列
std::string motionKey(const World& w, f32 preroll, const std::function<void(f32, Pose&)>& pose);

inline f32 ease(f32 x) { x = msat(x); return x * x * (3 - 2 * x); }
}  // namespace i2m
