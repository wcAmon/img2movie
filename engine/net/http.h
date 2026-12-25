// 很小的 HTTP/1.1＋WebSocket 伺服器：單一執行緒、poll()，只用 POSIX，不依賴任何函式庫。
// 給播放器用：網頁走 HTTP，畫面與操作走 WebSocket。從 mooso-engine 搬過來（同一個作者的程式），改了命名空間、加上可以挑對象的 onAccept。
// 沒有 TLS：設計給本機或自己的內部網路用，要放到外面請讓反向代理處理 https。
#pragma once
#include <functional>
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
};

struct NetServer {
    std::function<bool(const std::string& ip)> onAccept;                         // 剛連上就先看位址；回 false 直接關掉
    std::function<void(const HttpRequest&, HttpResponse&)> onHttp;
    std::function<bool(const HttpRequest&)> onWsAccept;                          // 回 true 才升級成 WebSocket
    std::function<void(int conn, const HttpRequest&)> onWsOpen;
    std::function<void(int conn)> onWsClose;
    std::function<void(int conn, const u8* data, size_t n, bool text)> onWsMessage;
    size_t maxBody = 1 << 20, maxConns = 1024, maxOut = 8 << 20;

    bool listen(const std::string& host, int port, std::string* err);
    void poll(int timeoutMs);                                                    // 處理一輪網路事件；回呼都在這裡面被呼叫
    bool wsSend(int conn, const void* data, size_t n, bool text = false);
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
        int file = -1; u64 left = 0;                                             // 正在串流的檔案與剩下的位元組數
        size_t waiting() const { return out.size() - sent + (size_t)left; }
    };
    std::vector<Conn> conns_;
    int lfd_ = -1, port_ = 0, nextId_ = 1, wfd_ = -1;
    Conn* find(int id);
    void handleHttp(Conn& c);
    void handleWs(Conn& c);
    void flush(Conn& c);
    void drop(Conn& c);
};

std::string sha1(const std::string& s);            // 20 個位元組
std::string base64(const u8* p, size_t n);
std::string httpDate();
std::string urlDecode(const std::string& s);
std::string queryValue(const std::string& query, const std::string& key);
const char* mimeType(const std::string& path);

}  // namespace i2m
