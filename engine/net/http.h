// 很小的 HTTP/1.1＋WebSocket 伺服器：單一執行緒、poll()，只用 POSIX（Linux、macOS），不依賴任何函式庫。
// 播放器用它送網頁、畫面和操作；自己架的網站（site/）用它給很多人看。從 mooso-engine 搬過來（同一個作者的程式），改了命名空間、加上可以挑對象的 onAccept。
// 沒有 TLS：要放到外面請讓反向代理處理 https。
// 很多人連的時候：每條連線一次只處理一個要求，上一個沒送完不讀下一個，所以收得慢的人只佔自己那條連線；大塊的內容用 data 共用同一份記憶體。
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../core/base.h"

namespace i2m {

struct HttpRequest {
    std::string method, path, query, body, peer;
    std::unordered_map<std::string, std::string> headers;      // 名稱一律小寫
    int conn = 0;
    std::string header(const char* name) const { auto it = headers.find(name); return it == headers.end() ? std::string() : it->second; }
};
struct HttpResponse {
    int status = 200;
    std::string type = "text/plain; charset=utf-8", body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string file;                                                            // 有填就串流這個檔案（支援 Range，影片可以拖時間軸），不用 body
    std::shared_ptr<const std::string> data;                                     // 有填就送這一塊（支援 Range），不用 body：一百個人要同一塊，記憶體裡也只有一份
    bool later = false;                                                          // 現在答不出來（例如交給別的執行緒算）：之後在同一條執行緒呼叫 reply()
};

struct NetServer {
    std::function<bool(const std::string& ip)> onAccept;                         // 剛連上就先看位址；回 false 直接關掉
    std::function<void(const HttpRequest&, HttpResponse&)> onHttp;
    std::function<bool(const HttpRequest&)> onWsAccept;                          // 回 true 才升級成 WebSocket
    std::function<void(int conn, const HttpRequest&)> onWsOpen;
    std::function<void(int conn)> onWsClose;
    std::function<void(int conn, const u8* data, size_t n, bool text)> onWsMessage;
    std::function<size_t(const HttpRequest& head)> bodyLimit;                    // 標頭到齊時問一次：這個要求最多收多少內容（沒設就是 maxBody）
    size_t maxBody = 1 << 20, maxConns = 1024, maxOut = 8 << 20;
    size_t maxPerIp = 0;                                                         // 同一個位址最多幾條連線（0＝不限；本機不算：反向代理都從本機連過來）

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
        size_t waiting() const { return out.size() - sent + (size_t)left; }
    };
    std::vector<Conn> conns_;
    int lfd_ = -1, port_ = 0, nextId_ = 1, wake_[2] = {-1, -1};
    bool full_ = false;                                                          // 檔案代號用完了：這一輪先不收新的連線
    Conn* find(int id);
    void handleHttp(Conn& c);
    void respond(Conn& c, HttpResponse& r);
    void refuse(Conn& c, int status);
    void handleWs(Conn& c);
    void flush(Conn& c);
    void drop(Conn& c);
};

std::string sha1(const std::string& s);            // 20 個位元組
std::string base64(const u8* p, size_t n);
std::string httpDate();
bool sameTag(const std::string& ifNoneMatch, const std::string& tag);            // 瀏覽器手上那一份還是新的嗎（tag 含引號）
std::string urlDecode(const std::string& s);
std::string queryValue(const std::string& query, const std::string& key);
const char* mimeType(const std::string& path);

}  // namespace i2m
