// 印刷品：一張圖變成一張薄的紙（海報、價目表、照片、畫布）。這個引擎沒有貼圖，顏色存在頂點上：
// 先照圖鋪很細的格子，再把顏色一樣、或是平順變化的地方收成大三角形，頂點自然排在字和圖案的邊上。
// 一張 0.6×0.9 公尺的海報約一萬個頂點，瀏覽器裡 20–40 KB；比同樣清楚的整齊格子省五十倍。
#include <map>

#include "../core/image.h"
#include "../geo/region.h"
#include "../live/reduce.h"
#include "model.h"

namespace i2m {
namespace {
const Vec3 W(0.6f, 1.0f, 0.45f);                                              // 三個顏色的重要性（螢幕色）：綠的差一點就看得出來

// 圖 → 平面上的三角形：p 是 0–1 的位置（x 往右、y 往下）乘上 size，at 是顏色 × W
struct Sheet { std::vector<Vec3> p; std::vector<f32> at; std::vector<u32> idx; };
Sheet trace(const Image& im, Vec2 size, int nx, int ny, f32 rate) {
    const Image g = im.w == nx && im.h == ny ? im : resize(im, nx, ny); auto col = [&](int x, int y, f32* o) {      // 格子取平均會糊掉一點，補一點銳利回來
        const u8* c = g.at(x, y); for (int k = 0; k < 3; k++) { const f32 v = c[k], s = (f32)g.at(mmax(0, x - 1), y)[k] + g.at(mmin(nx - 1, x + 1), y)[k] + g.at(x, mmax(0, y - 1))[k] + g.at(x, mmin(ny - 1, y + 1))[k]; o[k] = mclamp(v + (v - s * 0.25f) * 0.5f, 0.0f, 255.0f) / 255 * W[k]; } };
    auto at = [&](int i, int n, f32 l) { return i == 0 ? 0.0f : i == n - 1 ? l : ((f32)i + 0.5f) / (f32)n * l; };      // 頂點放在每一格的中間，最外圈拉到紙邊
    // 先分成一塊一塊同時收，塊和塊的交界不動；再接起來收一次，交界就看不出來了
    const int T = 96, tx = mmax(1, (nx - 1 + T / 2) / T), ty = mmax(1, (ny - 1 + T / 2) / T); std::vector<Sheet> part((size_t)(tx * ty)); ReduceOpt o; o.rate = rate * 0.5f;
    parallelFor(part.size(), [&](size_t n) {
        const int a = (int)n % tx, b = (int)n / tx, x0 = (nx - 1) * a / tx, x1 = (nx - 1) * (a + 1) / tx, y0 = (ny - 1) * b / ty, y1 = (ny - 1) * (b + 1) / ty, w = x1 - x0 + 1; Sheet& s = part[n]; std::vector<u32> tag;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { s.p.push_back(Vec3(at(x, nx, size.x), at(y, ny, size.y), 0)); f32 c[3]; col(x, y, c); s.at.insert(s.at.end(), c, c + 3); tag.push_back(x == x0 || x == x1 || y == y0 || y == y1 ? (u32)tag.size() + 1 : 0); }
        for (int y = 0; y < y1 - y0; y++) for (int x = 0; x < w - 1; x++) { const u32 i = (u32)(y * w + x), r = i + 1, d = i + (u32)w, e = d + 1; if ((x + x0 + y + y0) & 1) s.idx.insert(s.idx.end(), {i, r, d, r, e, d}); else s.idx.insert(s.idx.end(), {i, r, e, i, e, d}); }
        const std::vector<f32> was = s.at; std::vector<Vec3> p0 = s.p; reduceMesh(s.p, s.idx, s.at, 3, tag, {}, o); for (size_t v = 0; v < tag.size(); v++) if (tag[v]) for (size_t k = 0; k < 3; k++) { s.p[v] = p0[tag[v] - 1]; s.at[v * 3 + k] = was[(tag[v] - 1) * 3 + k]; }
    }, 1);
    Sheet s; std::map<std::pair<f32, f32>, u32> seam; for (int n = 0; n < tx * ty; n++) { const Sheet& q = part[(size_t)n]; const f32 x0 = at((nx - 1) * (n % tx) / tx, nx, size.x), x1 = at((nx - 1) * (n % tx + 1) / tx, nx, size.x), y0 = at((ny - 1) * (n / tx) / ty, ny, size.y), y1 = at((ny - 1) * (n / tx + 1) / ty, ny, size.y); std::vector<u32> map(q.p.size()); for (size_t v = 0; v < q.p.size(); v++) { const Vec3 p = q.p[v]; const u32 k = (u32)s.p.size(); u32 i = k; if (p.x == x0 || p.x == x1 || p.y == y0 || p.y == y1) i = seam.emplace(std::make_pair(p.x, p.y), k).first->second; map[v] = i; if (i == k) { s.p.push_back(p); s.at.insert(s.at.end(), &q.at[v * 3], &q.at[v * 3] + 3); } } for (u32 v : q.idx) s.idx.push_back(map[v]); }
    // 紙邊：同一側的點只能互相收，四個角不動；收完再擺正到邊上
    o.rate = rate; for (int pass = 0; pass < 12; pass++) {
        std::vector<u32> tag; for (Vec3 p : s.p) { const u32 e = (p.x <= 0 ? 1u : p.x >= size.x ? 2u : 0u) + (p.y <= 0 ? 3u : p.y >= size.y ? 6u : 0u); tag.push_back(e); } reduceMesh(s.p, s.idx, s.at, 3, tag, {}, o);
        for (size_t v = 0; v < tag.size(); v++) { const u32 e = tag[v]; if (e % 3) s.p[v].x = e % 3 == 1 ? 0 : size.x; if (e / 3) s.p[v].y = e / 3 == 1 ? 0 : size.y; s.p[v].z = 0; } if (s.p.size() <= 30000) break; o.rate *= 1.8f; }      // 太花的圖（草地、人群）有上限：寧可糊一點
    return s;
}
void genPicture(GenCtx& c, const Json& def, Model& M, const std::string& where) {
    Image im; std::string err; const std::string file = def.str("image", ""); if (file.empty()) { c.error(where + ".image", "要寫圖檔，例如 \"海報.jpg\"（從影片資料夾算起；JPG、PNG）"); return; } if (!loadImage(joinPath(c.dir, file), im, &err)) { c.error(where + ".image", err); return; }
    if (def.has("crop")) { const Json& k4 = def["crop"]; Vec4 q(k4[0].f(0), k4[1].f(0), k4[2].f(1), k4[3].f(1)); if (q.x <= 1 && q.y <= 1 && q.z <= 1 && q.w <= 1) q = Vec4(q.x * im.w, q.y * im.h, q.z * im.w, q.w * im.h); const int x0 = mclamp((int)lroundf(q.x), 0, im.w), y0 = mclamp((int)lroundf(q.y), 0, im.h), x1 = mclamp((int)lroundf(q.z), 0, im.w), y1 = mclamp((int)lroundf(q.w), 0, im.h); if (x1 - x0 < 2 || y1 - y0 < 2) { c.error(where + ".crop", strf("要 [左, 上, 右, 下]：0–1 的比例，或像素（這張圖 %d×%d）", im.w, im.h)); return; } Image k(x1 - x0, y1 - y0); for (int y = 0; y < k.h; y++) memcpy(k.at(0, y), im.at(x0, y0 + y), (size_t)k.w * 3); im = std::move(k); }
    const f32 ratio = (f32)im.h / im.w; Vec2 size(0.6f, 0.6f * ratio); if (def["size"].isNum()) size = Vec2(def.f("size", 0.6f), def.f("size", 0.6f) * ratio); else if (def.has("size")) size = def.vec2("size", size); if (!(size.x > 0.001f && size.y > 0.001f && size.x < 1000 && size.y < 1000)) { c.error(where + ".size", "要 [寬, 高]（公尺），或只寫寬、高照圖的比例"); return; }
    if (const f32 q = size.y / size.x / ratio; q > 1.04f || q < 0.96f) c.note(where + ".size", strf("%g×%g 公尺和圖的比例（%d×%d）不一樣，圖會變%s；要不變形就只寫寬 \"size\": %g，或用 crop 切掉多的", size.x, size.y, im.w, im.h, q > 1 ? "長" : "扁", size.x));
    // 每格多大：站在一公尺外，1080 高的畫面一點約 1.1 公釐，所以 0.8 公釐就夠；也不必比圖本身的點還細
    const f32 big = mmax(size.x, size.y); const int px = mmax(im.w, im.h), most = mmin(px, 2400), n = mclamp(def.i("detail", mmin(most, mclamp((int)(big / 0.0008f), 64, 1200))), 8, mmax(8, most)), nx = mmax(2, (int)lroundf(n * size.x / big)), ny = mmax(2, (int)lroundf(n * size.y / big));
    const f32 cell = big / n, rate = cell * cell * 0.04f, thick = c.num(def, "thick", 0.003f, 0.0005f, 1, where), curl = c.num(def, "curl", 0, 0, 1, where); const Sheet s = trace(im, size, nx, ny, rate);
    const u32 slot = c.slot(M, def.str("material", "paper"), where), ax = slot | (M.mats[slot].kind == K_WOOD ? 0 : fineAux(rate * 0.3f)); const Vec3 back = def.color("color", Vec3(0.93f, 0.92f, 0.89f)); auto P = [&](Vec3 q, f32 z) { return Vec3(size.x * 0.5f - q.x, size.y * 0.5f - q.y, z); };      // 看的人在 −Z 那一側，他的右邊是 −X
    auto C = [&](size_t v) { u32 o = 0; for (size_t k = 0; k < 3; k++) o |= (u32)(msat(s.at[v * 3 + k] / W[(int)k]) * 255 + 0.5f) << (8 * k); return o; }; Mesh m; for (size_t v = 0; v < s.p.size(); v++) m.vert(P(s.p[v], -thick), Vec3(0, 0, -1), Vec2(), C(v), ax); m.idx = s.idx; for (size_t t = 0; t < m.idx.size(); t += 3) { const Vec3 a = m.p[m.idx[t]]; if (cross(m.p[m.idx[t + 1]] - a, m.p[m.idx[t + 2]] - a).z > 0) std::swap(m.idx[t + 1], m.idx[t + 2]); }
    // 四邊和背面：邊上的顏色跟著圖走，薄薄一條才不會看起來像保麗龍板；背面也帶記號，翹起來的紙減面以後背面才不會穿到前面
    std::vector<u32> rim[4]; for (u32 v = 0; v < s.p.size(); v++) { const Vec3 q = s.p[v]; if (q.y <= 0) rim[0].push_back(v); if (q.x >= size.x) rim[1].push_back(v); if (q.y >= size.y) rim[2].push_back(v); if (q.x <= 0) rim[3].push_back(v); } std::vector<Vec2> ring; const Vec3 N[4] = {{0, 1, 0}, {-1, 0, 0}, {0, -1, 0}, {1, 0, 0}};
    for (int e = 0; e < 4; e++) { auto& r = rim[e]; std::sort(r.begin(), r.end(), [&](u32 a, u32 b) { const f32 u = e & 1 ? s.p[a].y : s.p[a].x, v = e & 1 ? s.p[b].y : s.p[b].x; return e < 2 ? u < v : u > v; }); u32 l0 = 0, l1 = 0; for (size_t i = 0; i < r.size(); i++) { const u32 a = m.vert(m.p[r[i]], N[e], Vec2(), m.c[r[i]], ax), b = m.vert(P(s.p[r[i]], 0), N[e], Vec2(), m.c[r[i]], ax); if (i) { m.tri(l0, a, l1); m.tri(a, b, l1); } l0 = a; l1 = b; if (i + 1 < r.size()) ring.push_back(Vec2(m.p[r[i]].x, m.p[r[i]].y)); } }
    { const Region r = region({ring}); const u32 b = (u32)m.p.size(), bc = packRgba(back); for (Vec2 q : r.p) m.vert(Vec3(q.x, q.y, 0), Vec3(0, 0, 1), Vec2(), bc, ax); for (u32 v : r.tri) m.idx.push_back(b + v); }
    if (curl > 0) {                                                           // 紙角離牆 curl 公尺：從一條斜線開始，像捲在一根大管子上那樣往外翹；下面兩個角翹得多，其中一個剛好是 curl
        const f32 L = mmin(size.x, size.y) * 0.42f; f32 h[4]; const u32 seed = (u32)def.i("seed", 1); for (int k = 0; k < 4; k++) h[k] = mmin(curl, L * 0.8f) * (k < 2 ? 0.2f + 0.25f * hashf(seed * 31 + (u32)k) : k == 2 + (int)(seed & 1) ? 1.0f : 0.5f + 0.4f * hashf(seed * 31)); auto far = [&](Vec3 p, int k) { return L - (size.x * 0.5f - p.x * (k & 1 ? -1 : 1) + size.y * 0.5f - p.y * (k & 2 ? -1 : 1)) * 0.70711f; };
        std::vector<f32> lim(m.verts(), 1e3f), none; std::vector<u8> no; const f32 fine = mmax(0.004f, sqrtf(8 * L * L / (2 * curl) * 0.0004f)); auto aim = [&](u32 from) { for (u32 v = from; v < m.verts(); v++) { lim[v] = 1e3f; for (int k = 0; k < 4; k++) if (far(m.p[v], k) > -0.02f) lim[v] = fine; } }; aim(0); splitLong(m, lim, none, no, 200000, aim);
        for (size_t v = 0; v < m.verts(); v++) for (int k = 0; k < 4; k++) { const f32 u = far(m.p[v], k), r = L * L / (2 * h[k]); if (u <= 0) continue; const Vec3 d((k & 1 ? -1 : 1) * 0.70711f, (k & 2 ? -1 : 1) * 0.70711f, 0); const f32 a = u / r, z = m.p[v].z, y = r + z; const Vec3 n = m.n[v]; m.p[v] += d * (y * sinf(a) - u) - Vec3(0, 0, r - y * cosf(a) + z); const f32 nd = dot(n, d); m.n[v] = n + d * (nd * (cosf(a) - 1) + n.z * sinf(a)) + Vec3(0, 0, n.z * (cosf(a) - 1) - nd * sinf(a)); } }
    M.mesh = std::move(m);
    if (def.has("frame")) {                                                   // 四根木條斜接在角上，往裡壓住圖的邊
        const Json& f = def["frame"]; const bool bare = f.isNum(); const f32 w = bare ? f.f(0.03f) : f.f("width", 0.03f), d = bare ? mmax(0.02f, thick + 0.008f) : f.f("depth", mmax(0.02f, thick + 0.008f)), lip = mmin(0.003f, w * 0.2f), X = size.x * 0.5f, Y = size.y * 0.5f; if (!(w > 0.001f && w < 10 && d > 0.001f && d < 10)) { c.error(where + ".frame", "寫外框的寬度（公尺），或 { \"width\": 0.03, \"depth\": 0.02, \"material\": \"wood\", \"color\": \"#…\" }"); return; }
        Json q = Json::obj(); q.set("make", "shape"); q.set("material", bare ? Json("wood") : Json(f.str("material", "wood"))); if (!bare && f.has("color")) { f.color("color", Vec3(1)); q.set("color", f["color"]); } std::string parts; for (int e = 0; e < 4; e++) { const f32 l = e < 2 ? X : Y; parts += strf("%s{\"extrude\":[[%g,%g],[%g,%g],[%g,%g],[%g,%g]],\"depth\":%g,\"round\":%g,\"at\":[%g,%g,%g],\"turn\":[0,0,%d]}", e ? "," : "", lip - l, -lip, l - lip, -lip, l + w, w, -l - w, w, d, mmin(0.003f, mmin(w, d) * 0.12f), e == 2 ? -X : e == 3 ? X : 0.0f, e == 0 ? Y : e == 1 ? -Y : 0.0f, -d * 0.5f, e == 0 ? 0 : e == 1 ? 180 : e == 2 ? 90 : -90); }
        q.set("parts", Json::parse("[" + parts + "]")); Model F; if (!generate(c, q, F, where + ".frame")) return; std::vector<u32> map; for (auto& n : F.matNames) map.push_back(c.slot(M, n, where + ".frame")); for (u32& x : F.mesh.aux) x = (x & ~255u) | map[x & 255]; M.mesh.append(F.mesh);
    }
}
GenReg r("picture", genPicture, "一張印刷品：海報、價目表、相片。image 圖檔（JPG、PNG）、size [寬,高] 或只寫寬；可寫 crop [左,上,右,下]（0–1 或像素）、material（paper、canvas、paint…）、thick 厚、curl 紙角離牆多遠、detail 長邊分幾格、frame 外框（寬度，或 { width, depth, material, color }）、color 背面。背面在 at，圖朝 −Z");
}  // namespace
}  // namespace i2m
