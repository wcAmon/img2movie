// 瀏覽器（WASM）的入口。記憶體由這裡配，網頁把資料寫進來、把指標讀出去
#ifdef __wasm__
#include <stdlib.h>

#include "live.h"
#define EX(n) extern "C" __attribute__((export_name(#n), used))
using namespace i2m;

namespace i2m { void parallelFor(size_t n, const std::function<void(size_t)>& f, size_t) { for (size_t i = 0; i < n; i++) f(i); } }      // 瀏覽器版只有一條執行緒

static LiveScene S; static LiveCull K[2]; static LiveView V; static f32 W[LIVE_WIND * LIVE_WIND * 2]; static std::vector<LiveItemRec> R;
template <class T> static void take(std::vector<T>& v, const void* p, u32 n) { v.assign((const T*)p, (const T*)p + n / sizeof(T)); }
EX(alloc) void* a_(u32 n) { return malloc(n); }
EX(release) void r_(void* p) { free(p); }
EX(load) void l_(u32 what, const void* p, u32 n) { if (what == 0) take(S.cl, p, n); else if (what == 1) take(S.models, p, n); else if (what == 2) take(S.items, p, n); else if (what == 3) take(S.groups, p, n); }
EX(item_recs) const void* ir_() { R = S.itemRecs(); return R.data(); }
EX(view) void* v_() { return &V; }
EX(depth) void z_(u32 k, const u8* p, u32 w, u32 h, f32 zn, f32 zf) { K[k].depth(p, w, h, zn, zf); }
EX(cull) u32 c_(u32 k) { K[k].run(S, V); return (u32)K[k].draws.size(); }
EX(draws) const void* d_(u32 k) { return K[k].draws.data(); }
EX(insts) const void* i_(u32 k) { return K[k].inst.data(); }
EX(ninst) u32 n_(u32 k) { return (u32)K[k].inst.size(); }
EX(tris) f64 t_(u32 k) { return K[k].tris; }
EX(seen) u32 s_(u32 k) { return K[k].seen; }
EX(wind) const f32* w_(f32 dx, f32 dz, f32 st, f32 gu, f32 sp, f32 lx, f32 lz, f32 step, f32 t) { liveWind(Vec3(dx, 0, dz), st, gu, sp, Vec2(lx, lz), step, t, W); return W; }
#endif
