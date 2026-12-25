// 把場景寫成 GLB（給 Blender 看、量、調攝影機）：每樣東西一個節點、每個鏡頭一台有動畫的攝影機、燈、太陽。
#pragma once
#include "film.h"

namespace i2m {
struct GlbExport { f32 t = 0; bool anim = true, hair = true; f32 keep = 1; std::vector<std::string> only, skip; };      // t：會變形的角色擺成哪一刻；keep：每個模型留下多少比例的三角形
bool exportGlb(Film& f, const std::string& path, const GlbExport& o, std::string* err, std::string* summary = nullptr);
}  // namespace i2m
