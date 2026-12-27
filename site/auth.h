// 管理者的密碼和登入：雜湊自己寫，用公開的測試向量對過（tests/site.cpp）。
// 密碼用 scrypt 存（又慢又吃記憶體，偷到資料庫也很難一個一個猜）；登入憑證是 32 個隨機位元組，資料庫裡只存它的 SHA-256。
#pragma once
#include <string>
#include <unordered_map>

#include "../engine/net/http.h"

namespace i2m {

std::string sha256(const std::string& s);                                     // 32 個位元組（FIPS 180-4）
std::string hmac256(const std::string& key, const std::string& s);            // RFC 2104
std::string pbkdf2(const std::string& pass, const std::string& salt, u32 rounds, size_t n);      // PBKDF2-HMAC-SHA256（RFC 8018）
std::string scrypt(const std::string& pass, const std::string& salt, u32 logN, u32 r, u32 p, size_t n);      // RFC 7914；參數太大或記憶體不夠就回空字串
std::string randomBytes(size_t n);                                            // 作業系統的亂數；拿不到就直接結束程式（不能用猜得到的數代替）
std::string hexOf(const std::string& s);
bool unhex(const std::string& s, std::string& out);
bool sameBytes(const std::string& a, const std::string& b);                   // 花的時間和「第幾個字開始不一樣」無關

std::string makePass(const std::string& pass);                                // "scrypt$15$8$3$鹽$雜湊"
bool checkPass(const std::string& pass, const std::string& saved);
std::string weakPass(const std::string& pass);                                // 太短、太好猜：回一句原因；可以用就回空字串

// 猜密碼的人要等：同一個位址錯 5 次就停 30 秒，之後每錯一次加倍，最多 15 分鐘。
// 開始算之前就先記一次錯，對了才清掉：不然在第一個答案出來之前，同時可以送一千個。
// 位址照 netOf 算：IPv6 只看前 64 位元。再大一圈的範圍（一條線路常常有 256 段以上的 64 位元）也記著錯幾次，但是不擋人，只用來決定排隊滿了先丟誰。
struct Guard {
    struct Who { int bad = 0; f64 until = 0, last = 0; bool known = false; };      // known：從這裡登入成功過
    std::unordered_map<std::string, Who> who;
    f64 wait(const std::string& ip, f64 now) const { const auto it = who.find(netOf(ip)); return it == who.end() ? 0 : mmax(0.0, it->second.until - now); }      // 還要等幾秒
    void miss(const std::string& ip, f64 now);
    void undo(const std::string& ip);                                         // 剛剛那一次沒有真的算（排隊時被請走），不算錯
    void good(const std::string& ip) { Who w; w.known = true; who[netOf(ip)] = w; }
    i64 rank(const std::string& ip) const;                                    // 排隊滿了先丟誰：越大越先丟。登入成功過的地方最後才丟
};

}  // namespace i2m
