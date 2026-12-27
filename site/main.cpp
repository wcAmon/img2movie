// img2movie-site：自己架的網站。一個執行檔、一個資料庫檔，不需要別的東西。
#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include "app.h"

using namespace i2m;

namespace {

volatile sig_atomic_t gEnd = 0;
const char* HELP =
    "img2movie-site：場景清單、播放和探索、分享連結、管理頁\n\n"
    "  img2movie-site                      開網站（只有這台電腦連得到：http://127.0.0.1:8097/）\n"
    "  img2movie-site passwd               設定或更換管理密碼（從鍵盤輸入，不會顯示）\n"
    "  img2movie-site add 檔.i2m …         放場景；代號一樣的就是更新\n"
    "  img2movie-site list                 有哪些場景\n"
    "  img2movie-site remove 代號          刪掉一個場景\n"
    "  img2movie-site backup 檔            備份（網站開著也可以）\n"
    "  img2movie-site restore 檔           從備份還原（會蓋掉現在的）\n\n"
    "  --db 檔          資料庫（預設：執行檔旁邊的 site.db）\n"
    "  --port 8097      開在哪個埠\n"
    "  --host 0.0.0.0   讓別台電腦也連得到（預設只有這台；放到網路上請照 README 用 https）\n"
    "  --url https://…  對外的網址（分享預覽會用；不寫就照瀏覽器連進來的網址）\n"
    "  --proxy [位址]   前面有自己的反向代理（Caddy、nginx、tailscale serve）時一定要加：訪客是誰就看它送來的\n"
    "                   X-Forwarded-For。不寫位址＝代理也在這台（127.0.0.1）。沒有代理就不要加，不然訪客可以冒充別的位址\n"
    "  --limit 2000     場景最多放多少 MB（預設不限）\n"
    "  --cache 256      常看的內容最多用多少 MB 記憶體";

std::string selfDir() {
    char b[4096]; std::string p;
#ifdef __APPLE__
    u32 n = sizeof b; if (_NSGetExecutablePath(b, &n) == 0) p = b;
#else
    const ssize_t n = readlink("/proc/self/exe", b, sizeof b); if (n > 0) p.assign(b, (size_t)n);
#endif
    char* r = p.empty() ? nullptr : realpath(p.c_str(), nullptr); if (r) { p = r; free(r); } return p.empty() ? "." : dirOf(p);
}
// 從鍵盤讀密碼，不顯示。不是鍵盤（例如接在別的程式後面）就讀一行
bool readPass(const char* ask, std::string& out) {
    out.clear(); const bool tty = isatty(0); termios was, now; if (tty) { fprintf(stderr, "%s", ask); fflush(stderr); if (tcgetattr(0, &was) != 0) return false; now = was; now.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSAFLUSH, &now); }
    int c; while ((c = getchar()) != EOF && c != '\n') if (c != '\r') out += (char)c; if (tty) { tcsetattr(0, TCSAFLUSH, &was); fprintf(stderr, "\n"); } return c != EOF || !out.empty();
}
int passwd(Store& st) {
    std::string a, b; const bool tty = isatty(0); if (!readPass("新密碼（輸入時不會顯示）：", a)) { LOG("沒有輸入密碼"); return 1; } { const std::string w = weakPass(a); if (!w.empty()) { LOG("✗ %s", w.c_str()); return 1; } } if (tty && (!readPass("再輸入一次：", b) || a != b)) { LOG("✗ 兩次輸入的不一樣，沒有改"); return 1; }
    if (!st.changePass(makePass(a))) { LOG("✗ 存不進資料庫：%s", st.db.err.c_str()); return 1; } LOG("密碼設好了。原本登入的地方都要重新登入"); return 0;
}
int add(Store& st, const std::string& f) {
    Parcel p, q; std::vector<std::string> need; std::string err, why; int code = 0; bool began = false; size_t sent = 0;
    const bool ok = readParcel(f, p, [&](const std::string& h, const std::string& d) { if (!began) { began = true; why = st.begin(parcelHead(p).substr(8), q, need, &code); } if (!why.empty()) return false; if (std::find(need.begin(), need.end(), h) == need.end()) return true; sent += d.size(); why = st.put(h, d, &code); return why.empty(); }, &err);
    if (ok) why = st.finish(p.id, &code); if (!ok || !why.empty()) { if (began) st.cancel(p.id, &code); LOG("✗ %s：%s", f.c_str(), why.empty() ? err.c_str() : why.c_str()); return 1; } LOG("放好了：%s（/s/%s，%s，新的內容 %s）", p.title.c_str(), p.id.c_str(), sizeText(p.bytes()).c_str(), sizeText(sent).c_str()); return 0;
}
int serve(const SiteOpt& o) {
    rlimit l; if (getrlimit(RLIMIT_NOFILE, &l) == 0 && l.rlim_cur < 8192) { l.rlim_cur = l.rlim_max == RLIM_INFINITY ? 8192 : mmin<rlim_t>(8192, l.rlim_max); setrlimit(RLIMIT_NOFILE, &l); }      // 每條連線要一個檔案代號
    Site site; std::string err; const bool ok = site.open(o, &err) && site.listen(&err); if (getrlimit(RLIMIT_NOFILE, &l) == 0 && l.rlim_cur != RLIM_INFINITY && l.rlim_cur < site.net.maxConns + 64) site.net.maxConns = (size_t)mmax<i64>(16, (i64)l.rlim_cur - 64); if (!ok) { LOG("✗ %s", err.c_str()); return 1; } const std::string at = o.url.empty() ? "http://" + (o.host == "0.0.0.0" ? std::string("（這台機器的位址）") : o.host) + ":" + std::to_string(site.net.port()) : o.url; LOG("網站開好了：%s/　管理：%s/admin　按 Ctrl-C 結束", at.c_str(), at.c_str());
    if (site.st.get("pass").empty()) LOG("還沒有設定密碼，所以管理頁還不能用。另外開一個終端機執行：img2movie-site passwd"); if (o.host == "0.0.0.0" && o.url.rfind("https://", 0) != 0) LOG("提醒：沒有加密的網址（http）會讓密碼在網路上直接傳，而且 iPhone 和新版 Safari 會慢十幾倍。請照 README 加上 https");
    for (int s : {SIGINT, SIGTERM}) signal(s, [](int) { gEnd = 1; }); while (!gEnd) site.step(1000); LOG("網站關掉了"); return 0;
}

}  // namespace

int main(int argc, char** argv) {
    SiteOpt o; o.db = joinPath(selfDir(), "site.db"); std::vector<std::string> pos; setvbuf(stderr, nullptr, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        std::string s = argv[i], v; if (s.rfind("--", 0) != 0) { pos.push_back(s); continue; } if (s == "--help") { puts(HELP); return 0; } if (s == "--proxy") { o.proxy = i + 1 < argc && goodIp(argv[i + 1]) ? argv[++i] : "127.0.0.1"; continue; } const size_t e = s.find('='); if (e != std::string::npos) { v = s.substr(e + 1); s.resize(e); } else if (i + 1 < argc) v = argv[++i]; else { LOG("%s 後面要有東西", s.c_str()); return 2; }
        const f64 n = atof(v.c_str()); if (s == "--db") o.db = v; else if (s == "--host") o.host = v; else if (s == "--url") o.url = v; else if (s == "--proxy" && goodIp(v)) o.proxy = v; else if (s == "--port" && n >= 1 && n < 65536) o.port = (int)n; else if (s == "--limit" && n >= 1) o.limit = (u64)(n * 1e6); else if (s == "--cache" && n >= 1) o.cache = (u64)(n * 1e6); else { LOG("看不懂 %s %s。用 --help 看說明", s.c_str(), v.c_str()); return 2; }
    }
    if (!o.url.empty() && o.url.rfind("https://", 0) != 0 && o.url.rfind("http://", 0) != 0) { LOG("--url 要寫完整，例如 https://movie.example.com"); return 2; }
    const std::string cmd = pos.empty() ? "serve" : pos[0]; if (cmd == "help") { puts(HELP); return 0; } if (cmd == "serve") return serve(o); std::string err;
    if (cmd == "backup" || cmd == "restore") { if (pos.size() != 2) { LOG("用法：img2movie-site %s 檔", cmd.c_str()); return 2; } const bool ok = cmd == "backup" ? backupDb(o.db, pos[1], &err) : restoreDb(pos[1], o.db, &err); if (!ok) { LOG("✗ %s", err.c_str()); return 1; } LOG(cmd == "backup" ? "備份好了：%s（裡面有密碼的雜湊，請收好）" : "還原好了：%s。所有人都要重新登入；管理密碼也回到備份那時候的，要換就執行 img2movie-site passwd", pos[1].c_str()); return 0; }
    Store st; st.limit = o.limit; if (cmd != "passwd" && cmd != "add" && cmd != "list" && cmd != "remove") { LOG("沒有「%s」這個指令。用 --help 看說明", cmd.c_str()); return 2; } if (!st.open(o.db, &err)) { LOG("✗ %s", err.c_str()); return 1; }
    if (cmd == "passwd") return passwd(st); if (cmd == "add") { if (pos.size() < 2) { LOG("用法：img2movie-site add 檔.i2m …"); return 2; } int bad = 0; for (size_t i = 1; i < pos.size(); i++) bad |= add(st, pos[i]); return bad; }
    if (cmd == "list") { for (auto& s : st.scenes()) printf("%-24s %6s %9s  %s%s\n", s.id.c_str(), lengthText(s.seconds).c_str(), sizeText(s.bytes).c_str(), s.title.c_str(), s.hidden ? "（已下架）" : ""); return 0; }
    if (pos.size() != 2) { LOG("用法：img2movie-site remove 代號"); return 2; } int code = 0; const std::string why = st.erase(pos[1], &code); if (!why.empty()) { LOG("✗ %s：%s", pos[1].c_str(), why.c_str()); return 1; } LOG("刪掉了：%s", pos[1].c_str()); return 0;
}
