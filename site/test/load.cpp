// 量網站可以同時服務多少人。本機量到的是伺服器自己的速度；真的放到網路上，通常是網路先滿。
//   load 埠 場景代號 [同時幾個人，預設 300] [幾秒，預設 8] [收得很慢的人，預設 50]      場景代號寫 - 就只看首頁
// 網站要用 --proxy 開：每個人（和每個收得很慢的人）都說自己是不同的位址，照真的情形一個人一個人算上限。
// 每個人照瀏覽器的做法把一個場景看完：網頁、程式、引擎、場景的每一包，一個接一個拿；看完就換下一個人連進來。
// 收得很慢的人：一次要二十份最大的那包，每秒只收 10 KB。量的是有他們在的時候，別人會不會變慢。
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <set>
#include <thread>
#include <vector>

#include "../../engine/core/base.h"

using namespace i2m;

namespace {
int port = 0; std::vector<std::string> urls; std::atomic<bool> stop{false};
int dial(bool wait) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return -1; sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u16)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    if (!wait) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); if (connect(fd, (sockaddr*)&a, sizeof a) != 0 && errno != EINPROGRESS) { const int why = errno; close(fd); errno = why; return -1; } return fd;
}
std::string ask(const std::string& u, int who, bool last = false) { return "GET " + u + " HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept-Encoding: gzip\r\nX-Forwarded-For: " + strf("10.%d.%d.%d", who >> 16 & 255, who >> 8 & 255, who & 255) + "\r\n" + (last ? "Connection: close\r\n\r\n" : "\r\n"); }
std::string fetch(const std::string& u) { const int fd = dial(true); if (fd < 0) return ""; std::string s = "GET " + u + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", o; if (send(fd, s.data(), s.size(), 0) <= 0) { close(fd); return ""; } char b[65536]; for (ssize_t n; (n = recv(fd, b, sizeof b, 0)) > 0;) o.append(b, (size_t)n); close(fd); return o; }

struct Tally { std::vector<float> first, visit; u64 bytes = 0, asks = 0, full = 0, dead = 0, cut = 0, odd = 0; };      // full：這台電腦自己的連線埠暫時用完（不是網站的問題）；dead：連不上；cut：說到一半斷線；odd：回答不對
struct Who { int fd = -1, me = 0; size_t i = 0; std::string head; u64 left = 0; bool body = false; f64 asked = 0, came = 0; };
void people(int n, Tally& T) {
    std::vector<Who> w((size_t)n); std::vector<pollfd> P((size_t)n); std::vector<char> b(1 << 18);
    auto next = [&](Who& c) { const std::string s = ask(urls[c.i], c.me, c.i + 1 == urls.size()); c.head.clear(); c.body = false; c.asked = nowSec(); if (send(c.fd, s.data(), s.size(), 0) != (ssize_t)s.size()) { T.cut++; close(c.fd); c.fd = -1; } };
    auto come = [&](Who& c) { if (c.fd >= 0) close(c.fd); c = Who(); static std::atomic<int> people{0}; c.me = ++people; c.fd = dial(true); if (c.fd < 0) { (errno == EADDRNOTAVAIL ? T.full : T.dead)++; return; } fcntl(c.fd, F_SETFL, fcntl(c.fd, F_GETFL, 0) | O_NONBLOCK); c.came = nowSec(); next(c); };
    while (!stop) {
        for (size_t k = 0; k < w.size(); k++) { if (w[k].fd < 0) come(w[k]); P[k] = {w[k].fd, POLLIN, 0}; } if (poll(P.data(), (nfds_t)P.size(), 100) <= 0) continue;
        for (size_t k = 0; k < w.size(); k++) {
            if (!P[k].revents) continue; Who& c = w[k]; const ssize_t n = recv(c.fd, b.data(), b.size(), 0); if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue; if (n <= 0) { T.cut++; close(c.fd); c.fd = -1; continue; } T.bytes += (u64)n; u64 d = (u64)n;
            if (!c.body) {
                if (c.head.empty()) T.first.push_back((float)(nowSec() - c.asked)); c.head.append(b.data(), (size_t)n); const size_t e = c.head.find("\r\n\r\n"); if (e == std::string::npos) continue; const size_t l = c.head.find("Content-Length: "); if (c.head.compare(0, 12, "HTTP/1.1 200") != 0 || l == std::string::npos) { T.odd++; close(c.fd); c.fd = -1; continue; }
                c.left = strtoull(c.head.c_str() + l + 16, nullptr, 10); c.body = true; d = c.head.size() - e - 4;
            }
            if (d > c.left) { T.odd++; close(c.fd); c.fd = -1; continue; } c.left -= d; if (c.left) continue; T.asks++; if (++c.i < urls.size()) next(c); else { T.visit.push_back((float)(nowSec() - c.came)); come(c); }
        }
    }
    for (auto& c : w) if (c.fd >= 0) close(c.fd);
}
void slow(int n, const std::string& big) { std::vector<int> f; for (int i = 0; i < n; i++) { const int fd = dial(true); if (fd < 0) continue; const int tiny = 4096; setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &tiny, sizeof tiny); std::string s; for (int k = 0; k < 20; k++) s += ask(big, 200 << 16 | i); if (send(fd, s.data(), s.size(), 0) > 0) f.push_back(fd); } char b[1024]; while (!stop) { for (int fd : f) if (recv(fd, b, sizeof b, MSG_DONTWAIT) == 0) {} usleep(100000); } for (int fd : f) close(fd); }
f64 at(std::vector<float>& v, f64 q) { if (v.empty()) return 0; const size_t k = mmin(v.size() - 1, (size_t)(q * (f64)v.size())); std::nth_element(v.begin(), v.begin() + (long)k, v.end()); return v[k] * 1000; }
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) { printf("用法：load 埠 場景代號 [同時幾個人] [幾秒] [收得很慢的人]\n"); return 2; } port = atoi(argv[1]); const std::string id = argv[2]; const int n = argc > 3 ? atoi(argv[3]) : 300, slows = argc > 5 ? atoi(argv[5]) : 50; const f64 sec = argc > 4 ? atof(argv[4]) : 8; signal(SIGPIPE, SIG_IGN); rlimit l; if (getrlimit(RLIMIT_NOFILE, &l) == 0) { l.rlim_cur = mmin<rlim_t>(l.rlim_max, 10000); setrlimit(RLIMIT_NOFILE, &l); }
    std::string big = "/"; u64 whole = 0, top = 0; if (id == "-") urls = {"/"}; else {
        const std::string page = fetch("/s/" + id); if (page.compare(0, 12, "HTTP/1.1 200") != 0) { printf("✗ 打不開 /s/%s\n", id.c_str()); return 1; } std::set<std::string> seen; urls.push_back("/s/" + id);
        for (const char* p : {"\"/app/", "\"/engine/"}) for (size_t i = 0; (i = page.find(p, i)) != std::string::npos;) { i++; const std::string u = page.substr(i, page.find('"', i) - i); if (seen.insert(u).second) urls.push_back(u); }
        for (size_t i = page.find("id=\"i2m-list\""); (i = page.find('"', i + 1)) != std::string::npos;) { size_t k = i + 1; while (k < page.size() && isxdigit((u8)page[k])) k++; if (k == i + 25 && page[k] == '"' && seen.insert("/p/" + page.substr(i + 1, 24)).second) { urls.push_back("/p/" + page.substr(i + 1, 24)); i = k; } } }
    for (auto& u : urls) { const u64 k = fetch(u).size(); whole += k; if (k > top) { top = k; big = u; } }
    const int th = mmin(4, n); std::vector<Tally> T((size_t)th); std::vector<std::thread> t; if (slows) t.emplace_back([&] { slow(slows, big); }); if (slows) usleep(300000); for (int i = 0; i < th; i++) t.emplace_back([&, i] { people(n / th + (i < n % th), T[(size_t)i]); }); const f64 t0 = nowSec(); while (nowSec() - t0 < sec) usleep(20000); stop = true; const f64 s = nowSec() - t0; for (auto& x : t) x.join();
    Tally A; for (auto& x : T) { A.first.insert(A.first.end(), x.first.begin(), x.first.end()); A.visit.insert(A.visit.end(), x.visit.begin(), x.visit.end()); A.bytes += x.bytes; A.asks += x.asks; A.full += x.full; A.dead += x.dead; A.cut += x.cut; A.odd += x.odd; }
    printf("%d 個人同時看%s（每人 %zu 個要求、%.2f MB），旁邊有 %d 個收得很慢的人，%.0f 秒\n  每秒 %.0f 個要求、%.0f MB、%.1f 個人看完；看完一次要 %.0f 毫秒（一半的人）\n  送出要求到開始收到：一半在 %.1f 毫秒內，99%% 在 %.1f 毫秒內，最慢 %.1f 毫秒\n  失敗：連不上 %llu 次、說到一半斷線 %llu 次、回答不對 %llu 次\n", n, id == "-" ? "首頁" : ("「" + id + "」").c_str(), urls.size(), (f64)whole / 1e6, slows, s, (f64)A.asks / s, (f64)A.bytes / 1e6 / s, (f64)A.visit.size() / s, at(A.visit, 0.5), at(A.first, 0.5), at(A.first, 0.99), at(A.first, 1), (unsigned long long)A.dead, (unsigned long long)A.cut, (unsigned long long)A.odd);
    if (A.full) printf("  這次不準：這台電腦自己的連線埠用完了（前面剛開過很多連線），等半分鐘再量一次\n"); return A.full || A.dead || A.cut || A.odd ? 1 : 0;
}
