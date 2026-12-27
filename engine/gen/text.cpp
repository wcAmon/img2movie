#include "text.h"

namespace i2m {
namespace {
bool wideCode(u32 c) { return (c >= 0x2E80 && c < 0xA4D0) || (c >= 0xAC00 && c < 0xD7A4) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFE30 && c < 0xFE50) || (c >= 0xFF01 && c < 0xFF61) || (c >= 0x20000 && c < 0x40000); }      // 佔一整個字框的字
// 直排時括號、破折號、逗號要換成直的寫法；沒有直的寫法的（ー、～）轉 90 度
u32 upright(u32 c) { static const u32 T[][2] = {{0xFF08, 0xFE35}, {0xFF09, 0xFE36}, {0x300C, 0xFE41}, {0x300D, 0xFE42}, {0x300E, 0xFE43}, {0x300F, 0xFE44}, {0x300A, 0xFE3D}, {0x300B, 0xFE3E}, {0x3008, 0xFE3F}, {0x3009, 0xFE40}, {0x3010, 0xFE3B}, {0x3011, 0xFE3C}, {0x3014, 0xFE39}, {0x3015, 0xFE3A}, {0xFF0C, 0xFE10}, {0x3001, 0xFE11}, {0x3002, 0xFE12}, {0xFF1A, 0xFE13}, {0xFF1B, 0xFE14}, {0x2014, 0xFE31}, {0x2026, 0xFE19}}; for (auto& t : T) if (t[0] == c) return t[1]; return 0; }
bool lies(u32 c) { return c == 0x30FC || c == 0x301C || c == 0xFF5E || c == 0x2014 || c == 0x2013 || c == 0x2026 || c == 0xFF08 || c == 0xFF09 || (c >= 0x3008 && c <= 0x3011) || c == 0x3014 || c == 0x3015; }
struct Glyph { Rings r; Vec2 lo{1e30f, 1e30f}, hi{-1e30f, -1e30f}; void box() { lo = Vec2(1e30f, 1e30f); hi = Vec2(-1e30f, -1e30f); for (auto& q : r) for (Vec2 v : q) { lo = Vec2(mmin(lo.x, v.x), mmin(lo.y, v.y)); hi = Vec2(mmax(hi.x, v.x), mmax(hi.y, v.y)); } } template <class F> void map(F f) { for (auto& q : r) for (Vec2& v : q) v = f(v); box(); } };
}  // namespace

std::vector<Region> textArea(GenCtx& c, const Json& j, const std::string& w, f32 size) {
    std::vector<Region> out; const std::string want = j.str("font", ""), al = j.str("align", "center"); const bool down = j.boolean("vertical", false); const f32 gap = j.f("gap", 0), arc = j.f("arc", 0) * DEG;
    std::vector<std::vector<u32>> L(1); std::vector<u32> need; bool cjk = false; for (u32 q : codesOf(j["text"].str())) { if (q == '\n') L.push_back({}); if (q < 32) continue; L.back().push_back(q); cjk |= wideCode(q); if (q != ' ' && q != 0x3000) need.push_back(q); }
    if (need.empty()) { c.error(w + ".text", "沒有字"); return out; } if (need.size() > 4000) { c.error(w + ".text", "字太多了（最多 4000 個）"); return out; } if (al != "center" && al != "left" && al != "right" && al != "top" && al != "bottom") c.error(w + ".align", "只有 center、left、right（直排是 top、bottom）"); if (down && arc != 0) c.error(w + ".arc", "直排的字不能彎成弧形");
    std::string err; const FontRef F = pickFont(c.dir, want, need, &err); if (!F) { c.error(w + (want.empty() ? ".text" : ".font"), err); return out; }
    // 有中文：size 是字框的邊長；全是英文、數字：size 是大寫字母的高度。這樣照片上量到多高就寫多高
    const f32 K = size / (cjk ? F->em : F->cap), em = F->em * K, cap = F->cap * K, top = F->top * K, tol = (0.0001f + 0.00035f * size) / K, pitch = j.f("line", (cjk ? 1.25f : 1.7f) * size); const f32 mid = cjk ? top - em * 0.5f : cap * 0.5f; std::vector<Glyph> G;
    for (size_t i = 0; i < L.size(); i++) {
        const f32 at = ((f32)(L.size() - 1) * 0.5f - (f32)i) * pitch; const size_t first = G.size(); f32 pen = 0, lo = 1e30f, hi = -1e30f;
        for (u32 q : L[i]) {
            const u32 up = down ? upright(q) : 0; const bool turn = down && lies(q) && !(up && F->glyph(up)); const u32 g = up && F->glyph(up) ? F->glyph(up) : F->glyph(q); const f32 adv = q == 0x3000 ? em : F->wide(g) * K; Glyph a; if (q != ' ' && q != 0x3000 && !F->outline(g, tol, a.r)) { c.error(w + ".text", "字型檔裡「" + utf8Of(q) + "」的輪廓壞了：" + F->path); return {}; } a.map([&](Vec2 v) { return v * K; }); const bool ink = !a.r.empty(); f32 step = adv;
            if (!down) { a.map([&](Vec2 v) { return v + Vec2(pen, at - mid); }); if (ink) lo = mmin(lo, a.lo.x), hi = mmax(hi, a.hi.x); }
            else if (wideCode(q) || turn || q == 0x3000) { step = wideCode(q) ? F->tall(g) * K : turn ? adv : em; const f32 cy = top - em * 0.5f; if (turn) a.map([&](Vec2 v) { return Vec2(v.y - cy, -(v.x - adv * 0.5f)); }); else a.map([&](Vec2 v) { return Vec2(v.x - adv * 0.5f, v.y - cy); }); a.map([&](Vec2 v) { return v + Vec2(at, -pen - step * 0.5f); }); if (ink) lo = mmin(lo, a.lo.y), hi = mmax(hi, a.hi.y); }
            else { step = q == ' ' ? em * 0.35f : cap + em * 0.16f; const f32 cx = ink ? (a.lo.x + a.hi.x) * 0.5f : 0; a.map([&](Vec2 v) { return v + Vec2(at - cx, -pen - em * 0.08f - cap); }); if (ink) lo = mmin(lo, a.lo.y), hi = mmax(hi, a.hi.y); }
            pen += step + gap; if (ink) G.push_back(std::move(a));
        }
        if (first == G.size()) continue; const f32 by = al == "center" ? (lo + hi) * 0.5f : al == "left" || al == "bottom" ? lo : hi; for (size_t k = first; k < G.size(); k++) G[k].map([&](Vec2 v) { return down ? Vec2(v.x, v.y - by) : Vec2(v.x - by, v.y); });
        if (arc != 0 && !down && hi > lo) { const f32 R = (hi - lo) / arc; for (size_t k = first; k < G.size(); k++) { const f32 cx = (G[k].lo.x + G[k].hi.x) * 0.5f, a = cx / R, s = sinf(a), e = cosf(a); G[k].map([&](Vec2 v) { const f32 x = v.x - cx, r = R + v.y; return Vec2(r * s + x * e, r * e - x * s - R); }); } }      // 排成弧形：每個字自己不變形，只是轉過去
    }
    // 連在一起的字（草寫、gap 是負的）當成一塊做，才不會有兩片面疊在同一個地方
    for (size_t i = 0; i < G.size();) { Rings r = std::move(G[i].r); Vec2 lo = G[i].lo, hi = G[i].hi; size_t e = i + 1; for (; e < G.size() && G[e].lo.x < hi.x && G[e].hi.x > lo.x && G[e].lo.y < hi.y && G[e].hi.y > lo.y; e++) { r.insert(r.end(), G[e].r.begin(), G[e].r.end()); lo = Vec2(mmin(lo.x, G[e].lo.x), mmin(lo.y, G[e].lo.y)); hi = Vec2(mmax(hi.x, G[e].hi.x), mmax(hi.y, G[e].hi.y)); } i = e; for (auto& q : r) for (Vec2& v : q) v.x = -v.x; Region a = region(r); if (!a.empty()) out.push_back(std::move(a)); }
    if (out.empty()) c.error(w + ".text", "這些字在字型裡是空白的：" + F->path); return out;
}

}  // namespace i2m
