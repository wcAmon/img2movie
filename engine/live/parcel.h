// 一個場景一個檔（.i2m）：把打包好的場景裝成單一個檔案，上傳到自己架的網站或 Nomen Land 的房間。瀏覽器的讀法在 web/live/parcel.mjs。
//   位元組 0–3   "I2M1"
//   4–7          目錄的長度 n（u32，小端）
//   8 – 8+n      目錄（UTF-8 JSON）：{"v":1,"id":"ruins","title":"…","meta":{"about":"…","cover":"封面那一包的雜湊"},"list":{scene.json 的原文},"pieces":[["雜湊",位元組數],…]}
//   之後         每一包的內容，照 pieces 的次序直接接在一起
// 檔案是別人給的，所以讀的時候每一項都檢查：長度、雜湊、目錄裡提到的包有沒有都在、數字在不在範圍裡。
// 目錄只收照規定寫的 JSON，同一個鍵寫兩次、有註解的都不收：不然檢查的程式和之後用的程式會看到不一樣的東西。
// meta 只認得 about 和 cover，其他欄位不會留下來。只用到 core 和 net，不需要顯示卡。
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "../core/json.h"

namespace i2m {

constexpr size_t PARCEL_HEAD = 2u << 20, PARCEL_PIECE = 4u << 20, PARCEL_COUNT = 8000;      // 目錄最大、一包最大、最多幾包（現在的場景大約 10 KB、0.5 MB、80 包）
constexpr f64 PARCEL_SECONDS = 86400;                                         // 影片最長一天

std::string pieceName(const std::string& data);                               // 用內容的雜湊命名（SHA-1 前 12 個位元組，24 個十六進位字）：內容一樣，名字就一樣
bool goodPiece(const std::string& name);                                      // 看起來是不是那樣的名字
bool goodId(const std::string& id);                                           // 場景的代號：小寫英文、數字、減號，1–40 個字；會出現在網址裡
std::string makeId(const std::string& name);                                  // 從資料夾名稱湊一個代號；湊不出來（例如全是中文）就用雜湊
bool goodText(const std::string& s, size_t most);                             // 可以拿來顯示的文字：正確的 UTF-8、沒有控制字元（換行可以）、不超過 most 個位元組
std::string rawValue(const std::string& json, const char* key);               // 物件最外層某一項的原文，一個字都不改（數字重新印一次可能會不一樣）
const char* pictureType(const std::string& d, int* w = nullptr, int* h = nullptr);      // 封面只收 JPEG、PNG、WebP：看內容的開頭，不看副檔名。不是就回空指標

struct Parcel {
    std::string id, title, about, cover, list;                                // list：scene.json 的原文
    std::vector<std::pair<std::string, u32>> pieces;                          // 雜湊、位元組數
    f64 seconds = 0;                                                          // 影片多長（從 list 讀出來的）
    u64 bytes() const { u64 n = 0; for (auto& p : pieces) n += p.second; return n; }
};
bool parseParcel(const std::string& dir, Parcel& p, std::string* err);        // 目錄的文字 → 檢查過的內容
std::string parcelHead(const Parcel& p);                                      // → 檔案開頭（"I2M1"＋長度＋目錄）；meta 由 about 和 cover 組成
bool writeParcel(const std::string& path, const Parcel& p, const std::function<bool(const std::string& name, std::string& data)>& piece, std::string* err);
// 讀檔：先給目錄（回 false 就停），再一包一包給（雜湊對過了）
bool readParcel(const std::string& path, Parcel& p, const std::function<bool(const std::string& name, const std::string& data)>& piece, std::string* err);

}  // namespace i2m
