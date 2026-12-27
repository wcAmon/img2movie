// 網站本身：網址對應到什麼、誰可以做什麼、頁面長什麼樣子。
//   /                    場景清單            /s/<代號>              一個場景（可以帶 ?t=12.5）
//   /admin               管理                /app/<版本>/<檔名>     網頁的程式和樣式
//   /engine/<雜湊>.wasm  引擎（資料庫直接送）  /p/<雜湊>              場景的一包     /cover/<雜湊>  封面
//   /api/…               登入和修改（POST，要從同一個網站的頁面送出）
#pragma once
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include "../engine/net/http.h"
#include "auth.h"
#include "store.h"

namespace i2m {

struct SiteOpt { std::string db = "site.db", host = "127.0.0.1", url; int port = 8097; u64 limit = 0, cache = 256u << 20; };

struct Site {
    Store st; NetServer net; Guard guard; SiteOpt opt;
    ~Site();
    bool open(const SiteOpt& o, std::string* err);                            // 開資料庫，把這一版的引擎放進去
    bool listen(std::string* err);
    void step(int ms);                                                        // 一輪：收發、回答算好的登入、有空就整理資料庫
    void handle(const HttpRequest& q, HttpResponse& r);
    size_t bodyLimit(const HttpRequest& q);                                   // 沒登入的人只能送很小的內容

    // ---- 內部 ----
    struct Asset { std::string type, tag; std::shared_ptr<const std::string> raw, gz; };
    struct Visit { std::string ip, base, host; bool https = false, admin = false; };      // 誰、從哪個網址來的
    struct Try { int conn = 0; std::string pass, saved, ip; bool https = false, ok = false; };
    std::map<std::string, Asset> files; std::string ver, engineName, enginePath, csp, cspPlay;
    std::thread worker; std::mutex mu; std::condition_variable cv; std::deque<Try> todo, done; bool stop = false; f64 tidied = 0, shrunk = 0; bool more = false;
    Visit visit(const HttpRequest& q); std::string cookie(const HttpRequest& q); bool sameSite(const HttpRequest& q, const Visit& v);
    void api(const HttpRequest& q, HttpResponse& r, const Visit& v); void login(const HttpRequest& q, HttpResponse& r, const Visit& v); void answer(Try& t); Json state(const Visit& v);
    void home(HttpResponse& r, const Visit& v); void scene(HttpResponse& r, const Visit& v, const std::string& id); void admin(HttpResponse& r, const Visit& v); void lost(HttpResponse& r, const std::string& what);
    void page(HttpResponse& r, const std::string& html, bool mine, bool play = false); std::string tpl(const char* name); std::string meta(const Visit& v, const std::string& title, const std::string& about, const std::string& path, const std::string& cover, const char* css);
};

std::string esc(const std::string& s);                                        // 放進 HTML 之前一定要過這一關
std::string fillPage(const std::string& page, const std::map<std::string, std::string>& v);      // {{名稱}} 換成跳脫過的字；{{{名稱}}} 原樣放進去（只給這裡自己組的 HTML）
std::string lengthText(f64 seconds);                                          // 32 → "0:32"
std::string sizeText(u64 bytes);

}  // namespace i2m
