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
std::vector<f32> nums(const std::string& s);                                  // "1280x720"、"0,1.2,3" → 數字
bool save(const std::string& path, const Image& im);                          // 存圖；寫不了會說出來
int report(Film& f);                                                          // 印出錯誤與提醒；有錯回 1
bool openFilm(const Args& a, Film& f);                                        // 讀影片（處理 --set、--fresh、--shots）；失敗會自己印
bool useShots(Film& f, const std::string& file);                              // 換成另一個檔案裡的鏡頭（播放器存的）
std::string selfPath();                                                       // 這個執行檔自己的路徑

int cmdRender(const Args& a);
int cmdPlay(const Args& a);
int cmdNew(const Args& a);
int cmdPalette(const Args& a);
int cmdMotion(const Args& a);
int cmdPerson(const Args& a);
int cmdList(const Args& a);

}  // namespace i2m
