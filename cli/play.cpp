// play：互動播放器。開一個只有自己連得到的網頁：播放、暫停、倒退、逐格、變速，攝影機隨便移動，加鏡頭點，輸出影片。
//   算圖執行緒：動的時候每格 1–2 次取樣＋時間累積；停下來就改用完整解析度一直累積，越看越乾淨。
//   網路執行緒：網頁、WebSocket（畫面是 JPEG，操作是 JSON）、管理輸出影片的子程序。
// 任何時間點的畫面都能直接算出來（見 film.h），所以倒退和跳時間都不用特別處理。
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "../engine/core/os.h"
#include "../engine/net/http.h"
#include "cli.h"
#include "web.inc"
extern char** environ;

namespace i2m {
bool inRange(const std::string& ip, const std::string& cidr) {
    auto num = [](const std::string& s) { u32 v = 0; auto q = nums(s); for (int i = 0; i < 4; i++) v = v << 8 | (u32)(i < (int)q.size() ? q[(size_t)i] : 0); return v; };
    auto dots = [](std::string s) { for (char& c : s) if (c == '.') c = ' '; return s; };
    size_t sl = cidr.find('/'); int bits = sl == std::string::npos ? 32 : mclamp(atoi(cidr.c_str() + sl + 1), 0, 32); u32 m = bits ? ~0u << (32 - bits) : 0;
    return (num(dots(ip)) & m) == (num(dots(cidr.substr(0, sl))) & m);
}
// 別的網站的網頁不能偷偷連進來：Host 要是位址或內部名稱（防 DNS 重新綁定），Origin 要和 Host 相同
bool hostOk(std::string h) {
    size_t c = h.rfind(':'); if (c != std::string::npos && h.find(']') == std::string::npos) h = h.substr(0, c); if (h.empty()) return false; if (h[0] == '[') return true;
    bool ip = true; for (char x : h) if (!isdigit((u8)x) && x != '.') ip = false;
    if (ip || h.find('.') == std::string::npos) return true;
    for (const char* e : {".ts.net", ".local", ".lan", ".internal", ".localhost"}) { size_t n = strlen(e); if (h.size() > n && h.compare(h.size() - n, n, e) == 0) return true; }
    return false;
}
bool safeName(const std::string& s) { if (s.empty() || s.size() > 80 || s[0] == '.') return false; for (char c : s) if ((u8)c < 0x20 || strchr("/\\:*?\"<>|", c)) return false; return true; }
namespace {

volatile sig_atomic_t gStop = 0;
std::string jstr(const std::string& s) { return Json(s).dump(); }
struct FreeCam { Vec3 p; f32 yaw = 0, pitch = 0, roll = 0, fov = 40, lens = 0, focus = 5; std::string follow; };      // follow：位置與方向相對於這個角色（跟著它走、跟著它轉）
struct Client { int sent = 0, acked = 0; bool hidden = false; };
struct Job {
    int id = 0; std::string kind, file, state = "wait", note; std::vector<std::string> argv; int done = 0, total = 0; f64 eta = 0, per = 0; std::string stage;
    pid_t pid = -1; int fd = -1; std::string buf, log;
    std::string json() const { return strf("{\"id\":%d,\"kind\":%s,\"file\":%s,\"state\":%s,\"stage\":%s,\"done\":%d,\"total\":%d,\"eta\":%.0f,\"per\":%.2f,\"note\":%s}", id, jstr(kind).c_str(), jstr(file).c_str(), jstr(state).c_str(), jstr(stage).c_str(), done, total, eta, per, jstr(note).c_str()); }
};

struct Player {
    Film F; Renderer R; Stage S; NetServer net; std::string filmPath, outDir, camDir, webFile; std::vector<std::string> allow, extra; std::vector<std::string> thumbs; std::vector<u8> refJpg;
    std::mutex mu; std::condition_variable cv;
    // ── mu 保護 ──
    bool quit = false, playing = false, loop = true; f64 tBase = 0, wBase = 0; f32 rate = 1, ra = 0, rb = 10;
    int mode = 0; FreeCam fc; bool autoQ = true; int liveH = 540, liveSpp = 2, fullSpp = 256;                         // mode：0 影片鏡頭、1 自由、2 我的鏡頭
    u64 rev = 1, jump = 1; std::map<int, Client> clients; std::vector<std::function<void()>> tasks;       // tasks：會碰到 Film 或算圖器的事，交給算圖執行緒做
    std::string frame; int frameNo = 0; bool frameNew = false; std::vector<std::pair<int, std::string>> texts;       // 要送出去的（−1＝每個人）
    // ── 只有算圖執行緒用 ──
    std::vector<Shot> mine; Json mineDoc; f32 curT = 0; Camera curCam;
    // ── 只有網路執行緒用 ──
    std::vector<Job> jobs; int nextJob = 1; std::vector<std::string> tracks;

    f64 clock(f64 now) {                                                      // 現在播到第幾秒（呼叫時要拿著 mu）
        if (!playing) return tBase;
        f64 t = tBase + (now - wBase) * rate, L = rb - ra;
        if (rate > 0 ? t >= rb : t <= ra) {
            if (loop && L > 0.01) { t = rate > 0 ? ra + fmod(t - ra, L) : rb - fmod(rb - t, L); tBase = t; wBase = now; jump++; }
            else { t = rate > 0 ? rb : ra; tBase = t; playing = false; rev++; }
        }
        return mclamp(t, 0.0, (f64)F.duration);
    }
    void setTime(f64 t, bool cut) { tBase = mclamp(t, 0.0, (f64)F.duration); wBase = nowSec(); rev++; if (cut) jump++; }
    void say(int to, const std::string& s) { { std::lock_guard<std::mutex> l(mu); texts.push_back({to, s}); } net.wake(); }
    bool someoneReady() const { for (auto& c : clients) if (!c.second.hidden && c.second.sent - c.second.acked < 3) return true; return false; }

    Camera freeCamera(const FreeCam& f, f32 t) const {
        Camera c; Quat q = qy(f.yaw) * qx(f.pitch) * qz(f.roll); Vec3 p = f.p; if (!f.follow.empty()) { Xf r = F.actorRoot(f.follow, t); p = r.pt(p); q = r.q * q; }
        if (F.hasGround) p.y = mmax(p.y, F.ground.height(p.x, p.z) + 0.10f);      // 不要鑽到地底下
        c.pos = p; c.q = q; c.fovy = f.fov; c.lens = f.lens; c.focus = f.focus; return c;
    }
    Camera viewCamera(int m, const FreeCam& f, f32 t) {
        if (m == 1) { Camera c = freeCamera(f, t); c.exposure = F.camera(t).exposure; return c; }      // 曝光跟著影片那一刻的鏡頭，切換時不會忽明忽暗
        if (m == 2 && !mine.empty()) { std::swap(F.shots, mine); Camera c = F.camera(t); std::swap(F.shots, mine); return c; }
        return F.camera(t);
    }
    static void angles(const Quat& q, f32* yaw, f32* pitch, f32* roll) { Vec3 f = rot(q, Vec3(0, 0, -1)); *yaw = atan2f(-f.x, -f.z); *pitch = asinf(mclamp(f.y, -1.0f, 1.0f)); Quat r = conj(qy(*yaw) * qx(*pitch)) * q; *roll = 2 * atan2f(r.z, r.w); if (*roll > PI) *roll -= TAU; if (*roll < -PI) *roll += TAU; }
    void emit(const Image& im, f32 t, bool pl, int shot, int m, const Camera& c, int spp, int target, f64 ms, bool still) {      // pl：取樣這一格的時候是不是在播放（要和 t 同一瞬間）
        static thread_local std::vector<u8> jpg; encodeJpeg(im.px.data(), im.w, im.h, still ? 92 : 78, jpg, !still);
        std::string r; for (auto& a : F.actors) { if (a->order() > 1) continue; Xf x = a->root(t); f32 yw, pi, ro; angles(x.q, &yw, &pi, &ro); r += strf("%s%s:[%.4f,%.4f,%.4f,%.5f]", r.empty() ? "" : ",", jstr(a->id).c_str(), x.p.x, x.p.y, x.p.z, yw); }
        f32 yaw, pitch, roll; angles(c.q, &yaw, &pitch, &roll);
        std::lock_guard<std::mutex> l(mu); frameNo++;
        std::string h = strf("{\"n\":%d,\"t\":%.4f,\"playing\":%s,\"rate\":%g,\"loop\":%s,\"range\":[%g,%g],\"shot\":%d,\"mode\":%d,\"w\":%d,\"h\":%d,\"spp\":%d,\"target\":%d,\"ms\":%.1f,\"q\":%d,\"cam\":{\"p\":[%.4f,%.4f,%.4f],\"yaw\":%.5f,\"pitch\":%.5f,\"roll\":%.5f,\"fov\":%.3f,\"lens\":%.5f,\"focus\":%.3f},\"follow\":%s,\"roots\":{%s}}",
                             frameNo, t, pl ? "true" : "false", rate, loop ? "true" : "false", ra, rb, shot, m, im.w, im.h, spp, target, ms, autoQ ? 0 : liveH, c.pos.x, c.pos.y, c.pos.z, yaw, pitch, roll, c.fovy, c.lens, c.focus, jstr(m == 1 ? fc.follow : "").c_str(), r.c_str());
        u32 n = (u32)h.size(); frame.assign((const char*)&n, 4); frame += h; frame.append((const char*)jpg.data(), jpg.size()); frameNew = true;
        net.wake();
    }
    void renderLoop() {
        u64 sRev = 0, sJump = 0; int settle = 0, spp = 0, next = 0, pShot = -1, pMode = -1; u32 seed = 1; Image im; Camera prev; f32 t = 0; RenderOpt live, full; live.fast = true; live.bounces = mmin(F.bounces, 3); live.fogSky = true; live.denoise = 1; full.bounces = F.bounces; full.denoise = F.denoise; full.fogSky = true;
        int fw = F.width, fh = F.height; while ((i64)fw * fh > 2100000) { fw = fw * 3 / 4 & ~1; fh = fh * 3 / 4 & ~1; }
        const int batch = fw * fh > 1500000 ? 2 : 4; int rw = fw, rh = fh;
        std::unique_lock<std::mutex> l(mu);
        while (!quit) {
            if (!tasks.empty()) { auto q = std::move(tasks); tasks.clear(); l.unlock(); for (auto& f : q) f(); l.lock(); continue; }
            bool moving = playing || rev != sRev, work = moving || settle > 0 || spp < fullSpp;
            if (!work || !someoneReady()) { cv.wait_for(l, std::chrono::milliseconds(400)); continue; }
            f64 t0 = nowSec();
            if (moving || settle > 0) {
                f32 nt = (f32)clock(t0); const bool pl = playing; bool cut = jump != sJump; if (moving) settle = playing ? 0 : 7; else settle--;
                sRev = rev; sJump = jump; int m = mode; FreeCam f = fc; int h = mclamp(liveH, 180, 1080) & ~1, w = (h * F.width / F.height) & ~1, ls = mclamp(liveSpp, 1, 8); l.unlock();
                t = nt; const std::vector<Shot>& sh = m == 2 && !mine.empty() ? mine : F.shots; int shot = 0; for (size_t i = 0; i < sh.size(); i++) if (t >= sh[i].from - 1e-4f) shot = (int)i;
                Camera c = viewCamera(m, f, t); if (R.w() != w || R.h() != h || m != pMode || (m != 1 && shot != pShot)) cut = true;
                R.resize(w, h); S.frame(t); R.setCamera(c, cut ? nullptr : &prev); R.trace(0, ls, true, live, seed++); R.finish(ls, live, w, h, cut); R.readback(im);
                prev = c; pShot = shot; pMode = m; curT = t; curCam = c; spp = 0; next = 16;
                f64 t1 = nowSec(); if (autoQ && moving && !cut) tuneQuality((t1 - t0) * 1e3, h); emit(im, t, pl, shot, m, c, 0, fullSpp, (t1 - t0) * 1e3, false); if (gVerbose) LOG("t=%.2f 共 %.1f ms：顯示卡 %.1f（加速結構 %.1f、追蹤 %.1f、濾波與後製 %.1f）、壓縮 %.1f", t, (nowSec() - t0) * 1e3, R.stats.msTotal, R.stats.msBuild, R.stats.msTrace, R.stats.msFilter, (nowSec() - t1) * 1e3);
                l.lock();
            } else {                                                          // 停著：完整解析度一批一批累積
                int m = mode, target = fullSpp; l.unlock();
                if (!spp) { const bool ex = exporting; rw = ex ? mmin(R.w(), fw) : fw; rh = ex ? mmin(R.h(), fh) : fh; R.resize(rw, rh); S.frame(t); R.setCamera(curCam); }      // 正在輸出影片時維持小尺寸，把顯存讓給它
                R.trace(spp, batch, spp == 0, full, 9001); spp += batch;
                if (spp >= next || spp >= target) { R.finish(spp, full, rw, rh); R.readback(im); emit(im, t, false, pShot, m, curCam, spp, target, (nowSec() - t0) * 1e3, true); next *= 2; }
                l.lock();
            }
        }
    }
    // 自動畫質：和像素數成正比的時間（追蹤、濾波）與固定的時間分開量，挑一個大約 15 格／秒以上的最大尺寸。同一張顯示卡上有別的程式在跑時會自己降下來
    f64 qFix = 0, qPix = 0, qAt = 0; int qN = 0;
    void tuneQuality(f64 ms, int h) {
        static const int L[] = {360, 432, 540, 720}; f64 px = R.stats.msTrace + R.stats.msFilter, k = (f64)h * h, now = nowSec(); f64 a = mmax(0.0, ms - px), b = px / k, w = qN < 6 ? 1.0 / (qN + 1) : 0.15; qFix += (a - qFix) * w; qPix += (b - qPix) * w; qN++;
        if (qN < 6 || now - qAt < 1.5) return;
        int best = L[0]; for (int v : L) if (qFix + qPix * v * v < (v > h ? 58 : 68)) best = v; if (best == h) return;
        std::lock_guard<std::mutex> g(mu); if (autoQ && liveH == h) { liveH = best; qAt = now; }
    }
    void makeThumbs() {
        Image im; RenderOpt o; o.bounces = 3; const int h = 108, w = h * F.width / F.height & ~1;
        for (auto& s : F.shots) { f32 t = (s.from + s.to) * 0.5f; Camera c = F.camera(t); R.resize(w, h); S.frame(t); R.setCamera(c); for (int k = 0; k < 24; k += 8) R.trace(k, 8, k == 0, o); R.finish(24, o, w, h); R.readback(im); std::vector<u8> j; encodeJpeg(im.px.data(), w, h, 82, j); thumbs.push_back(std::string((const char*)j.data(), j.size())); }
    }
    // ── 現在的畫面 → 一個鏡頭鍵（film.json 的寫法，可以直接貼過去）
    Json keyNow(const FreeCam* f) {
        Json k = Json::obj(); auto r3 = [](Vec3 v) { auto q = [](f32 x) { return (f64)lrintf(x * 1000) / 1000; }; Json j = Json::arr(); j.a = {Json(q(v.x)), Json(q(v.y)), Json(q(v.z))}; return j; }; k.set("t", Json((f64)lrintf(curT * 1000) / 1000));
        Vec3 p = curCam.pos, l = p + curCam.fwd() * mmax(0.3f, curCam.focus);
        if (f && !f->follow.empty()) { Xf r = F.actorRoot(f->follow, curT); auto rel = [&](Vec3 v) { v = r.inv(v); Json j = Json::obj(); j.set("of", Json(f->follow)); j.set("offset", r3(Vec3(v.x, v.y, -v.z))); return j; }; k.set("at", rel(p)); k.set("look", rel(l)); }
        else { k.set("at", r3(p)); k.set("look", r3(l)); }
        k.set("fov", Json((f64)lrintf(curCam.fovy * 100) / 100)); f32 yw, pi, ro; angles(curCam.q, &yw, &pi, &ro); if (fabsf(ro) > 0.002f) k.set("roll", Json((f64)lrintf(ro / DEG * 100) / 100)); if (curCam.lens > 0) { k.set("lens", Json((f64)lrintf(curCam.lens * 1e5f) / 1e5)); k.set("focus", Json((f64)lrintf(curCam.focus * 1000) / 1000)); }
        return k;
    }
    bool setMine(const Json& shots, std::string* err) { std::vector<Shot> s; size_t e0 = F.ctx.errors.size(); bool ok = F.parseShots(shots, s, "我的鏡頭"); if (!ok) { if (err) *err = F.ctx.errors[e0]; F.ctx.errors.resize(e0); return false; } mine = s; mineDoc = shots; return true; }

    // ───────────── 網路執行緒 ─────────────
    std::string hello() {
        std::string s = strf("{\"op\":\"hello\",\"title\":%s,\"duration\":%g,\"fps\":%g,\"size\":[%d,%d],\"refTime\":%g,\"hasRef\":%s,\"q\":%d,\"shots\":[", jstr(F.title).c_str(), F.duration, F.fps, F.width, F.height, F.refTime, refJpg.empty() ? "false" : "true", autoQ ? 0 : liveH);
        for (size_t i = 0; i < F.shots.size(); i++) s += strf("%s{\"from\":%g,\"to\":%g,\"name\":%s}", i ? "," : "", F.shots[i].from, F.shots[i].to, jstr(F.shots[i].name).c_str());
        s += "],\"actors\":["; bool first = true; for (auto& a : F.actors) if (a->order() <= 1) { s += (first ? "" : ",") + jstr(a->id); first = false; }
        s += "],\"tracks\":["; for (size_t i = 0; i < tracks.size(); i++) s += (i ? "," : "") + jstr(tracks[i]); return s + "]," + jobList() + "}";
    }
    std::string jobList() const { std::string s = "\"jobs\":["; for (size_t i = 0; i < jobs.size(); i++) s += (i ? "," : "") + jobs[i].json(); return s + "]"; }
    void tellJobs() { std::string s = "{\"op\":\"jobs\"," + jobList() + "}"; std::vector<int> ids; { std::lock_guard<std::mutex> l(mu); for (auto& c : clients) ids.push_back(c.first); } for (int id : ids) net.wsSend(id, s.data(), s.size(), true); }
    void onHttp(const HttpRequest& q, HttpResponse& r) {
        if (!hostOk(q.header("host"))) { r.status = 403; r.body = "這個網址不能用"; return; }
        r.headers.push_back({"Cache-Control", "no-store"}); r.headers.push_back({"X-Frame-Options", "SAMEORIGIN"}); r.headers.push_back({"Referrer-Policy", "no-referrer"});
        if (q.path == "/" || q.path == "/index.html") { r.type = "text/html; charset=utf-8"; if (webFile.empty() || !readFile(webFile, r.body)) r.body.assign((const char*)WEB_index_html, sizeof WEB_index_html); }
        else if (q.path == "/ref.jpg" && !refJpg.empty()) { r.type = "image/jpeg"; r.body.assign((const char*)refJpg.data(), refJpg.size()); }
        else if (q.path.rfind("/thumb/", 0) == 0 && (size_t)atoi(q.path.c_str() + 7) < thumbs.size()) { r.type = "image/jpeg"; r.body = thumbs[(size_t)atoi(q.path.c_str() + 7)]; }
        else if (q.path.rfind("/out/", 0) == 0) { std::string n = urlDecode(q.path.substr(5)); if (!safeName(n)) { r.status = 404; return; } r.type = mimeType(n); if (n.size() > 4 && n.substr(n.size() - 4) == ".mp4") r.type = "video/mp4"; r.file = joinPath(outDir, n); if (!queryValue(q.query, "download").empty()) r.headers.push_back({"Content-Disposition", "attachment"}); }
        else if (q.path == "/favicon.ico") r.status = 204;
        else { r.status = 404; r.body = "沒有這一頁"; }
    }
    void addJob(Job j) { j.id = nextJob++; jobs.push_back(j); tellJobs(); }
    void exportJob(const Json& m, int conn) {
        std::string kind = m.str("kind", "video"), name = m.str("name", ""), src = m.str("source", "film"); if (name.empty()) name = "影片"; std::string ext = kind == "still" ? ".png" : ".mp4"; if (!safeName(name)) { say(conn, "{\"op\":\"error\",\"text\":\"檔名不能有特殊符號\"}"); return; }
        std::string file = name + ext; for (int i = 2; fileExists(joinPath(outDir, file)) || used(file); i++) file = name + strf("-%d", i) + ext;
        Vec2 sz = m.vec2("size", Vec2((f32)F.width, (f32)F.height)); int w = mclamp((int)sz.x, 160, 3840) & ~1, h = mclamp((int)sz.y, 90, 2160) & ~1, spp = mclamp(m.i("spp", 64), 1, 4096), sl = mclamp(m.i("slices", 4), 1, 32); f32 from = mclamp(m.f("from", 0), 0.0f, F.duration), to = mclamp(m.f("to", F.duration), 0.0f, F.duration);
        Job j; j.kind = kind; j.file = file; std::string dst = joinPath(outDir, file); std::vector<std::string> v{"nice", "-n", "5", selfPath(), kind == "still" ? "look" : "render", filmPath, "--size", strf("%dx%d", w, h), "--spp", strf("%d", spp), "--out", dst};
        if (kind == "still") { f32 t; { std::lock_guard<std::mutex> l(mu); t = (f32)clock(nowSec()); } v.insert(v.end(), {"--t", strf("%.4f", t), "--slices", "1"}); from = 0; to = F.duration; } else v.insert(v.end(), {"--from", strf("%g", from), "--to", strf("%g", to), "--fps", strf("%g", mclamp(m.f("fps", F.fps), 1.0f, 120.0f)), "--slices", strf("%d", sl), "--progress"});
        v.insert(v.end(), extra.begin(), extra.end()); j.argv = v;
        if (src == "film") { addJob(j); return; }
        // 自由相機或我的鏡頭：算圖執行緒把鏡頭寫成檔案，再排進去
        int id = nextJob; std::string sf = joinPath(outDir, strf(".jobs/%d-%d.json", (int)getpid(), id)); FreeCam f; int md; { std::lock_guard<std::mutex> l(mu); f = fc; md = mode; }
        auto pend = std::make_shared<Job>(j);
        { std::lock_guard<std::mutex> l(mu); tasks.push_back([=, this] {
            Json d = Json::obj(), list = Json::arr(); if (src == "mine" && !mine.empty()) list = mineDoc; else { Json k = keyNow(md == 1 ? &f : nullptr); k.set("from", Json(from)); k.set("to", Json(to)); k.set("t", Json(from)); k.set("name", Json("自由相機")); list.push(k); }
            d.set("shots", list); makeDirs(joinPath(outDir, ".jobs")); writeFile(sf, d.dump(1)); std::lock_guard<std::mutex> g(mu); pend->argv.insert(pend->argv.end(), {"--shots", sf}); ready_.push_back(*pend); net.wake(); }); }
        cv.notify_all();
    }
    std::atomic<bool> exporting{false};                                       // 有輸出工作正在跑
    std::vector<Job> ready_;                                                  // 鏡頭檔寫好、等著排進 jobs 的（mu 保護）
    bool used(const std::string& f) const { for (auto& j : jobs) if (j.file == f && j.state != "fail" && j.state != "cancel") return true; return false; }
    void startJob(Job& j) {
        int p[2]; if (!pipePrivate(p)) { j.state = "fail"; return; }
        makeDirs(joinPath(outDir, ".jobs")); j.log = joinPath(outDir, strf(".jobs/%d-%d.log", (int)getpid(), j.id)); posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa); posix_spawn_file_actions_adddup2(&fa, p[1], 1); posix_spawn_file_actions_addopen(&fa, 2, j.log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644); posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
        std::vector<char*> v; for (auto& s : j.argv) v.push_back((char*)s.c_str()); v.push_back(nullptr); int rc = posix_spawnp(&j.pid, v[0], &fa, nullptr, v.data(), environ); posix_spawn_file_actions_destroy(&fa); ::close(p[1]);
        if (rc != 0) { ::close(p[0]); j.state = "fail"; j.note = "啟動不了"; j.pid = -1; return; }
        fcntl(p[0], F_SETFL, O_NONBLOCK); j.fd = p[0]; j.state = "run"; j.stage = "load";
    }
    void pumpJobs() {
        bool ch = false; { std::lock_guard<std::mutex> l(mu); for (auto& j : ready_) { j.id = nextJob++; jobs.push_back(j); ch = true; } ready_.clear(); }
        bool busy = false; for (auto& j : jobs) {
            if (j.state != "run") continue;
            char b[4096]; ssize_t n; while ((n = read(j.fd, b, sizeof b)) > 0) j.buf.append(b, (size_t)n);
            for (size_t e; (e = j.buf.find('\n')) != std::string::npos; j.buf.erase(0, e + 1)) { std::string er; Json q = Json::parse(j.buf.substr(0, e), &er); if (!er.empty()) continue; j.stage = q.str("stage", j.stage); j.done = q.i("done", j.done); j.total = q.i("total", j.total); j.eta = q["eta"].num(j.eta); j.per = q["perFrame"].num(j.per); ch = true; }
            int st; pid_t r = waitpid(j.pid, &st, WNOHANG);
            if (r == j.pid) { ::close(j.fd); j.fd = -1; j.pid = -1; ch = true; if (j.state == "run") j.state = WIFEXITED(st) && WEXITSTATUS(st) == 0 ? "done" : "fail"; if (j.state == "fail") { std::string s; readFile(j.log, s); if (s.size() > 400) s = s.substr(s.size() - 400); while (!s.empty() && ((u8)s[0] & 0xC0) == 0x80) s.erase(0, 1); j.note = s.empty() ? "沒有訊息" : s; } }
            else busy = true;
        }
        if (!busy) for (auto& j : jobs) if (j.state == "wait") { startJob(j); busy = true; ch = true; break; }
        if (busy != exporting) { exporting = busy; { std::lock_guard<std::mutex> l(mu); rev++; } cv.notify_all(); }
        if (ch) tellJobs();
    }
    void cancelJob(int id) { for (auto& j : jobs) if (j.id == id) { if (j.state == "run" && j.pid > 0) { kill(j.pid, SIGTERM); int st; waitpid(j.pid, &st, 0); ::close(j.fd); j.fd = -1; j.pid = -1; j.state = "cancel"; } else if (j.state == "wait") j.state = "cancel"; } tellJobs(); }
    void listTracks() { tracks.clear(); std::string d = camDir; FILE* f = popen(("ls -1 -- '" + d + "' 2>/dev/null").c_str(), "r"); if (!f) return; char b[512]; while (fgets(b, sizeof b, f)) { std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); if (s.size() > 5 && s.substr(s.size() - 5) == ".json") tracks.push_back(s.substr(0, s.size() - 5)); } pclose(f); }

    void onMessage(int conn, const std::string& text) {
        std::string err; Json m = Json::parse(text, &err); if (!err.empty() || !m.isObj()) return;
        std::string op = m.str("op", ""); f64 now = nowSec();
        std::unique_lock<std::mutex> l(mu);
        if (op == "ack") { auto it = clients.find(conn); if (it != clients.end()) it->second.acked = mmax(it->second.acked, m.i("n", 0)); }
        else if (op == "hidden") { auto it = clients.find(conn); if (it != clients.end()) { it->second.hidden = m.boolean("v", false); it->second.acked = it->second.sent; } }
        else if (op == "play") { f64 t = clock(now); f32 r = mclamp(m.f("rate", rate), -8.0f, 8.0f); if (fabsf(r) < 0.01f) r = 1; if (r > 0 && t >= rb - 1e-3) { t = ra; jump++; } else if (r < 0 && t <= ra + 1e-3) { t = rb; jump++; } rate = r; tBase = t; wBase = now; playing = true; rev++; }
        else if (op == "pause") { f64 t = clock(now); playing = false; tBase = lrint(t * F.fps) / (f64)F.fps; tBase = mclamp(tBase, 0.0, (f64)F.duration); rev++; }
        else if (op == "seek") setTime(m.f("t", 0), true);
        else if (op == "step") { f64 t = clock(now); playing = false; setTime((lrint(t * F.fps) + m.i("d", 1)) / (f64)F.fps, abs(m.i("d", 1)) > 6); }
        else if (op == "loop") { loop = m.boolean("on", true); rev++; }
        else if (op == "range") { f32 a = mclamp(m.f("a", 0), 0.0f, F.duration), b = mclamp(m.f("b", F.duration), 0.0f, F.duration); if (b - a > 0.05f) { f64 t = clock(now); ra = a; rb = b; tBase = t; wBase = now; rev++; } }
        else if (op == "quality") { int h = m.i("h", liveH); autoQ = h <= 0; if (!autoQ) liveH = mclamp(h, 180, 1080); liveSpp = mclamp(m.i("spp", liveSpp), 1, 8); rev++; }
        else if (op == "cam") {
            std::string k = m.str("mode", ""); int o = mode; if (k == "film") mode = 0; else if (k == "mine") mode = 2; else { mode = 1; FreeCam f = fc; f.p = m.vec3("p", f.p); f.yaw = m.f("yaw", f.yaw); f.pitch = mclamp(m.f("pitch", f.pitch), -1.55f, 1.55f); f.roll = m.f("roll", f.roll); f.fov = mclamp(m.f("fov", f.fov), 3.0f, 120.0f); f.lens = mclamp(m.f("lens", f.lens), 0.0f, 0.2f); f.focus = mclamp(m.f("focus", f.focus), 0.05f, 500.0f); if (m.has("follow")) f.follow = m.str("follow", ""); if (f.follow != fc.follow) jump++; if (isfinite(f.p.x + f.p.y + f.p.z + f.yaw + f.pitch + f.roll) && len(f.p) < 1e4f) fc = f; }
            if (o != mode && !m.boolean("smooth", false)) jump++;
            rev++;
        }
        else if (op == "pick") { f32 x = m.f("x", 0.5f), y = m.f("y", 0.5f); std::string why = m.str("why", "focus"); tasks.push_back([=, this] { Vec3 w; f32 d = 0; bool ok = R.pick((int)(x * R.w()), (int)(y * R.h()), &w, &d); say(conn, ok ? strf("{\"op\":\"pick\",\"why\":%s,\"ok\":true,\"p\":[%.4f,%.4f,%.4f],\"depth\":%.4f}", jstr(why).c_str(), w.x, w.y, w.z, d) : strf("{\"op\":\"pick\",\"why\":%s,\"ok\":false}", jstr(why).c_str())); }); }
        else if (op == "key") { FreeCam f = fc; int md = mode; tasks.push_back([=, this] { Json k = keyNow(md == 1 ? &f : nullptr); say(conn, "{\"op\":\"key\",\"key\":" + k.dump() + "}"); }); }
        else if (op == "track") { Json s = m["shots"]; bool show = m.boolean("show", false); tasks.push_back([=, this] { std::string e; if (s.size() && !setMine(s, &e)) say(conn, "{\"op\":\"error\",\"text\":" + jstr(e) + "}"); if (!s.size()) { mine.clear(); mineDoc = Json(); } std::lock_guard<std::mutex> g(mu); if (show && !mine.empty()) { mode = 2; jump++; } else if (mine.empty() && mode == 2) mode = 0; rev++; }); }
        else if (op == "saveTrack" || op == "loadTrack") {
            std::string n = m.str("name", ""); Json s = m["shots"]; l.unlock(); if (!safeName(n)) { say(conn, "{\"op\":\"error\",\"text\":\"名字不能有特殊符號\"}"); return; } std::string f = joinPath(camDir, n + ".json");
            if (op == "saveTrack") { Json d = Json::obj(); d.set("shots", s); makeDirs(camDir); if (writeFile(f, d.dump(1))) { listTracks(); std::string t = "{\"op\":\"tracks\",\"tracks\":["; for (size_t i = 0; i < tracks.size(); i++) t += (i ? "," : "") + jstr(tracks[i]); say(-1, t + "],\"saved\":" + jstr(f) + "}"); } else say(conn, "{\"op\":\"error\",\"text\":\"存不了檔案\"}"); }
            else { Json d; if (Json::load(f, d, &err)) say(conn, "{\"op\":\"loaded\",\"name\":" + jstr(n) + ",\"shots\":" + (d.isObj() ? d["shots"] : d).dump() + "}"); else say(conn, "{\"op\":\"error\",\"text\":" + jstr(err) + "}"); }
            return;
        }
        else if (op == "export") { l.unlock(); exportJob(m, conn); return; }
        else if (op == "cancel") { l.unlock(); cancelJob(m.i("id", 0)); return; }
        l.unlock(); cv.notify_all();
    }
    int run(const Args& a) {
        filmPath = a.pos[0]; if (a.has("set")) for (auto& o : a.opt) if (o.first == "set") extra.insert(extra.end(), {"--set", o.second});
        if (!openFilm(a, F)) return 1;
        std::string err; R.history = true; autoQ = !a.has("live") || a.str("live") == "auto"; liveH = mclamp((int)a.num("live", 540), 180, 1080); if (!R.init(&err)) { LOG("%s", err.c_str()); return 1; } R.resize((liveH * F.width / F.height) & ~1, liveH & ~1); if (!S.attach(R, F, &err)) { LOG("%s", err.c_str()); return 1; }
        outDir = a.str("out-dir", "out"); camDir = joinPath(F.dir, "cameras"); webFile = a.str("web"); makeDirs(outDir); rb = F.duration; fullSpp = (int)a.num("full-spp", 256); setTime(a.num("t", 0), true); listTracks();
        if (!F.refImage.empty()) { Image im; if (loadImage(joinPath(F.dir, F.refImage), im, &err)) { if (im.w > 1920) im = resize(im, 1920, im.h * 1920 / im.w); encodeJpeg(im.px.data(), im.w, im.h, 88, refJpg); } }
        { Camera c = F.camera((f32)tBase); f32 y, p, r; angles(c.q, &y, &p, &r); fc.p = c.pos; fc.yaw = y; fc.pitch = p; fc.roll = r; fc.fov = c.fovy; fc.focus = c.focus; }
        makeThumbs();
        std::string host = a.str("host", "127.0.0.1"); int port = (int)a.num("port", 8095); bool tail = a.has("tailnet"); if (tail) { host = "0.0.0.0"; allow = {"127.0.0.0/8", "100.64.0.0/10"}; } for (auto& o : a.opt) if (o.first == "allow") allow.push_back(o.second); if (!allow.empty() && !tail) allow.push_back("127.0.0.0/8");
        if (host != "127.0.0.1" && host != "localhost" && allow.empty()) { LOG("要開給別台電腦連，請加 --tailnet（只收 Tailscale 內部位址）或 --allow 192.168.0.0/16 這樣的範圍"); return 2; }
        if (!allow.empty()) net.onAccept = [this](const std::string& ip) { for (auto& c : allow) if (inRange(ip, c)) return true; return false; };
        net.onHttp = [this](const HttpRequest& q, HttpResponse& r) { onHttp(q, r); };
        net.onWsAccept = [](const HttpRequest& q) { std::string o = q.header("origin"), h = q.header("host"); size_t s = o.find("://"); return hostOk(h) && (o.empty() || (s != std::string::npos && o.substr(s + 3) == h)); };
        net.onWsOpen = [this](int c, const HttpRequest&) { { std::lock_guard<std::mutex> l(mu); clients[c] = Client(); clients[c].sent = clients[c].acked = frameNo; rev++; } std::string h = hello(); net.wsSend(c, h.data(), h.size(), true); cv.notify_all(); };
        net.onWsClose = [this](int c) { std::lock_guard<std::mutex> l(mu); clients.erase(c); };
        net.onWsMessage = [this](int c, const u8* d, size_t n, bool) { onMessage(c, std::string((const char*)d, n)); };
        if (!net.listen(host, port, &err)) { LOG("%s", err.c_str()); return 1; }
        LOG("播放器開好了：http://%s:%d/%s", tail || host == "0.0.0.0" ? "（這台機器的位址）" : "127.0.0.1", net.port(), tail ? "　只收 Tailscale 內部與本機的連線" : "　只有這台機器連得到"); LOG("按 Ctrl-C 結束");
        signal(SIGINT, [](int) { gStop = 1; }); signal(SIGTERM, [](int) { gStop = 1; });
        std::string died; std::thread th([&] { try { renderLoop(); } catch (std::exception& e) { died = e.what(); gStop = 1; net.wake(); } });
        while (!gStop) {
            bool run = false; for (auto& j : jobs) run |= j.state == "run"; net.poll(run ? 200 : 1000); pumpJobs();
            std::string fr; int no = 0; std::vector<std::pair<int, std::string>> tx; std::vector<int> to; { std::lock_guard<std::mutex> l(mu); if (frameNew) { fr.swap(frame); no = frameNo; frameNew = false; for (auto& c : clients) if (!c.second.hidden && c.second.sent - c.second.acked < 3) { c.second.sent = no; to.push_back(c.first); } } tx.swap(texts); }
            for (int c : to) net.wsSend(c, fr.data(), fr.size());
            for (auto& t : tx) { if (t.first >= 0) net.wsSend(t.first, t.second.data(), t.second.size(), true); else { std::vector<int> ids; { std::lock_guard<std::mutex> l(mu); for (auto& c : clients) ids.push_back(c.first); } for (int id : ids) net.wsSend(id, t.second.data(), t.second.size(), true); } }
        }
        { std::lock_guard<std::mutex> l(mu); quit = true; } cv.notify_all(); th.join(); for (auto& j : jobs) if (j.pid > 0) { kill(j.pid, SIGTERM); int st; waitpid(j.pid, &st, 0); }
        if (!died.empty()) { LOG("算圖停了：%s", died.c_str()); return 1; }
        LOG("結束"); return 0;
    }
};
}  // namespace

int cmdPlay(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie play 影片.json [--port 8095] [--tailnet | --allow 192.168.0.0/16] [--t 秒] [--live 540] [--out-dir out]"); return 2; }
    auto p = std::make_unique<Player>(); return p->run(a);
}

}  // namespace i2m
