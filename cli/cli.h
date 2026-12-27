// 命令列各個指令共用的東西。
#pragma once
#include <stdlib.h>

#include "../engine/scene/film.h"

namespace i2m {

struct Args {
    std::vector<std::string> pos; std::vector<std::pair<std::string, std::string>> opt;
    bool has(const char* k) const { for (auto& o : opt) if (o.first == k) return true; return false; }
    std::string str(const char* k, const std::string& d = "") const { for (auto& o : opt) if (o.first == k) return o.second; return d; }
    f32 num(const char* k, f32 d) const { std::string s = str(k); return s.empty() ? d : (f32)atof(s.c_str()); }
};
// 命令列 → 參數。opts 是這個指令認得的選項，名字後面有 ! 的不收值：pack --quick 影片.json 的影片不會被當成 --quick 的值
inline Args readArgs(const std::vector<std::string>& v, const std::string& opts) {
    Args a; const std::string all = " " + opts + " help! ";
    for (size_t i = 0; i < v.size(); i++) {
        const std::string& s = v[i]; if (s == "-v") { gVerbose = true; continue; } if (s.rfind("--", 0) != 0) { a.pos.push_back(s); continue; }
        const size_t eq = s.find('='); if (eq != std::string::npos) { a.opt.push_back({s.substr(2, eq - 2), s.substr(eq + 1)}); continue; }
        const std::string n = s.substr(2); const bool takes = all.find(" " + n + "! ") == std::string::npos && i + 1 < v.size() && v[i + 1].rfind("--", 0) != 0 && v[i + 1] != "-v"; a.opt.push_back({n, takes ? v[++i] : ""});
    }
    return a;
}
std::vector<f32> nums(const std::string& s);                                  // "1280x720"、"0,1.2,3" → 數字
bool save(const std::string& path, const Image& im);                          // 存圖；寫不了會說出來
int report(Film& f);                                                          // 印出錯誤與提醒；有錯回 1
bool openFilm(const Args& a, Film& f);                                        // 讀影片（處理 --set、--fresh、--shots）；失敗會自己印
bool useShots(Film& f, const std::string& file);                              // 換成另一個檔案裡的鏡頭（播放器存的）
bool inRange(const std::string& ip, const std::string& cidr);                 // 位址在不在 192.168.0.0/16 這樣的範圍裡
bool hostOk(std::string host);                                                // 網頁的 Host 是不是位址或內部名稱（擋掉別的網站偷偷連進來）
bool safeName(const std::string& s);                                          // 可以當檔名嗎
std::string selfPath();                                                       // 這個執行檔自己的路徑

int cmdRender(const Args& a);
int cmdPlay(const Args& a);
int cmdNew(const Args& a);
int cmdPalette(const Args& a);
int cmdCamera(const Args& a);
int cmdMotion(const Args& a);
int cmdPack(const Args& a);
int cmdWalk(const Args& a);
int cmdExport(const Args& a);                                                 // export scene、export site
int exportSite(const Args& a);
int exportWebFiles(const Args& a);
int exportNomen(const Args& a);
struct Parcel;
bool makeScene(const std::string& film, const Args& a, const std::string& out, Parcel& p, std::string* err);      // 打包好的影片 → 一個 .i2m（export scene 和 export site 共用）
bool enginePage(const std::string& out, size_t* bytes);                       // 引擎的頁面和檔案寫進資料夾：index.html、app/
int cmdPerson(const Args& a);
int cmdFace(const Args& a);
int cmdList(const Args& a);

}  // namespace i2m
