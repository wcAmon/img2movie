// render：把影片（或其中一段）算成 mp4。
// 每一格先存成 PNG，檔名的資料夾由「場景＋那個鏡頭＋畫質＋引擎版本」的雜湊決定：
//   中斷了再跑一次會從斷掉的地方接著算；只改了一個鏡頭，就只有那個鏡頭要重算。全部算好才交給 ffmpeg 壓成影片。
#include <errno.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <thread>

#include "cli.h"
#include "enginehash.inc"
extern char** environ;

namespace i2m {

int runProgram(const std::vector<std::string>& argv) {                        // 不經過 shell：檔名有空白或引號也沒關係
    std::vector<char*> v; for (auto& s : argv) v.push_back((char*)s.c_str()); v.push_back(nullptr); pid_t p;
    if (posix_spawnp(&p, v[0], nullptr, nullptr, v.data(), environ) != 0) return -1;
    int st; while (waitpid(p, &st, 0) < 0) if (errno != EINTR) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

int cmdRender(const Args& a) {
    if (a.pos.empty()) { LOG("用法：img2movie render 影片.json [--out out/片名.mp4] [--from 秒 --to 秒] [--size 1920x1080] [--fps 24] [--spp 64] [--slices 4] [--shots 鏡頭檔.json] [--crf 16] [--audio 聲音.wav] [--progress]"); return 2; }
    bool prog = a.has("progress"); auto tell = [&](const std::string& s) { if (prog) { printf("%s\n", s.c_str()); fflush(stdout); } };
    f64 T0 = nowSec(); Film F; tell("{\"stage\":\"load\"}"); if (!openFilm(a, F)) return 1;
    RenderJob j; auto sz = nums(a.str("size", strf("%d %d", F.width, F.height))); j.w = (int)sz[0] & ~1; j.h = sz.size() > 1 ? (int)sz[1] & ~1 : (j.w * F.height / F.width) & ~1;
    j.spp = mmax(1, (int)a.num("spp", (f32)F.spp)); j.slices = mclamp((int)a.num("slices", (f32)F.slices), 1, j.spp); j.shutter = a.num("shutter", F.shutter); j.batch = (int)a.num("batch", j.w * j.h > 1500000 ? 2 : 4);
    f32 fps = a.num("fps", F.fps); if (fps <= 0 || j.w < 16 || j.h < 16) { LOG("尺寸或格率不對"); return 2; }
    f32 from = mclamp(a.num("from", 0), 0.0f, F.duration), to = mclamp(a.num("to", F.duration), 0.0f, F.duration); int f0 = (int)ceilf(from * fps - 1e-3f), f1 = (int)ceilf(to * fps - 1e-3f), N = f1 - f0;
    if (N <= 0) { LOG("這一段沒有任何一格（%.2f–%.2f 秒）", from, to); return 2; }
    std::string base = a.pos[0].substr(a.pos[0].rfind('/') + 1); { size_t d = F.dir.rfind('/'); if (base == "film.json") base = d == std::string::npos ? F.dir : F.dir.substr(d + 1); else base = base.substr(0, base.rfind('.')); }
    std::string out = a.str("out", "out/" + base + ".mp4"), frames = joinPath(F.world.cacheDir, "frames"); makeDirs(dirOf(out));
    // 每一格屬於哪個鏡頭，鏡頭的內容決定資料夾
    std::string scene; for (size_t i = 0; i < F.doc.k.size(); i++) { const std::string& k = F.doc.k[i]; if (k != "shots" && k != "title" && k != "reference" && k != "note" && k != "sound" && k != "size") scene += k + F.doc.a[i].dump(); }
    std::string q = strf("|%dx%d %d %d %g %g|%08x", j.w, j.h, j.spp, j.slices, j.shutter, fps, ENGINE_HASH); std::vector<std::string> dirs;
    for (auto& s : F.shots) { std::string d; for (auto& k : s.keys) d += strf("%g;%s;%s;%s;%g;%g;%g;%g/", k.t, k.at.dump().c_str(), k.look.dump().c_str(), k.focus.dump().c_str(), k.fov, k.lens, k.roll, k.exposure); d += strf("%g %g %g %g", s.from, s.to, s.shake, s.ease); std::string h = scene + q + d; dirs.push_back(strf("%s/%08x%08x", frames.c_str(), hashStr(h), hashStr("f" + h))); }
    auto fileOf = [&](int f) { return strf("%s/%05d.png", dirs[(size_t)F.shotAt(f / fps)].c_str(), f); };
    std::vector<int> todo; for (int f = f0; f < f1; f++) if (!fileExists(fileOf(f)) || a.has("fresh")) todo.push_back(f);
    LOG("%s：%d 格（%.2f–%.2f 秒、每秒 %g 格）、%d×%d、每格 %d 次取樣；已經有 %d 格，要算 %zu 格", F.title.c_str(), N, f0 / fps, f1 / fps, fps, j.w, j.h, j.spp, N - (int)todo.size(), todo.size());
    if (!todo.empty()) {
        for (auto& d : dirs) makeDirs(d);
        Renderer R; std::string err; if (!R.init(&err)) { LOG("%s", err.c_str()); return 1; }
        Stage S; if (!S.attach(R, F, &err)) { LOG("%s", err.c_str()); return 1; }
        // 壓 PNG 放在另一條執行緒：顯示卡算下一格的時候同時存上一格
        Image im, hold; std::thread w; std::atomic<bool> ok{true}; f64 t0 = nowSec(), lastLog = t0; auto join = [&] { if (w.joinable()) w.join(); };
        for (size_t i = 0; i < todo.size() && ok; i++) {
            int f = todo[i]; renderFrame(S, f / fps, j, im); join(); if (!ok) break;
            std::swap(im, hold); w = std::thread([&ok, &hold, file = fileOf(f)] { if (!writePng(file, hold)) { LOG("寫不了 %s", file.c_str()); ok = false; } });
            f64 n = nowSec(), per = (n - t0) / (f64)(i + 1), eta = per * (f64)(todo.size() - i - 1);
            tell(strf("{\"stage\":\"frames\",\"done\":%d,\"total\":%d,\"perFrame\":%.2f,\"eta\":%.0f}", N - (int)(todo.size() - i - 1), N, per, eta));
            if (n - lastLog > 20 || i + 1 == todo.size()) { lastLog = n; LOG("  %d／%d 格（每格 %.2f 秒，還要大約 %.1f 分鐘）", N - (int)(todo.size() - i - 1), N, per, eta / 60); }
        }
        join(); if (!ok) return 1;
    }
    // 排成連號（符號連結）交給 ffmpeg
    tell("{\"stage\":\"encode\"}");
    std::string seq = strf("%s/seq-%d", frames.c_str(), (int)getpid()); makeDirs(seq); std::vector<std::string> links;
    for (int f = f0; f < f1; f++) { char abs[4096]; std::string l = strf("%s/%05d.png", seq.c_str(), f - f0); if (!realpath(fileOf(f).c_str(), abs) || symlink(abs, l.c_str()) != 0) { LOG("缺了第 %d 格", f); for (auto& x : links) unlink(x.c_str()); rmdir(seq.c_str()); return 1; } links.push_back(l); }
    std::string audio = a.str("audio"), tmp = out + ".part.mp4";
    std::vector<std::string> c{"ffmpeg", "-v", "error", "-nostdin", "-y", "-framerate", strf("%g", fps), "-i", seq + "/%05d.png"};
    if (!audio.empty()) { c.insert(c.end(), {"-ss", strf("%g", f0 / fps), "-t", strf("%g", N / fps), "-i", audio}); }
    c.insert(c.end(), {"-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p", "-c:v", "libx264", "-preset", "slow", "-crf", strf("%g", a.num("crf", 16)), "-x264-params", "colorprim=bt709:transfer=bt709:colormatrix=bt709", "-color_range", "tv", "-threads", "8"});
    if (!audio.empty()) c.insert(c.end(), {"-c:a", "aac", "-b:a", "192k", "-shortest"});
    c.insert(c.end(), {"-movflags", "+faststart", tmp}); int rc = runProgram(c);
    for (auto& x : links) unlink(x.c_str());
    rmdir(seq.c_str());
    if (rc != 0) { LOG(rc < 0 ? "執行不了 ffmpeg（影格都留著，裝好再跑一次就會接著做）" : "ffmpeg 失敗"); unlink(tmp.c_str()); return 1; }
    if (rename(tmp.c_str(), out.c_str()) != 0) { LOG("寫不了 %s", out.c_str()); return 1; }
    struct stat st; stat(out.c_str(), &st); LOG("→ %s（%.1f MB、%.2f 秒長），花了 %.1f 分鐘", out.c_str(), st.st_size / 1e6, N / fps, (nowSec() - T0) / 60);
    { const char* g = getenv("I2M_FRAMES_GB"); size_t n = trimCache(frames, {}, (u64)((g ? atof(g) : 12.0) * 1e9), 6 * 3600); if (n) LOG("清掉 %zu 組很久沒用的影格", n); }
    tell("{\"stage\":\"done\"}");
    return 0;
}

}  // namespace i2m
