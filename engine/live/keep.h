// 打包時最久的兩步（場景的光、人物的變形和光）做好就留一份在快取裡，同樣的內容再打包一次直接拿來用。
// 鑰匙是「會影響結果的每一樣東西」接成的一長串字：影片檔的內容、選項、這個程式本身。整串存在檔案裡，一字不差才用，不是只比雜湊。
// 做的時候讀過的每一個檔案、內容的雜湊也一起存：用之前全部再看一次，有一個不一樣就不用。
// 多算一樣東西進去，頂多少用到幾次；漏了一樣，就會拿到錯的光。所以有疑問的一律算進去
#pragma once
#include "castbake.h"
#include "gather.h"

namespace i2m {

struct KeptScene { LiveSrc S; };                                             // 場景：減好面、烘好光的樣子
struct KeptCast { LiveCast C; std::vector<Material> mats; CastSteps st; };   // 人物：全部的變形和光
// 鑰匙。G：只有場景的那一份影片，S：減好面、還沒烘光的樣子，area、W：走得到的範圍（角色走到哪裡會影響它，它決定哪些地方要留得細）
std::string keyScene(const Film& G, const LiveSrc& S, const Box3& area, const WalkMap& W, const LiveGather& o);
// S：烘好光的場景。人物身上的光是和場景裡的光點比出來的，所以場景的光重烘過，人物也要重算
std::string keyCast(const Film& F, const LiveSrc& S, const CastBake& o, bool people);
// F：放在哪個場景的快取裡。what：檔名開頭的英文字。now：這一次到目前為止讀過的檔案（FileLog）。讀不到、鑰匙不一樣、哪個檔案變了、檔案壞了都回 false，out 不動
bool keepLoad(const Film& F, const char* what, const std::string& key, const FileLog& now, KeptScene& out);
bool keepLoad(const Film& F, const char* what, const std::string& key, const FileLog& now, KeptCast& out);
void keepSave(const Film& F, const char* what, const std::string& key, const FileLog& read, const KeptScene& v);
void keepSave(const Film& F, const char* what, const std::string& key, const FileLog& read, const KeptCast& v);

}  // namespace i2m
