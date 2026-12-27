#include "http.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0            // 舊的 macOS 沒有這個；SIGPIPE 在 listen() 裡已經關掉
#endif

namespace i2m {
namespace {
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }
std::string trim(const std::string& s) { size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? std::string() : s.substr(a, b - a + 1); }
const char* statusText(int s) {
    switch (s) {
    case 101: return "Switching Protocols"; case 200: return "OK"; case 204: return "No Content"; case 206: return "Partial Content"; case 303: return "See Other"; case 304: return "Not Modified"; case 308: return "Permanent Redirect";
    case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found"; case 405: return "Method Not Allowed"; case 409: return "Conflict"; case 413: return "Payload Too Large";
    case 416: return "Range Not Satisfiable"; case 422: return "Unprocessable Content"; case 429: return "Too Many Requests"; case 431: return "Request Header Fields Too Large"; case 500: return "Internal Server Error";
    case 501: return "Not Implemented"; case 503: return "Service Unavailable"; case 505: return "HTTP Version Not Supported"; case 507: return "Insufficient Storage";
    default: return "Error";
    }
}
bool digits(const std::string& s) { return !s.empty() && s.size() < 19 && s.find_first_not_of("0123456789") == std::string::npos; }
void prepare(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); fcntl(fd, F_SETFD, FD_CLOEXEC); }      // 不等人；不傳給子程序
u32 rol(u32 v, int n) { return (v << n) | (v >> (32 - n)); }
}  // namespace

std::string sha1(const std::string& s) {
    u32 h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    std::string m = s;
    u64 bits = (u64)s.size() * 8;
    m.push_back((char)0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((char)(bits >> (i * 8)));
    for (size_t o = 0; o < m.size(); o += 64) {
        u32 w[80];
        for (int i = 0; i < 16; i++) w[i] = (u32)(u8)m[o + i * 4] << 24 | (u32)(u8)m[o + i * 4 + 1] << 16 | (u32)(u8)m[o + i * 4 + 2] << 8 | (u32)(u8)m[o + i * 4 + 3];
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            u32 f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; } else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; } else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            u32 t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string out(20, 0);
    for (int i = 0; i < 5; i++) for (int k = 0; k < 4; k++) out[(size_t)i * 4 + k] = (char)(h[i] >> (24 - k * 8));
    return out;
}
std::string base64(const u8* p, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o; o.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) { u32 v = (u32)p[i] << 16 | (i + 1 < n ? (u32)p[i + 1] << 8 : 0) | (i + 2 < n ? (u32)p[i + 2] : 0); o += T[v >> 18]; o += T[(v >> 12) & 63]; o += i + 1 < n ? T[(v >> 6) & 63] : '='; o += i + 2 < n ? T[v & 63] : '='; }
    return o;
}
std::string urlDecode(const std::string& s) {
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }; std::string o;
    for (size_t i = 0; i < s.size(); i++) { if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { o += (char)(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; } else o += s[i] == '+' ? ' ' : s[i]; }
    return o;
}
std::string queryValue(const std::string& q, const std::string& key) {
    for (size_t a = 0; a < q.size();) { size_t b = mmin(q.find('&', a), q.size()), e = q.find('=', a); if (e != std::string::npos && e < b && q.substr(a, e - a) == key) return urlDecode(q.substr(e + 1, b - e - 1)); a = b + 1; }
    return "";
}
std::string httpDate() {
    char buf[64]; time_t t = time(nullptr); tm g; gmtime_r(&t, &g);
    strftime(buf, sizeof buf, "%a, %d %b %Y %H:%M:%S GMT", &g);
    return buf;
}
bool goodIp(const std::string& s) { u8 b[16]; return s.size() < 46 && (inet_pton(AF_INET, s.c_str(), b) == 1 || inet_pton(AF_INET6, s.c_str(), b) == 1); }
std::string netOf(const std::string& ip, bool wide) {
    u8 b[16]; const u8* p = b; size_t n = 0; char kind = '4'; static const u8 IN6[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (inet_pton(AF_INET, ip.c_str(), b) == 1) n = wide ? 3 : 4; else if (inet_pton(AF_INET6, ip.c_str(), b) != 1) return ip; else if (!memcmp(b, IN6, 12)) { p = b + 12; n = wide ? 3 : 4; } else { kind = '6'; n = wide ? 6 : 8; }      // ::ffff:1.2.3.4 其實是 IPv4
    std::string o(1, kind); for (size_t i = 0; i < n; i++) o += strf("%02x", p[i]); return o;
}
bool sameTag(const std::string& have, const std::string& tag) {
    for (size_t i = 0; i < have.size();) { size_t e = mmin(have.find(',', i), have.size()); std::string t = trim(have.substr(i, e - i)); if (t.rfind("W/", 0) == 0) t = t.substr(2); if (t == "*" || t == tag) return true; i = e + 1; }
    return false;
}
const char* mimeType(const std::string& path) {
    size_t dot = path.rfind('.');
    std::string e = dot == std::string::npos ? "" : lower(path.substr(dot + 1));
    static const struct { const char* ext; const char* type; } T[] = {
        {"html", "text/html; charset=utf-8"}, {"js", "text/javascript; charset=utf-8"}, {"mjs", "text/javascript; charset=utf-8"}, {"css", "text/css; charset=utf-8"},
        {"json", "application/json; charset=utf-8"}, {"txt", "text/plain; charset=utf-8"}, {"wasm", "application/wasm"}, {"png", "image/png"}, {"jpg", "image/jpeg"},
        {"jpeg", "image/jpeg"}, {"webp", "image/webp"}, {"svg", "image/svg+xml"}, {"ico", "image/x-icon"}, {"mp3", "audio/mpeg"}, {"ogg", "audio/ogg"}, {"wav", "audio/wav"},
        {"woff2", "font/woff2"}, {"glb", "model/gltf-binary"}};
    for (auto& t : T) if (e == t.ext) return t.type;
    return "application/octet-stream";
}

size_t inKernel(int fd) {
    int n = 0;
#ifdef SO_NWRITE
    socklen_t len = sizeof n; if (getsockopt(fd, SOL_SOCKET, SO_NWRITE, &n, &len) != 0) return 0;
#elif defined(TIOCOUTQ)
    if (ioctl(fd, TIOCOUTQ, &n) != 0) return 0;
#else
    (void)fd;
#endif
    return n > 0 ? (size_t)n : 0;
}
bool NetServer::listen(const std::string& host, int port, std::string* err) {
    signal(SIGPIPE, SIG_IGN);
    auto fail = [&](const std::string& why) { if (err) *err = why; if (lfd_ >= 0) ::close(lfd_); lfd_ = -1; return false; };
    lfd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd_ < 0) return fail("開不了 socket");
    int one = 1; setsockopt(lfd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((u16)port);
    if (host.empty() || host == "0.0.0.0" || host == "*") a.sin_addr.s_addr = htonl(INADDR_ANY);
    else if (host == "localhost") a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    else if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) return fail("位址要寫成數字（例如 127.0.0.1）：" + host);
    if (bind(lfd_, (sockaddr*)&a, sizeof a) < 0) return fail("埠 " + std::to_string(port) + " 綁不上（" + strerror(errno) + "）");
    if (::listen(lfd_, 512) < 0) return fail("listen 失敗");
    if (pipe(wake_) != 0) { wake_[0] = wake_[1] = -1; return fail("開不了 pipe"); }
    prepare(lfd_); prepare(wake_[0]); prepare(wake_[1]);
    socklen_t len = sizeof a; getsockname(lfd_, (sockaddr*)&a, &len);
    port_ = ntohs(a.sin_port);
    return true;
}
void NetServer::shutdown() {
    for (auto& c : conns_) { if (c.fd >= 0) ::close(c.fd); if (c.file >= 0) ::close(c.file); }
    conns_.clear();
    for (int* f : {&lfd_, &wake_[0], &wake_[1]}) { if (*f >= 0) ::close(*f); *f = -1; }
}
void NetServer::wake() { if (wake_[1] >= 0 && ::write(wake_[1], "", 1) < 0) {} }      // 滿了也沒關係：poll() 本來就會醒
NetServer::Conn* NetServer::find(int id) { for (auto& c : conns_) if (c.id == id && !c.dead) return &c; return nullptr; }
size_t NetServer::pending(int id) { Conn* c = find(id); return c ? c->waiting() : 0; }
size_t NetServer::wsCount() const { size_t n = 0; for (auto& c : conns_) if (c.ws && !c.dead) n++; return n; }
void NetServer::drop(Conn& c) {
    if (c.dead) return;
    c.dead = true; c.data.reset(); c.read = nullptr; c.have = 0; c.more = false; own(c, "");
    if (c.fd >= 0) { ::close(c.fd); c.fd = -1; }
    if (c.file >= 0) { ::close(c.file); c.file = -1; }
    if (c.ws && onWsClose) onWsClose(c.id);
}
void NetServer::end(Conn& c) {
    if (c.dead) return; c.held = inKernel(c.fd); if (c.ws || c.waiting() || !c.held) return drop(c);
    c.closing = true; c.drain = c.more = false; c.due = 0; ::shutdown(c.fd, SHUT_WR);      // 現在就 close() 的話，系統會自己留著那幾百 KB，我們數不到、也趕不走了
}
void NetServer::cut(Conn& c) { if (c.dead) return; const linger now{1, 0}; setsockopt(c.fd, SOL_SOCKET, SO_LINGER, &now, sizeof now); drop(c); }
// 這條連線算誰的
void NetServer::own(Conn& c, const std::string& who) {
    if (c.who == who) return; const auto it = count_.find(c.who); if (it != count_.end() && !--it->second) count_.erase(it); c.who = who; if (!who.empty()) count_[who]++;
}
bool NetServer::evict(const std::string& who, f64 now) {
    if (!who.empty() && tried_.count(who)) return false;                         // 這一秒找過了，他沒有可以請走的
    struct Guest { size_t n; f64 active; Conn* c; }; std::vector<Guest> v;
    for (auto& c : conns_) {
        if (c.dead || c.ws || c.later || (!who.empty() && c.who != who)) continue; if (now - c.active < 2 && !(c.drain && !c.waiting() && !inKernel(c.fd))) continue;      // 剛剛還在動的不趕，在等我們算的也不趕；已經回絕、話也說完的，隨時可以
        size_t n = 0; if (who.empty()) { const auto it = count_.find(c.who); n = it == count_.end() ? (size_t)-1 : it->second; } v.push_back({n, c.active, &c});
    }
    if (v.empty()) { if (!who.empty()) tried_.insert(who); return false; }
    // 代理留著備用、沒在做事的最先，再來是佔最多的位址，一樣多就看誰最久沒動。找一遍要看過每一條連線，所以一次請走八分之一，不要每來一個人就找一遍
    const size_t k = mmax<size_t>(1, v.size() / 8); std::nth_element(v.begin(), v.begin() + (long)(k - 1), v.end(), [](const Guest& a, const Guest& b) { return a.n != b.n ? a.n > b.n : a.active < b.active; }); for (size_t i = 0; i < k; i++) cut(*v[i].c); return true;
}
void NetServer::closeConn(int id) { if (Conn* c = find(id)) { c->closing = true; if (!c->waiting()) drop(*c); } }
void NetServer::flush(Conn& c) {
    for (size_t gave = 0; !c.dead && gave < 1 << 20;) {                  // 一輪最多送 1 MB 就換別人：收得很快的人也不能讓大家等
        if (c.left && !c.have && c.read) {                               // 手上這一段送完了，去拿下一段
            HttpPart p = c.read(c.next, c.left); if (!p.data || !p.n || p.n > c.left || p.at > p.data->size() || p.n > p.data->size() - p.at) { drop(c); return; }      // 內容不見了：長度已經說出去，只能斷線
            c.data = std::move(p.data); c.at = p.at; c.have = p.n; c.next += p.n;
        }
        iovec v[2]; int k = 0;                                           // 標頭和共用的內容一起送，少一個封包
        if (c.sent < c.out.size()) v[k++] = {&c.out[c.sent], c.out.size() - c.sent};
        else if (!c.out.empty()) { if (c.out.capacity() > 1 << 19) std::string().swap(c.out); else c.out.clear(); c.sent = 0; }
        if (c.data && c.have) v[k++] = {const_cast<char*>(c.data->data()) + c.at, mmin(c.have, (size_t)1 << 18)};
        if (!k) {
            if (!c.left) break;                                          // 都送完了
            c.out.resize((size_t)mmin<u64>(c.left, 1 << 18)); ssize_t r = ::read(c.file, &c.out[0], c.out.size());      // 檔案還有：再讀一塊
            if (r <= 0) { drop(c); return; }                              // 檔案被截短：長度對不上，只能斷線
            c.out.resize((size_t)r); c.left -= (u64)r; if (!c.left) { ::close(c.file); c.file = -1; } continue;
        }
        msghdr m; memset(&m, 0, sizeof m); m.msg_iov = v; m.msg_iovlen = (decltype(m.msg_iovlen))k; ssize_t n = sendmsg(c.fd, &m, MSG_NOSIGNAL);
        if (n > 0) { const size_t a = mmin((size_t)n, c.out.size() - c.sent), b = (size_t)n - a; c.sent += a; if (b) { c.at += b; c.have -= b; c.left -= b; if (!c.have) c.data.reset(); if (!c.left) c.read = nullptr; } c.active = nowSec(); c.held += (size_t)n; gave += (size_t)n; }
        else if (n < 0 && errno == EINTR) continue;
        else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        else if (n < 0 && (errno == ENOBUFS || errno == ENOMEM)) {       // 整台電腦的網路緩衝用完了：不是這個人的錯。請佔最多的離開，等一下再送
            const f64 t = nowSec(); if (t >= dry_) { dry_ = t + 0.05; evict("", t); } break;
        } else { drop(c); return; }
    }
    if (c.dead || c.waiting()) return;
    if (!c.ws) c.due = 0;
    if (c.closing) { if (c.drain) { ::shutdown(c.fd, SHUT_WR); c.due = nowSec() + mmin(60.0, 2 + (f64)c.need / 65536); } else end(c); return; }      // 回絕的時候對方可能還在送一大包：照他說的長度多讀一會兒
    if (c.via && !c.now && !c.later && !(c.held = inKernel(c.fd))) own(c, "");      // 這個要求做完了，這條連線接下來會替別人送。他還沒收完的，poll() 每秒再看
}
bool NetServer::wsSend(int id, const void* data, size_t n, bool text) {
    Conn* c = find(id);
    if (!c || !c->ws || c->closing) return false;
    if (c->waiting() + n > maxOut) { drop(*c); return false; }          // 對方收得太慢：斷線，不讓記憶體一直長
    u8 h[10]; size_t hn = 2;
    h[0] = (u8)(0x80 | (text ? 1 : 2));
    if (n < 126) h[1] = (u8)n;
    else if (n < 65536) { h[1] = 126; h[2] = (u8)(n >> 8); h[3] = (u8)n; hn = 4; }
    else { h[1] = 127; for (int i = 0; i < 8; i++) h[2 + i] = (u8)((u64)n >> (56 - i * 8)); hn = 10; }
    c->out.append((const char*)h, hn);
    c->out.append((const char*)data, n);
    flush(*c);
    return true;
}
namespace {
// 一個要求的開頭（到空白行）。回 0＝看得懂，不然是該回的狀態碼。寫法含糊的一律不收：
// 前面的反向代理和我們對「這個要求到哪裡結束」看法不同的話，就會有人在裡面夾帶第二個要求。
int parseHead(const std::string& in, size_t end, HttpRequest& q, size_t* need, bool* close) {
    size_t le = in.find("\r\n"); const std::string line = in.substr(0, le); const size_t a = line.find(' '), b = line.rfind(' ');
    for (char c : line) if ((u8)c < 0x20 || c == 0x7f) return 400;
    if (a == std::string::npos || a == b || !a) return 400;
    const std::string v = line.substr(b + 1); std::string t = line.substr(a + 1, b - a - 1); q.method = line.substr(0, a);
    if (v != "HTTP/1.1" && v != "HTTP/1.0") return v.rfind("HTTP/", 0) == 0 ? 505 : 400;
    if (t.rfind("http://", 0) == 0 || t.rfind("https://", 0) == 0) { const size_t k = t.find('/', t.find("://") + 3); t = k == std::string::npos ? "/" : t.substr(k); }
    if (t.empty() || (t[0] != '/' && t != "*") || t.find(' ') != std::string::npos) return 400;
    const size_t w = t.find('?'); q.path = t.substr(0, w); q.query = w == std::string::npos ? "" : t.substr(w + 1);
    for (size_t ls = le + 2; ls < end;) {
        size_t e = in.find("\r\n", ls); if (e == std::string::npos || e > end) e = end; const std::string h = in.substr(ls, e - ls); ls = e + 2; const size_t k = h.find(':');
        if (k == std::string::npos || !k || h.find_first_of(" \t") < k) return 400;
        for (char c : h) if (((u8)c < 0x20 && c != '\t') || c == 0x7f) return 400;
        const std::string n = lower(h.substr(0, k)), x = trim(h.substr(k + 1)); auto it = q.headers.find(n);
        if (it == q.headers.end()) q.headers[n] = x; else if (n == "content-length" || n == "host") return 400; else it->second += (n == "cookie" ? "; " : ", ") + x;
    }
    if (q.headers.count("transfer-encoding")) return 501;                // 不收分段的內容：瀏覽器送檔案都會寫長度
    const std::string cl = q.header("content-length"), con = lower(q.header("connection")); *need = 0;
    if (q.headers.count("content-length")) { if (!digits(cl)) return 400; *need = (size_t)strtoull(cl.c_str(), nullptr, 10); }
    *close = v == "HTTP/1.0" ? con.find("keep-alive") == std::string::npos : con.find("close") != std::string::npos; return 0;
}
// Range：回 200（整份）、206（其中一段）、416（要的那段不存在）。一次要好幾段的不支援，直接給整份
int cutRange(const std::string& r, u64 size, u64* at, u64* n) {
    if (r.rfind("bytes=", 0) != 0 || !size) return 200; const size_t d = r.find('-', 6); if (d == std::string::npos) return 200; const std::string a = r.substr(6, d - 6), b = r.substr(d + 1);
    if ((!a.empty() && !digits(a)) || (!b.empty() && !digits(b)) || (a.empty() && b.empty())) return 200;
    const u64 x = a.empty() ? 0 : strtoull(a.c_str(), nullptr, 10), y = b.empty() ? size - 1 : strtoull(b.c_str(), nullptr, 10);
    if (a.empty()) { if (!y) return 416; *at = y >= size ? 0 : size - y; *n = size - *at; return 206; }
    if (!b.empty() && y < x) return 200; if (x >= size) return 416; *at = x; *n = mmin<u64>(y, size - 1) - x + 1; return 206;
}
}  // namespace

void NetServer::refuse(Conn& c, HttpResponse& r) { c.in.clear(); c.now.reset(); c.range.clear(); c.last = c.closing = c.drain = true; respond(c, r); }
void NetServer::respond(Conn& c, HttpResponse& rs) {
    int fd = -1; u64 at = 0, n = rs.body.size(), size = 0; bool part = false;
    if (!rs.file.empty()) {
        struct stat st; fd = ::open(rs.file.c_str(), O_RDONLY | O_CLOEXEC); rs.data.reset();
        if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { if (fd >= 0) ::close(fd); fd = -1; rs.status = 404; rs.body = "沒有這個檔案"; n = rs.body.size(); } else { size = (u64)st.st_size; part = true; }
    } else if (rs.read) { size = rs.size; part = true; } else if (rs.data) { size = rs.data->size(); part = true; }
    std::string more;
    if (part) {                                                          // 檔案或共用的內容：看有沒有只要其中一段
        n = size; more = "Accept-Ranges: bytes\r\n"; std::string tag; for (auto& h : rs.headers) if (h.first == "ETag") tag = h.second;
        if (rs.status == 200 && !c.range.empty() && (c.ifRange.empty() || c.ifRange == tag)) rs.status = cutRange(c.range, size, &at, &n);
        if (rs.status == 206) more += "Content-Range: bytes " + std::to_string(at) + "-" + std::to_string(at + n - 1) + "/" + std::to_string(size) + "\r\n";
        if (rs.status == 416) { more += "Content-Range: bytes */" + std::to_string(size) + "\r\n"; n = 0; }
    }
    std::string head = "HTTP/1.1 " + std::to_string(rs.status) + " " + statusText(rs.status) + "\r\nDate: " + httpDate() + "\r\nServer: img2movie\r\n";
    if (rs.status == 204 || rs.status == 304) n = 0; else head += "Content-Type: " + rs.type + "\r\nContent-Length: " + std::to_string(n) + "\r\n";      // 這兩種依規定沒有內容
    head += "X-Content-Type-Options: nosniff\r\n" + more; for (auto& h : rs.headers) head += h.first + ": " + h.second + "\r\n";
    c.out += head + (c.last ? "Connection: close\r\n\r\n" : "Connection: keep-alive\r\n\r\n"); if (c.head) n = 0;
    if (fd >= 0) { if (n) { lseek(fd, (off_t)at, SEEK_SET); c.file = fd; c.left = n; } else ::close(fd); }
    else if (rs.read) { if (n) { c.read = std::move(rs.read); c.next = at; c.left = n; } }
    else if (rs.data) { if (n) { c.data = rs.data; c.at = (size_t)at; c.left = n; c.have = (size_t)n; } }
    else if (n) c.out += rs.body;
    if (c.last) c.closing = true;
    c.due = 0; c.room = slowRoom;                                         // 送出去沒有期限，但是收得太慢會一直扣餘裕（poll 裡面）
    flush(c);
}
void NetServer::reply(int id, HttpResponse& r) { Conn* c = find(id); if (!c || !c->later) return; c->later = false; respond(*c, r); if (!c->dead && !c->closing && !c->in.empty()) c->more = true; }
void NetServer::handleHttp(Conn& c) {                                    // 一輪最多做一個要求
    c.more = false; if (c.dead || c.closing || c.later || c.waiting()) return;      // 上一個還沒送完就先不做下一個：一直要、又不收的人，只會塞住自己
    if (c.did == round_) { c.more = !c.in.empty(); return; }             // 這一輪做過了：先輪別人，剩下的下一輪馬上接著做
    if (!c.now) {
        size_t k = 0; while (k + 1 < c.in.size() && c.in[k] == '\r' && c.in[k + 1] == '\n') k += 2;      // 兩個要求中間多出來的空行：幾行可以，一直送就不理他了
        c.head = false; if (k) { c.in.erase(0, k); c.blank += k; if (c.blank > 16) return refuse(c, 400); }
        if (c.in.empty()) { c.due = 0; return; }
        if ((c.in[0] < 'A' || c.in[0] > 'Z') && c.in[0] != '\r') { drop(c); return; }      // 不是 HTTP：Safari 會先試 https，送來的是加密連線的開頭。馬上斷，它才會立刻改走 http；等標頭的話要空等十秒
        if (!c.due) c.due = nowSec() + 15;                                // 標頭要在 15 秒內到齊（不管他是不是一次送一個字）
        const size_t end = c.in.find("\r\n\r\n"); c.need = 0;
        if (end == std::string::npos ? c.in.size() > 16384 : end > 16384) return refuse(c, 431);
        if (end == std::string::npos) return;
        auto q = std::make_shared<HttpRequest>(); q->conn = c.id; q->peer = q->client = c.peer;
        if (const int bad = parseHead(c.in, end, *q, &c.need, &c.last)) return refuse(c, bad);
        if (c.via) {                                                      // 自己的代理送來的：訪客是誰看它加的標頭。最後一段才是它寫的，前面的是訪客自己可以亂寫的
            auto tail = [&](const char* n) { const std::string h = q->header(n); const size_t e = h.rfind(','); return trim(e == std::string::npos ? h : h.substr(e + 1)); }; const std::string ip = tail("x-forwarded-for"); const bool known = goodIp(ip); if (known) q->client = ip; q->https = lower(tail("x-forwarded-proto")) == "https";
            const std::string w = netOf(q->client); const auto it = count_.find(w); if (maxEach && known && it != count_.end() && it->second >= maxEach && !evict(w, nowSec())) { HttpResponse r; r.status = 503; r.body = "這個位址同時要太多東西了，等一下再試"; r.headers.push_back({"Retry-After", "2"}); return refuse(c, r); } own(c, w);
        }
        c.head = q->method == "HEAD"; HttpResponse no; no.status = 413; if (admit ? !admit(*q, c.need, no) : c.need > maxBody) return refuse(c, no);
        c.in.erase(0, end + 4); c.now = q; c.blank = 0; c.range = q->header("range"); c.ifRange = q->header("if-range"); c.due = nowSec() + 30 + (f64)c.need / 4096;
        if (c.in.size() < c.need && lower(q->header("expect")) == "100-continue") { c.out += "HTTP/1.1 100 Continue\r\n\r\n"; const f64 due = c.due; flush(c); if (c.dead) return; c.due = due; }
    }
    if (c.in.size() < c.need) return;                                     // 內容還沒到齊
    const std::shared_ptr<HttpRequest> rq = c.now; c.now.reset(); rq->body = c.in.substr(0, c.need); c.in.erase(0, c.need); c.need = 0; c.due = 0; c.did = round_;
    // WebSocket 升級
    if (lower(rq->header("upgrade")) == "websocket" && !rq->header("sec-websocket-key").empty()) {
        if (!onWsAccept || !onWsAccept(*rq)) return refuse(c, 403);
        const std::string acc = sha1(rq->header("sec-websocket-key") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
        c.out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + base64((const u8*)acc.data(), acc.size()) + "\r\n\r\n";
        c.ws = true; flush(c);
        if (!c.dead && onWsOpen) onWsOpen(c.id, *rq);
        if (!c.dead && !c.in.empty()) handleWs(c);
        return;
    }
    HttpResponse rs;
    if (rq->method != "GET" && rq->method != "HEAD" && rq->method != "POST" && rq->method != "OPTIONS") rs.status = 405;
    else if (onHttp) onHttp(*rq, rs);
    else rs.status = 404;
    if (rs.later) { c.later = true; return; }
    respond(c, rs); if (!c.dead && !c.closing && !c.in.empty()) c.more = true;
}
void NetServer::handleWs(Conn& c) {
    for (;;) {
        if (c.in.size() < 2) return;
        const u8* p = (const u8*)c.in.data();
        bool fin = p[0] & 0x80, masked = p[1] & 0x80;
        int op = p[0] & 15;
        u64 n = p[1] & 127; size_t hn = 2;
        if (n == 126) { if (c.in.size() < 4) return; n = (u64)p[2] << 8 | p[3]; hn = 4; }
        else if (n == 127) { if (c.in.size() < 10) return; n = 0; for (int i = 0; i < 8; i++) n = n << 8 | p[2 + i]; hn = 10; }
        if (!masked || n > maxBody) { drop(c); return; }          // 瀏覽器送來的一定有遮罩
        if (c.in.size() < hn + 4 + n) return;
        u8 mask[4]; memcpy(mask, p + hn, 4);
        std::string payload = c.in.substr(hn + 4, (size_t)n);
        for (size_t i = 0; i < payload.size(); i++) payload[i] = (char)((u8)payload[i] ^ mask[i & 3]);
        c.in.erase(0, hn + 4 + (size_t)n);
        if (op == 8) { u8 r[2] = {0x88, 0}; c.out.append((const char*)r, 2); c.closing = true; flush(c); if (!c.dead) drop(c); return; }
        if (op == 9) { u8 h[2] = {0x8A, (u8)mmin((size_t)125, payload.size())}; c.out.append((const char*)h, 2); c.out.append(payload.data(), h[1]); flush(c); if (c.dead) return; continue; }
        if (op == 10) continue;
        if (op == 1 || op == 2) { c.frag.clear(); c.fragOp = op; }
        if (c.frag.size() + payload.size() > maxBody) { drop(c); return; }
        c.frag += payload;
        if (fin) {
            std::string msg; msg.swap(c.frag);
            if (onWsMessage) onWsMessage(c.id, (const u8*)msg.data(), msg.size(), c.fragOp == 1);
            if (c.dead) return;
        }
    }
}
void NetServer::poll(int timeoutMs) {
    std::vector<pollfd> fds;
    std::vector<size_t> idx;          // fds[k+2] 是 conns_ 的第幾個（這一輪裡 conns_ 只會從後面加，不會刪）
    fds.push_back({full_ ? -1 : lfd_, POLLIN, 0});
    fds.push_back({wake_[0], POLLIN, 0}); bool again = false, half = false; const bool dry = dry_ > nowSec(); round_++;      // again：有人的下一個要求已經收進來了，不必等；half：有人在等他把系統裡的收完
    auto cap = [&](const Conn& c) { return c.ws ? maxBody + 65536 : (c.now ? c.need : 0) + 20480; };      // 一條連線先收這麼多（標頭最多 16 KB），處理完再收後面的
    for (size_t i = 0; i < conns_.size(); i++) { const Conn& c = conns_[i]; if (c.dead) continue; const bool send = c.waiting() > 0, recv = c.ws || (!send && !c.later && (c.closing || c.in.size() < cap(c))); again |= c.more && !send && !c.later; half |= c.half; fds.push_back({c.half ? -1 : c.fd, (short)((recv ? POLLIN : 0) | (send && !dry ? POLLOUT : 0)), 0}); idx.push_back(i); }
    int r = ::poll(fds.data(), (nfds_t)fds.size(), again ? 0 : full_ || dry || half ? mmin(timeoutMs, 50) : timeoutMs);
    f64 now = nowSec(); full_ = false;
    if (r > 0) {
        if (fds[1].revents & POLLIN) { char v[256]; while (::read(wake_[0], v, sizeof v) == (ssize_t)sizeof v) {} }
        size_t live = 0; auto count = [&] { live = 0; for (auto& c : conns_) live += !c.dead; }; if (fds[0].revents & POLLIN) count();
        if (fds[0].revents & POLLIN) for (int k = 0; k < 256; k++) {      // 一輪最多接這麼多個新的，不要讓已經在的人等
            if (live >= maxConns) { if (!evict("", now)) { full_ = true; break; } count(); }      // 位子滿了：請沒在動的離開。現在沒有人可以請走，就讓新來的在系統的佇列裡等一下；接起來再關掉的話，他看到的是「連不上」
            sockaddr_in a; socklen_t len = sizeof a;
            int fd = accept(lfd_, (sockaddr*)&a, &len);
            if (fd < 0) { if (errno == EINTR || errno == ECONNABORTED) continue; full_ = errno == EMFILE || errno == ENFILE; if (full_) evict("", now); break; }
            const bool local = (ntohl(a.sin_addr.s_addr) >> 24) == 127; char ip[64] = "?"; inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip); const bool via = !proxy.empty() && proxy == ip; const std::string who = netOf(ip);
            // 一個位址太多條：先請他自己沒在動的離開，沒有就不收。沒有說代理是誰的時候，本機來的不算：那可能是忘了設定的代理，整個網站的人看起來都是同一個
            bool ok = !onAccept || onAccept(ip); if (ok && maxEach && !via && !(local && proxy.empty())) { const auto it = count_.find(who); ok = it == count_.end() || it->second < maxEach || evict(who, now); } if (!ok) { ::close(fd); continue; }
            prepare(fd);
            int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            // 不收的人也不能佔掉系統的記憶體：還沒上路的最多先塞 128 KB 給系統，連線多的時候更少。Mac 的 send() 不看這個上限（會一口氣收下好幾 MB），所以直接固定緩衝區
            const int each = (int)mmin<size_t>(1 << 18, mmax<size_t>(1 << 15, pool / (conns_.size() + 1))), low = mmin(each, 1 << 17); (void)low;
#ifdef TCP_NOTSENT_LOWAT
            setsockopt(fd, IPPROTO_TCP, TCP_NOTSENT_LOWAT, &low, sizeof low);
#endif
#ifdef __APPLE__
            setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &each, sizeof each);
#endif
            if (each < 1 << 17) { const int in = each / 2; setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &in, sizeof in); }      // 一直送、我們還沒讀的也一樣
#ifdef SO_NOSIGPIPE
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
#ifdef SONPX_SETOPTSHUT
            const so_np_extensions late{SONPX_SETOPTSHUT, SONPX_SETOPTSHUT}; setsockopt(fd, SOL_SOCKET, SO_NP_EXTENSIONS, &late, sizeof late);      // Mac：兩邊都說不送了以後，就不能再改設定；不先說好的話，cut() 會丟不掉
#endif
            Conn c; c.fd = fd; c.id = nextId_++; c.born = c.active = now;
            c.peer = ip; c.via = via;
            conns_.push_back(std::move(c)); live++; if (!via) own(conns_.back(), who);
        }
        for (size_t k = 0; k < idx.size(); k++) {
            const pollfd f = fds[k + 2];
            if (!f.revents || conns_[idx[k]].dead) continue;          // 可能在這一輪稍早被別的回呼關掉
            if ((f.revents & (POLLERR | POLLHUP | POLLNVAL)) && !(f.revents & POLLIN)) { Conn& c = conns_[idx[k]]; end(c); if (!c.dead) c.half = true; continue; }
            Conn& c = conns_[idx[k]];
            if (f.revents & POLLOUT) { flush(c); if (!c.dead && !c.ws && !c.waiting() && !c.in.empty()) handleHttp(c); }
            if (c.dead || !(f.revents & POLLIN)) continue;
            char buf[65536]; const size_t most = cap(c);
            for (int n1 = 0; n1 < 16; n1++) {                              // 一輪最多收 1 MB 就換別人，和送出去的一樣
                const size_t want = c.ws || c.closing ? sizeof buf : mmin(sizeof buf, most - mmin(most, c.in.size())); if (!want) break; const ssize_t n = recv(c.fd, buf, want, 0);
                if (n > 0) { if (!c.closing || c.drain) c.active = now; if (!c.closing) { c.in.append(buf, (size_t)n); if (c.ws && c.in.size() > most) { drop(c); break; } } if ((size_t)n < want) break; }      // 要關的連線：後面再說什麼都不聽了，讀掉就好
                else if (n == 0) { end(c); if (!c.dead) c.half = true; break; }
                else { if (errno == EINTR) continue; if (errno != EAGAIN && errno != EWOULDBLOCK) drop(c); break; }
            }
            if (c.dead || c.closing) continue;
            if (c.ws) handleWs(c); else handleHttp(c);
        }
    }
    for (size_t i = 0, n = conns_.size(); i < n; i++) if (conns_[i].more) handleHttp(conns_[i]);
    if (half && now - looked_ >= 0.05) { looked_ = now; for (auto& c : conns_) if (c.half && !c.dead && !inKernel(c.fd)) drop(c); }      // 他那一邊已經關了，poll() 不會再告訴我們什麼，要自己看
    if (!ticked_) ticked_ = now; if (now - ticked_ >= 1) {                                            // 每秒算一次：收得太慢的扣餘裕，扣完就斷
        const f64 dt = mmin(now - ticked_, 5.0); ticked_ = now; tried_.clear(); std::unordered_map<std::string, size_t> n; auto on = [](const Conn& c) { return !c.dead && !c.ws && c.owes(); };
        for (auto& c : conns_) if (on(c)) {
            const size_t left = inKernel(c.fd); if (left < c.held) { c.active = now; c.room = mmin(c.room + (f64)(c.held - left), slowRoom); } c.held = left; if (c.owes()) { n[c.who]++; continue; }      // 少掉的就是他真的收到的
            if (c.closing && !c.drain) drop(c); else if (c.via && !c.now && !c.later) own(c, "");                // 都收完了
        }
        for (auto& c : conns_) if (on(c)) { c.room -= dt * mmax(slowEach, slowAll / (f64)n[c.who]); if (c.room < 0) cut(c); }
    }
    for (auto& c : conns_) if (!c.dead && !c.ws && !c.later && (now - c.active > (c.half ? 10 : c.via && c.who.empty() ? 150 : 30) || (c.due && now > c.due))) { if (c.owes()) cut(c); else drop(c); }      // 30 秒沒動靜，或超過這一步的期限。說過不再送、又 10 秒都沒收的，多半已經走了。代理留著備用的連線讓它自己先關（nginx 60 秒、Caddy 2 分鐘）：我們先關的話，它可能正好要用
    conns_.erase(std::remove_if(conns_.begin(), conns_.end(), [](const Conn& c) { return c.dead; }), conns_.end());
}

}  // namespace i2m
