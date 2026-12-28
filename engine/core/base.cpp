#include "base.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>

namespace i2m {

bool gVerbose = false; FILE* gLog = stderr;

f64 nowSec() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (f64)ts.tv_sec + ts.tv_nsec * 1e-9; }

void logf_(const char* fmt, ...) {
    va_list a; va_start(a, fmt);
    char b[4096]; vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    fprintf(gLog, "%s\n", b); if (gLog != stderr) fflush(gLog);
}
std::string strf(const char* fmt, ...) {
    va_list a; va_start(a, fmt);
    char b[4096]; int n = vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    return std::string(b, (size_t)mclamp(n, 0, (int)sizeof b - 1));
}

namespace {
struct Pool {
    std::vector<std::thread> th;
    std::mutex m;
    std::condition_variable cv, done;
    const std::function<void(size_t)>* fn = nullptr;
    std::atomic<size_t> next{0};
    size_t n = 0, grain = 1;
    int active = 0;
    u64 gen = 0;
    bool quit = false;
    static thread_local bool inside;
    int want;
    Pool() {
        want = (int)mclamp(std::thread::hardware_concurrency(), 1u, 64u);
        if (const char* e = getenv("I2M_THREADS")) want = mclamp(atoi(e), 1, 64);
        start();
    }
    void start() {
        for (int i = 1; i < want; i++) th.emplace_back([this] {
            inside = true;
            u64 seen = 0;
            for (;;) {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [&] { return quit || gen != seen; });
                if (quit) return;
                seen = gen;
                active++;
                l.unlock();
                work();
                l.lock();
                if (--active == 0) done.notify_all();
            }
        });
    }
    void stop() { { std::lock_guard<std::mutex> l(m); quit = true; } cv.notify_all(); for (auto& t : th) t.join(); th.clear(); quit = false; }
    ~Pool() { stop(); }
    void work() {
        for (;;) {
            size_t a = next.fetch_add(grain);
            if (a >= n) return;
            size_t b = mmin(n, a + grain);
            for (size_t i = a; i < b; i++) (*fn)(i);
        }
    }
    std::mutex runM;
    void run(size_t n_, const std::function<void(size_t)>& f, size_t g) {
        if (inside || n_ <= g || want == 1) { for (size_t i = 0; i < n_; i++) f(i); return; }
        std::lock_guard<std::mutex> rl(runM);
        {
            std::unique_lock<std::mutex> l(m);
            done.wait(l, [&] { return active == 0; });     // 上一批晚醒的執行緒可能還在 work() 裡：等它離開才能換工作，不然它會拿舊編號去做新工作（同一段做兩次）
            fn = &f; n = n_; grain = mmax<size_t>(1, g); next = 0; gen++;
        }
        cv.notify_all();
        inside = true;
        work();
        inside = false;
        std::unique_lock<std::mutex> l(m);
        done.wait(l, [&] { return active == 0; });
        n = 0;
    }
};
thread_local bool Pool::inside = false;
Pool& pool() { static Pool p; return p; }
}  // namespace

void parallelFor(size_t n, const std::function<void(size_t)>& fn, size_t grain) { if (n) pool().run(n, fn, grain); }
int threadCount() { return pool().want; }
void setThreadCount(int n) { Pool& p = pool(); p.stop(); p.want = mclamp(n, 1, 64); p.start(); }

u32 crc32(const void* data, size_t n) {
    static u32 T[8][256];                                                     // 一次吃 8 個位元組：底模 9 MB，一格一格算要多花二十幾毫秒
    static bool init = [] { for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320U ^ (c >> 1) : c >> 1; T[0][i] = c; } for (u32 i = 0; i < 256; i++) for (int k = 1; k < 8; k++) T[k][i] = T[0][T[k - 1][i] & 255] ^ (T[k - 1][i] >> 8); return true; }();
    (void)init; const u8* p = (const u8*)data; u32 c = ~0u;
    for (; n >= 8; n -= 8, p += 8) { u32 a, b; memcpy(&a, p, 4); memcpy(&b, p + 4, 4); a ^= c; c = T[7][a & 255] ^ T[6][a >> 8 & 255] ^ T[5][a >> 16 & 255] ^ T[4][a >> 24] ^ T[3][b & 255] ^ T[2][b >> 8 & 255] ^ T[1][b >> 16 & 255] ^ T[0][b >> 24]; }
    for (; n; n--, p++) c = T[0][(c ^ *p) & 255] ^ (c >> 8);
    return ~c;
}
static std::mutex gLogMx; static std::vector<FileLog*> gLogs; static std::atomic<int> gLogN{0};
FileLog::FileLog() { std::lock_guard<std::mutex> l(gLogMx); gLogs.push_back(this); gLogN++; }
FileLog::~FileLog() { std::lock_guard<std::mutex> l(gLogMx); gLogs.erase(std::find(gLogs.begin(), gLogs.end(), this)); gLogN--; }
std::map<std::string, std::string> FileLog::all() const { std::lock_guard<std::mutex> l(gLogMx); return seen; }
static bool readAll(const std::string& path, std::string& out);
bool readFile(const std::string& path, std::string& out) {
    const bool ok = readAll(path, out); if (gLogN) { const std::string h = ok ? dataHash(out.data(), out.size()) : ""; std::lock_guard<std::mutex> l(gLogMx); for (auto* g : gLogs) g->seen[path] = h; } return ok;
}
static bool readAll(const std::string& path, std::string& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}
bool writeFile(const std::string& path, const void* data, size_t n) {
    // 先寫到旁邊再換名：同時跑的另一個程序不會讀到寫一半的檔案
    std::string tmp = path + strf(".%d.tmp", (int)getpid());
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f && makeDirs(dirOf(path))) f = fopen(tmp.c_str(), "wb");           // 資料夾還沒有就建一個
    if (!f) return false;
    size_t w = fwrite(data, 1, n, f);
    if (fclose(f) != 0 || w != n || rename(tmp.c_str(), path.c_str()) != 0) { remove(tmp.c_str()); return false; }
    return true;
}
bool fileExists(const std::string& path) { struct stat s; return stat(path.c_str(), &s) == 0; }
std::string dirOf(const std::string& path) { size_t s = path.rfind('/'); return s == std::string::npos ? "." : s == 0 ? "/" : path.substr(0, s); }
std::string joinPath(const std::string& a, const std::string& b) { return b.empty() ? a : b[0] == '/' ? b : a.empty() ? b : a + "/" + b; }
bool makeDirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); i++)
        if (i == path.size() || path[i] == '/') { std::string p = path.substr(0, i); if (!fileExists(p) && mkdir(p.c_str(), 0775) != 0 && errno != EEXIST) return false; }
    return true;
}

std::string dataHash(const void* p, size_t n) {
    const u8* d = (const u8*)p; u64 h = 0xcbf29ce484222325ULL ^ n; size_t i = 0; for (; i + 8 <= n; i += 8) { u64 v; memcpy(&v, d + i, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ULL; h ^= h >> 32; } for (; i < n; i++) h = (h ^ d[i]) * 0x100000001b3ULL; return strf("%016llx", (unsigned long long)h);
}
std::string fileHash(const std::string& path) { std::string d; return readFile(path, d) ? dataHash(d.data(), d.size()) : ""; }
void touchFile(const std::string& path) { utimensat(AT_FDCWD, path.c_str(), nullptr, 0); }
size_t trimCache(const std::string& dir, const std::vector<std::string>& ext, u64 maxBytes, f64 minAge) {
    namespace fs = std::filesystem; struct E { fs::path p; u64 n; f64 age; }; std::vector<E> v; std::error_code ec; u64 total = 0; size_t gone = 0; auto now = fs::file_time_type::clock::now();
    auto ageOf = [&](const fs::path& p) { std::error_code e; auto t = fs::last_write_time(p, e); return e ? 0.0 : std::chrono::duration<f64>(now - t).count(); };
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e; if (it->is_symlink(e)) continue;
        if (ext.empty()) { if (!it->is_directory(e)) continue; u64 n = 0; f64 age = ageOf(it->path()); for (fs::directory_iterator k(it->path(), e), z; !e && k != z; k.increment(e)) { std::error_code q; if (k->is_regular_file(q)) { n += k->file_size(q); age = mmin(age, ageOf(k->path())); } } v.push_back({it->path(), n, age}); total += n; continue; }
        if (!it->is_regular_file(e)) continue; std::string x = it->path().extension().string(); bool ok = false; for (auto& q : ext) ok |= q == x; if (!ok) continue; u64 n = it->file_size(e); v.push_back({it->path(), n, ageOf(it->path())}); total += n;
    }
    std::sort(v.begin(), v.end(), [](const E& a, const E& b) { return a.age > b.age; });
    for (auto& q : v) { if (total <= maxBytes || q.age < minAge) break; std::error_code e; if (fs::remove_all(q.p, e) > 0 && !e) { total -= q.n; gone++; } }
    return gone;
}

}  // namespace i2m
