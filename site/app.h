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

struct SiteOpt { std::string db = "site.db", host = "127.0.0.1", url, proxy; int port = 8097; u64 limit = 0, cache = 256u << 20; };      // proxy：自己的反向代理從哪個位址連過來；空的＝沒有，標頭裡說的訪客位址一律不信

struct Site {
    Store st; NetServer net; Guard guard; SiteOpt opt;
    ~Site();
    bool open(const SiteOpt& o, std::string* err);                            // 開資料庫，把這一版的引擎放進去
    bool listen(std::string* err);
    void step(int ms);                                                        // 一輪：收發、回答算好的登入、有空就整理資料庫
    void handle(const HttpRequest& q, HttpResponse& r);
    bool admit(const HttpRequest& q, size_t bytes, HttpResponse& no);         // 內容還沒收之前先看：沒登入的人只能送很小的內容

    // ---- 內部 ----
    struct Asset { std::string type, tag; std::shared_ptr<const std::string> raw, gz; };
    struct Visit { std::string ip, base, host; bool https = false, admin = false; };      // 誰、從哪個網址來的
    struct Try { int conn = 0; std::string pass, saved, ip; bool https = false, ok = false; u64 turn = 0; f64 until = 0; };      // 一次登入。turn：排在第幾輪；until：資料庫在忙的話最晚試到什麼時候
    struct Wait { HttpRequest q; f64 next = 0, until = 0; };                  // 資料庫正被別的程式占著：這個要求過一會兒再做一次
    std::map<std::string, Asset> files; std::string ver, engineName, enginePath, csp, cspPlay; std::shared_ptr<const std::string> engineGz;      // 這一版的引擎直接從執行檔的記憶體送，資料庫還原成什麼樣子都拿得到
    // 登入要算一秒的幾分之一，在另一條執行緒一次算一個；其他人在 line 裡排隊，各位址輪流（turns：每一圈位址上次排到第幾輪；turn：現在第幾輪）。late：算對了、但是資料庫正被占著，還沒存進去的
    std::thread worker; std::mutex mu; std::condition_variable cv; std::deque<Try> todo, done; bool stop = false, busy = false; std::vector<Try> line; std::unordered_map<std::string, u64> turns; u64 turn = 0;
    std::vector<Try> late; std::vector<Wait> waits; f64 tidied = 0, shrunk = 0, patience = 8; bool more = false, told = false;      // patience：資料庫被占著的時候，一個要求最多試幾秒
    Visit visit(const HttpRequest& q); std::string cookie(const HttpRequest& q); bool sameSite(const HttpRequest& q, const Visit& v);
    void api(const HttpRequest& q, HttpResponse& r, const Visit& v); void login(const HttpRequest& q, HttpResponse& r, const Visit& v); bool answer(Try& t); void next(); void again(); Json state(const Visit& v);
    void file(const HttpRequest& q, HttpResponse& r, const Visit& v, const std::string& hash, bool cover);
    void home(HttpResponse& r, const Visit& v); void scene(HttpResponse& r, const Visit& v, const std::string& id); void admin(HttpResponse& r, const Visit& v); void lost(HttpResponse& r, const std::string& what);
    void page(HttpResponse& r, const std::string& html, bool mine, bool play = false); std::string tpl(const char* name); std::string meta(const Visit& v, const std::string& title, const std::string& about, const std::string& path, const std::string& cover, const char* css);
};

std::string esc(const std::string& s);                                        // 放進 HTML 之前一定要過這一關
std::string fillPage(const std::string& page, const std::map<std::string, std::string>& v);      // {{名稱}} 換成跳脫過的字；{{{名稱}}} 原樣放進去（只給這裡自己組的 HTML）
std::string lengthText(f64 seconds);                                          // 32 → "0:32"
std::string sizeText(u64 bytes);

}  // namespace i2m
