// 很小的 HTTP/1.1＋WebSocket 伺服器：單一執行緒、poll()，只用 POSIX（Linux、macOS），不依賴任何函式庫。
// 播放器用它送網頁、畫面和操作；自己架的網站（site/）用它給很多人看。從 mooso-engine 搬過來（同一個作者的程式），改了命名空間、加上可以挑對象的 onAccept。
// 沒有 TLS：要放到外面請讓反向代理處理 https。
// 很多人連的時候：
//   每條連線一輪只處理一個要求，上一個沒送完不讀下一個：一直要、又不收的人只會塞住自己那條
//   大塊的內容用 data 或 read 共用同一份記憶體；一個位址最多幾條連線、收得多慢要斷，都有上限；滿了就請佔最多的那個位址裡最久沒動靜的離開
//   交給系統不等於送到了：系統的緩衝區裡還有他沒收的，就還算他佔著，回完就關的連線也等他收完才關
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../core/base.h"

namespace i2m {

struct HttpRequest {
    std::string method, path, query, body, peer;                // peer：連線的位址
    std::string client; bool https = false;                      // 訪客的位址、他用的是不是 https。平常 client 就是 peer；連線是從自己的反向代理（NetServer::proxy）來的，才聽標頭說的
    std::unordered_map<std::string, std::string> headers;      // 名稱一律小寫
    int conn = 0;
    std::string header(const char* name) const { auto it = headers.find(name); return it == headers.end() ? std::string() : it->second; }
};
struct HttpPart { std::shared_ptr<const std::string> data; size_t at = 0, n = 0; };      // 一塊共用記憶體裡的一段
struct HttpResponse {
    int status = 200;
    std::string type = "text/plain; charset=utf-8", body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string file;                                                            // 有填就串流這個檔案（支援 Range，影片可以拖時間軸），不用 body
    std::shared_ptr<const std::string> data;                                     // 有填就送這一塊（支援 Range），不用 body：一百個人要同一塊，記憶體裡也只有一份
    // 放在別處的大塊內容：先說一共多大，真的要送才去拿，一次一段。HEAD、304 不會拿，Range 只拿那一段。
    // read(從哪裡, 最多幾個位元組)：回那一段在哪塊記憶體裡（可以比要的少，會再來拿）；拿不到就回空的，連線會斷掉
    u64 size = 0; std::function<HttpPart(u64 at, u64 most)> read;
    bool later = false;                                                          // 現在答不出來（例如交給別的執行緒算）：之後在同一條執行緒呼叫 reply()
};

struct NetServer {
    std::function<bool(const std::string& ip)> onAccept;                         // 剛連上就先看位址；回 false 直接關掉
    std::function<void(const HttpRequest&, HttpResponse&)> onHttp;
    std::function<bool(const HttpRequest&)> onWsAccept;                          // 回 true 才升級成 WebSocket
    std::function<void(int conn, const HttpRequest&)> onWsOpen;
    std::function<void(int conn)> onWsClose;
    std::function<void(int conn, const u8* data, size_t n, bool text)> onWsMessage;
    std::function<bool(const HttpRequest& head, size_t bytes, HttpResponse& no)> admit;      // 標頭到齊、內容還沒收：這麼多內容要不要收。回 false 就用 no 回答（沒設就是不超過 maxBody 都收）
    size_t maxBody = 1 << 20, maxConns = 1024, maxOut = 8 << 20;
    std::string proxy;                                                           // 自己的反向代理從哪個位址連過來（空的＝沒有）。只有它說的 X-Forwarded-For、X-Forwarded-Proto 才算數
    size_t maxEach = 0;                                                          // 同一個位址最多幾條連線（0＝不限）。一條連線一次只送一份，所以也是同時送幾份的上限；經過代理的照訪客的位址算
    // 收得太慢就斷。手機訊號很差的時候（2G、3G 的邊緣）一秒大約 10–25 KB，網頁同時收 6 份，一份分到 2–4 KB。
    // 所以下限訂成：同一個位址加起來每秒 8 KB，分到每一份最少 2 KB；先給一分鐘的份量當餘裕，之後落後的慢慢扣，扣完才斷。
    // 完全收不到東西的，30 秒就斷（和以前一樣）。
    f64 slowAll = 8192, slowEach = 2048, slowRoom = 60 * 8192;
    // 系統的網路緩衝是整台電腦共用的（Mac 一共大約 430 MB，用完了連別的程式都不能上網）。連線多的時候，新來的每一條分少一點：
    // 照這個總量平分，但是最少 32 KB。四千條都不收，系統大約留著 160 MB
    size_t pool = 16 << 20;

    bool listen(const std::string& host, int port, std::string* err);
    void poll(int timeoutMs);                                                    // 處理一輪網路事件；回呼都在這裡面被呼叫
    bool wsSend(int conn, const void* data, size_t n, bool text = false);
    void reply(int conn, HttpResponse& r);                                       // 回答先前說「later」的那個要求（那條連線已經斷了就不理）
    void wake();                                                                 // 別的執行緒叫醒正在等的 poll()（其他函式都只能在同一條執行緒用）
    void closeConn(int conn);
    int port() const { return port_; }
    size_t wsCount() const;
    size_t pending(int conn);                                                    // 還沒送出去的位元組數（對方收得慢就先別再塞畫面）
    void shutdown();
    ~NetServer() { shutdown(); }

    // ---- 內部 ----
    struct Conn {
        int fd = -1, id = 0; bool ws = false, closing = false, dead = false; std::string in, out, frag, peer; int fragOp = 0; f64 born = 0, active = 0;
        size_t sent = 0;                                                         // out 裡已經送掉的前段（整段送完才清掉，免得大檔一直搬記憶體）
        int file = -1; u64 left = 0;                                             // 正在串流的檔案；檔案或 data 還剩幾個位元組
        std::shared_ptr<const std::string> data; size_t at = 0;                  // 正在送的共用內容，送到哪裡
        std::shared_ptr<HttpRequest> now; size_t need = 0;                       // 標頭已經看完、還在收內容的要求；內容一共幾個位元組
        bool later = false, head = false, last = false; std::string range, ifRange;      // later：等 reply()；這個要求是不是 HEAD、回完要不要斷線、只要哪一段
        f64 due = 0;                                                             // 這一步（收標頭、收內容、送出去）最晚什麼時候要做完（0＝沒有期限）
        bool drain = false;                                                      // 已經回絕，把對方還在送的東西讀掉一下再斷（馬上斷的話，對方會看不到回答）
        std::string who; bool via = false;                                       // 算誰的（netOf 的結果）；via：從反向代理來的，一條連線輪流替很多人送，做完一個要求就先不算誰的
        std::function<HttpPart(u64, u64)> read; u64 next = 0; size_t have = 0;    // 內容從哪裡拿、下一段從哪裡開始；手上這一段（data 的 at 開始）還剩幾個位元組
        f64 room = 0;                                                            // 還能落後多少個位元組
        size_t blank = 0; bool more = false; u64 did = 0;                        // 要求前面有幾個空行；in 裡可能還有下一個要求；最近一次做事是哪一輪
        size_t held = 0; bool half = false;                                      // 已經交給系統、他可能還沒收到的（每秒問一次系統）；half：他不會再說話了，只等他收完
        size_t waiting() const { return out.size() - sent + (size_t)left; }      // 還沒交給系統的
        bool owes() const { return waiting() > 0 || held > 0; }
    };
    std::vector<Conn> conns_;
    int lfd_ = -1, port_ = 0, nextId_ = 1, wake_[2] = {-1, -1};
    bool full_ = false; f64 dry_ = 0;                                            // 位子或檔案代號用完了：這一輪先不收新的連線；系統的網路緩衝用完了：這個時間以前先不送
    std::unordered_map<std::string, size_t> count_; u64 round_ = 0; f64 ticked_ = 0, looked_ = 0;      // 每個位址現在幾條連線
    std::unordered_set<std::string> tried_;                                      // 這一秒找過、沒有連線可以請走的位址
    Conn* find(int id);
    void handleHttp(Conn& c);
    void respond(Conn& c, HttpResponse& r);
    void refuse(Conn& c, HttpResponse& r); void refuse(Conn& c, int status) { HttpResponse r; r.status = status; refuse(c, r); }
    void own(Conn& c, const std::string& who);
    bool evict(const std::string& who, f64 now);                                 // 請幾條兩秒以上沒動靜的離開：who 空的就從佔最多的位址開始；沒有可以請的就回 false
    void handleWs(Conn& c);
    void flush(Conn& c);
    void drop(Conn& c);
    void end(Conn& c);                                                           // 好好地關：系統裡還有他沒收的就先留著等他收完
    void cut(Conn& c);                                                           // 趕走：還沒送到的也一起丟掉。一般的關法，系統會把緩衝區裡的幾百 KB 留到對方收完為止
};

size_t inKernel(int fd);                           // 系統替這條連線留著、對方還沒收到的位元組數
std::string sha1(const std::string& s);            // 20 個位元組
std::string base64(const u8* p, size_t n);
std::string httpDate();
bool goodIp(const std::string& s);                                               // 寫法正確的 IPv4 或 IPv6 位址
std::string netOf(const std::string& ip, bool wide = false);                     // 算同一個人的範圍：IPv4 是整個位址，IPv6 看前 64 位元（一般人家裡就有一整段，換後半不用錢）。wide：再大一圈（IPv4 前 24、IPv6 前 48 位元）
bool sameTag(const std::string& ifNoneMatch, const std::string& tag);            // 瀏覽器手上那一份還是新的嗎（tag 含引號）
std::string urlDecode(const std::string& s);
std::string queryValue(const std::string& query, const std::string& key);
const char* mimeType(const std::string& path);

}  // namespace i2m
