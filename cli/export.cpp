// export：把做好的場景送出去。
//   export scene：一個場景一個檔（.i2m），拿去自己架的網站或 Nomen Land 的房間上傳
//   export site： 一個可以搬到任何主機的完整網站（伺服器、網頁、資料庫、說明）
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <map>

#include "../engine/live/parcel.h"
#include "cli.h"

namespace i2m {
namespace {

constexpr int COVER_W = 1200, COVER_H = 675;                                  // 封面的大小：分享預覽和首頁的卡片都用這一張

std::string folderName(const std::string& film) { char* r = realpath(dirOf(film).c_str(), nullptr); const std::string d = r ? r : dirOf(film); free(r); const size_t k = d.rfind('/'); return k == std::string::npos ? d : d.substr(k + 1); }
f64 changedAt(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0 ? (f64)st.st_mtime : 0; }
Image crop(const Image& im) {                                                 // 從中間裁成封面的比例，再縮成封面的大小
    const f64 want = (f64)COVER_W / COVER_H; const int w = mmin(im.w, (int)(im.h * want)), h = mmin(im.h, (int)(im.w / want)); Image o(w, h); const int x = (im.w - w) / 2, y = (im.h - h) / 2; for (int r = 0; r < h; r++) memcpy(o.at(0, r), im.at(x, y + r), (size_t)w * 3); return resize(o, COVER_W, COVER_H);
}
// 封面：影片裡和參考圖對應的那一刻，用和出片一樣的算法算一張（要能算圖的顯示卡，和 pack 一樣）
bool drawCover(const std::string& film, f32 t, int spp, Image& im, std::string* err) {
    Film F; F.world.simFrom = mmax(0.0f, t - 1.5f); F.world.simTo = t + 0.1f;      // 布料只模擬那一刻附近：一張封面不值得等整段
    if (!F.load(film)) { *err = F.ctx.errors.empty() ? "影片讀不進來" : F.ctx.errors[0]; return false; } Renderer R; if (!R.init(err)) return false; Stage S; if (!S.attach(R, F, err)) return false;
    RenderJob j; j.w = COVER_W; j.h = COVER_H & ~1; j.spp = spp; renderFrame(S, t, j, im); int lo = 255, hi = 0; for (size_t i = 0; i < im.px.size(); i += 97) { lo = mmin(lo, (int)im.px[i]); hi = mmax(hi, (int)im.px[i]); } if (hi - lo < 8) { *err = "算出來是空白的（這台電腦的顯示卡算不了）"; return false; } return true;
}
std::string sizeText(f64 n) { return n < 1e6 ? strf("%.0f KB", n / 1e3) : strf("%.1f MB", n / 1e6); }

}  // namespace

// 影片旁邊的 walk/（pack 的結果）→ 一個 .i2m
bool makeScene(const std::string& film, const Args& a, const std::string& out, Parcel& p, std::string* err) {
    const std::string dir = a.str("dir", joinPath(dirOf(film), "walk")), at = joinPath(dir, "data/scene.json"); if (!fileExists(film)) { *err = "找不到影片：" + film; return false; } if (!readFile(at, p.list)) { *err = "還沒打包過。先執行：img2movie pack " + film; return false; }
    if (changedAt(film) > changedAt(at) + 1) LOG("提醒：%s 的檔案時間比打包的結果新。內容有改過的話，先重新執行 img2movie pack", film.c_str());
    std::string e; const Json L = Json::parse(p.list, &e); if (!e.empty()) { *err = "目錄壞了：" + e; return false; } while (!p.list.empty() && strchr(" \n\r\t", p.list.back())) p.list.pop_back();
    p.id = a.str("id", makeId(folderName(film))); if (!goodId(p.id)) { *err = "--id 只能用小寫英文、數字和減號，最多 40 個字"; return false; } p.title = a.str("title", L.str("title", "")); if (p.title.empty()) p.title = p.id; p.about = a.str("about"); std::map<std::string, u32> have; for (auto& q : L["pieces"].a) if (have.emplace(q[3].str(), (u32)q[4].num()).second) p.pieces.push_back({q[3].str(), (u32)q[4].num()});
    std::string cover; if (!a.has("no-cover")) {
        Image im; const std::string pic = a.str("cover"); bool ok; std::string why; if (!pic.empty()) { if (!loadImage(pic, im, &why)) { *err = "封面：" + why; return false; } ok = true; } else { LOG("算封面（第 %.1f 秒；不要的話加 --no-cover，或用 --cover 圖片）", L.f("still", 0)); ok = drawCover(film, L.f("still", 0), (int)a.num("spp", 96), im, &why); }
        if (ok) { im = crop(im); std::vector<u8> o; encodeJpeg(im.px.data(), im.w, im.h, 84, o); cover.assign((const char*)o.data(), o.size()); p.cover = pieceName(cover); if (have.emplace(p.cover, (u32)cover.size()).second) p.pieces.push_back({p.cover, (u32)cover.size()}); } else LOG("沒有封面：%s。放上網站之後，用管理者登入、打開這個場景，按「設成封面」就會用當時的畫面", why.c_str());
    }
    return writeParcel(out, p, [&](const std::string& h, std::string& d) { if (h == p.cover) { d = cover; return true; } return readFile(joinPath(dir, "data/p/" + h + ".bin"), d); }, err);
}

static int exportScene(const Args& a) {
    if (a.pos.empty() || a.has("help")) { LOG("用法：img2movie export scene 影片.json [--out 檔.i2m] [--about 說明] [--title 名稱] [--id 代號] [--cover 圖片 | --no-cover]\n把打包好的場景（先執行 pack）裝成一個檔，拿去自己架的網站或 Nomen Land 的房間上傳。\n  --id     出現在網址裡：小寫英文、數字、減號（預設用影片資料夾的名字）；同一個代號再上傳一次就是更新\n  --cover  封面圖片（會裁成 16:9）。沒寫就算一張：影片裡和參考圖對應的那一刻"); return a.has("help") ? 0 : 2; }
    Parcel p; std::string err, out = a.str("out"); if (out.empty()) out = "out/" + a.str("id", makeId(folderName(a.pos[0]))) + ".i2m"; if (!makeScene(a.pos[0], a, out, p, &err)) { LOG("✗ %s", err.c_str()); return 1; } LOG("→ %s（%s：%s，%zu 包%s）", out.c_str(), p.title.c_str(), sizeText((f64)p.bytes()).c_str(), p.pieces.size(), p.cover.empty() ? "，沒有封面" : ""); return 0;
}

int cmdExport(const Args& a) {
    const std::string what = a.pos.empty() ? "" : a.pos[0]; Args b = a; if (!b.pos.empty()) b.pos.erase(b.pos.begin());
    if (what == "scene") return exportScene(b);
    if (what == "site") return exportSite(b);
    if (what == "nomen") return exportNomen(b);
    if (what == "webfiles") return exportWebFiles(b);                         // 建置伺服器時用的：把網頁和引擎變成 C++ 的清單
    LOG("用法：\n  img2movie export scene 影片.json      一個場景裝成一個檔（.i2m），拿去上傳\n  img2movie export site [影片.json …] --out 資料夾      可以自己架的完整網站\n  img2movie export nomen [影片.json …] --out 資料夾     Nomen Land 房間的套件（場景在大廳上傳）\n每一個後面加 --help 看細節"); return 2;
}

}  // namespace i2m
