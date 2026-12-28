#include "gl.h"
#include "page.h"

namespace i2m {
int gCalls = 0; u32 gMatBlocks = 1;
namespace {
struct Now { u32 prog = 0, vao = 0, fbo = ~0u, arr = 0, active = ~0u, unit[32] = {}, st = 0, src = 0, dst = 0; int vw = -1, vh = -1; } N; bool gFloat = true, gFirst = false, gSplit = false;
struct FmtRow { u32 in, fmt, type; };
FmtRow row(Fmt f) {
    static const FmtRow T[] = {{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}, {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV}, {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT}, {GL_RGB9_E5, GL_RGB, GL_UNSIGNED_INT_5_9_9_9_REV}, {GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT}, {GL_RG16F, GL_RG, GL_HALF_FLOAT}, {GL_R16F, GL_RED, GL_HALF_FLOAT}, {GL_R8, GL_RED, GL_UNSIGNED_BYTE}, {GL_RGBA32F, GL_RGBA, GL_FLOAT}, {GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT}, {GL_RGBA16I, GL_RGBA_INTEGER, GL_SHORT}, {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT}};
    return T[f == F_R11F && !gFloat ? F_RGBA16F : f];
}
u32 texel(Fmt f, u32 type) { switch (f) { case F_RGBA16F: return type == GL_FLOAT ? 16 : 8; case F_RG16F: return type == GL_FLOAT ? 8 : 4; case F_RGBA32F: case F_RGBA32UI: return 16; case F_RGBA16I: return 8; case F_R16F: return type == GL_FLOAT ? 4 : 2; case F_R8: return 1; default: return 4; } }
void unit(u32 u) { if (N.active != u) { N.active = u; gl_activeTexture(GL_TEXTURE0 + u); } }
void hold(const Tex& t) { unit(UNIT_SPARE); if (N.unit[UNIT_SPARE] != t.id) { N.unit[UNIT_SPARE] = t.id; gl_bindTexture(t.target, t.id); } }      // 搬資料時接在備用的那一格，不動別人的
}  // namespace

void lead(u32* t, size_t n) { if (gFirst) for (size_t i = 0; i + 2 < n; i += 3) { const u32 c = t[i + 2]; t[i + 2] = t[i + 1]; t[i + 1] = t[i]; t[i] = c; } }
void glStart(bool floatTargets, bool firstVertex, bool apple) { gFloat = floatTargets; gFirst = firstVertex; gSplit = apple; gl_pixelStorei(GL_UNPACK_ALIGNMENT, 1); gl_depthFunc(GL_LESS); gl_disable(GL_DITHER); gl_polygonOffset(1.5f, 2); N.st = ST_WRITE | ST_COLOR; N.src = GL_ONE; N.dst = GL_ZERO; }

// ── 貼圖 ──
Tex tex(int w, int h, Fmt f, TexOpt o) {
    Tex t; t.id = gl_createTexture(); t.w = w; t.h = h; t.d = o.d ? o.d : o.layers; t.fmt = f; t.target = o.d ? GL_TEXTURE_3D : o.layers ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D; hold(t); const u32 in = row(f).in, g = t.target;
    if (t.d) gl_texStorage3D(g, o.mips, in, w, h, t.d); else gl_texStorage2D(g, o.mips, in, mmax(w, 1), mmax(h, 1));
    gl_texParameteri(g, GL_TEXTURE_MAG_FILTER, o.linear ? GL_LINEAR : GL_NEAREST); gl_texParameteri(g, GL_TEXTURE_MIN_FILTER, o.mips > 1 ? GL_LINEAR_MIPMAP_LINEAR : o.linear ? GL_LINEAR : GL_NEAREST);
    for (u32 k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) gl_texParameteri(g, k, o.repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE); return t;
}
void fill(const Tex& t, const void* p, u32 type) { const FmtRow r = row(t.fmt); hold(t); if (!type) type = r.type; if (t.d) gl_texSubImage3D(t.target, 0, 0, 0, 0, t.w, t.h, t.d, r.fmt, type, p); else if (t.w && t.h) gl_texSubImage2D(t.target, 0, 0, 0, t.w, t.h, r.fmt, type, p); }
void rows(const Tex& t, const void* p, size_t n, u32 type) {
    const FmtRow r = row(t.fmt); if (!type) type = r.type; const int all = (int)(n / (size_t)t.w), rest = (int)(n - (size_t)all * (size_t)t.w); hold(t); if (all) gl_texSubImage2D(t.target, 0, 0, 0, t.w, all, r.fmt, type, p);
    if (rest) gl_texSubImage2D(t.target, 0, 0, all, rest, 1, r.fmt, type, (const u8*)p + (size_t)all * (size_t)t.w * texel(t.fmt, type));
}
void mips(const Tex& t) { hold(t); gl_generateMipmap(t.target); }
Tex list(const void* p, size_t n, Fmt f, int width) { const Tex t = tex(width, mmax(1, (int)((n + (size_t)width - 1) / (size_t)width)), f); if (n) rows(t, p, n); return t; }
void drop(Tex& t) { if (!t.id) return; for (u32& u : N.unit) if (u == t.id) u = 0; gl_deleteTexture(t.id); t = Tex(); }

// ── 畫布 ──
static Fbo done(u32 id, const Tex& s, int n, u64 kind) {                    // kind：由哪幾種格式組成的。同一種組合問一次就好：每問一次都要等顯示卡那邊回話，開場要做三百多張
    static std::vector<u64> known; gl_drawBuffers(n); if (std::find(known.begin(), known.end(), kind) == known.end()) { if (gl_checkFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fail("畫布不完整"); known.push_back(kind); } return {id, s.w, s.h};
}
static u32 fresh() { const u32 f = gl_createFramebuffer(); gl_bindFramebuffer(GL_FRAMEBUFFER, f); N.fbo = f; return f; }
Fbo fbo(std::initializer_list<const Tex*> cs, const Tex* dep) { const u32 f = fresh(); u32 i = 0; u64 kind = dep ? 1 + (u64)dep->fmt : 0; for (const Tex* c : cs) { gl_framebufferTexture2D(GL_COLOR_ATTACHMENT0 + i++, c->id); kind = kind << 6 | (1 + (u64)c->fmt); } if (dep) gl_framebufferTexture2D(GL_DEPTH_ATTACHMENT, dep->id); return done(f, cs.size() ? **cs.begin() : *dep, (int)i, kind); }
Fbo layerOf(const Tex& t, int k, bool deep) { const u32 f = fresh(); gl_framebufferTextureLayer(deep ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0, t.id, 0, k); return done(f, t, deep ? 0 : 1, (u64)t.fmt << 1 | 1ull << 40 | (deep ? 1 : 0)); }
void drop(Fbo& f) { if (!f.id) return; if (N.fbo == f.id) N.fbo = 0; gl_deleteFramebuffer(f.id); f = Fbo(); }
static void view(int w, int h) { if (w != N.vw || h != N.vh) gl_viewport(0, 0, N.vw = w, N.vh = h); }
void to(const Fbo& f) { if (N.fbo != f.id) gl_bindFramebuffer(GL_FRAMEBUFFER, N.fbo = f.id); view(f.w, f.h); }
void toScreen(int w, int h) { if (N.fbo) gl_bindFramebuffer(GL_FRAMEBUFFER, N.fbo = 0); view(w, h); }
void over(const Fbo& f) { to(f); state(ST_COLOR); gl_clear(GL_COLOR_BUFFER_BIT); }
void split() { if (gSplit) gl_flush(); }
void copy(const Fbo& a, const Fbo& b, bool deep) { gl_bindFramebuffer(GL_READ_FRAMEBUFFER, a.id); gl_bindFramebuffer(GL_DRAW_FRAMEBUFFER, b.id); N.fbo = ~0u; gl_blitFramebuffer(0, 0, a.w, a.h, 0, 0, a.w, a.h, deep ? GL_DEPTH_BUFFER_BIT : GL_COLOR_BUFFER_BIT, GL_NEAREST); }
void stretch(const Fbo& a, const Fbo& b) { gl_bindFramebuffer(GL_READ_FRAMEBUFFER, a.id); gl_bindFramebuffer(GL_DRAW_FRAMEBUFFER, b.id); N.fbo = ~0u; gl_blitFramebuffer(0, 0, a.w, a.h, 0, 0, b.w, b.h, GL_COLOR_BUFFER_BIT, GL_LINEAR); }
void viewAt(int x, int y, int w, int h) { N.vw = N.vh = -1; gl_viewport(x, y, w, h); }
void full() { static u32 none = gl_createVertexArray(); bindArray(none); gl_drawArrays(GL_TRIANGLES, 0, 3); gCalls++; }

// ── 設定 ──
void state(u32 s) {
    const u32 d = s ^ N.st; if (!d) return; N.st = s; auto sw = [](u32 k, u32 on) { if (on) gl_enable(k); else gl_disable(k); };
    if (d & ST_DEPTH) sw(GL_DEPTH_TEST, s & ST_DEPTH); if (d & ST_WRITE) gl_depthMask(s & ST_WRITE ? 1 : 0); if (d & ST_COLOR) { const int c = s & ST_COLOR ? 1 : 0; gl_colorMask(c, c, c, c); } if (d & ST_OFFSET) sw(GL_POLYGON_OFFSET_FILL, s & ST_OFFSET); if (d & ST_BLEND) sw(GL_BLEND, s & ST_BLEND); if (d & ST_SAME) gl_depthFunc(s & ST_SAME ? GL_LEQUAL : GL_LESS);
}
void blend(u32 a, u32 b) { if (a != N.src || b != N.dst) gl_blendFunc(N.src = a, N.dst = b); }

// ── 程式 ──
namespace {
struct Text { const char *name, *s; }; const Text GLSL[] = {
#include "shaders.inc"
};
const char* text(const std::string& n) { for (auto& t : GLSL) if (n == t.name) return t.s; fail("沒有著色器 " + n); return ""; }
void expand(const char* s, std::vector<std::string>& seen, std::string& out) {      // #include "名字"：同一份只放一次
    while (*s) {
        const char* e = strchr(s, '\n'); const size_t n = e ? (size_t)(e - s) : strlen(s); const char* q = s; if (!strncmp(q, "#include", 8)) { const char *a = strchr(q, '"') + 1, *b = strchr(a, '"'); const std::string k(a, (size_t)(b - a)); if (std::find(seen.begin(), seen.end(), k) == seen.end()) { seen.push_back(k); expand(text(k), seen, out); } } else out.append(s, n);
        if (!e) break; out += '\n'; s = e + 1;
    }
}
const char* const HEAD = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\nprecision highp sampler2DShadow;\nprecision highp sampler2DArray;\nprecision highp usampler2D;\nprecision highp isampler2D;\n";
std::string source(const char* n, const std::string& defs) { std::string o = HEAD + defs; std::vector<std::string> seen; expand(text(n), seen, o); return o; }
}  // namespace
// 原始碼裡宣告過的名字：uniform … 名字, 名字;。不能問顯示卡「你有哪些」：材質表的每一格、每一欄都算一個名字，一支程式要問一千多次、花三十幾毫秒
static_assert(UNI_COUNT <= 64 && SMP_COUNT <= 64);
static void wants(const std::string& s, u64& uni, u64& smp) {
    auto word = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    for (size_t i = 0; (i = s.find("uniform ", i)) != std::string::npos;) for (i += 8; i < s.size() && s[i] != ';' && s[i] != '{';) { size_t e = i; while (e < s.size() && word(s[e])) e++; if (e == i) { i++; continue; } auto is = [&](const NameNum& n) { return strlen(n.name) == e - i && !strncmp(n.name, &s[i], e - i); }; for (int k = 0; k < SMP_COUNT; k++) if (is(SMP[k])) smp |= 1ull << k; for (int k = 0; k < UNI_COUNT; k++) if (is(UNI[k])) uni |= 1ull << k; i = e; }
}
Prog* program(const char* vs, const char* fs, const std::string& defs) { Prog* p = new Prog; const std::string a = source(vs, defs), b = source(fs, defs); wants(a, p->uni, p->smp); wants(b, p->uni, p->smp); p->name = std::string(vs) + " " + fs; p->id = gl_createProgram(a.data(), (int)a.size(), b.data(), (int)b.size()); return p; }
Prog& Prog::use() {
    if (N.prog != id) { if (!id) fail("場景的目錄和內容對不起來"); if (!open) gl_programCheck(id); gl_useProgram(N.prog = id); } if (open) return *this; open = true;
    auto at = [&](const NameNum& n) { return gl_uniformLocation(id, n.name, (int)strlen(n.name)); }; for (int k = 0; k < SMP_COUNT; k++) if (smp >> k & 1) if (const u32 l = at(SMP[k])) gl_uniform1i(l, SMP[k].n); for (int k = 0; k < UNI_COUNT; k++) if (uni >> k & 1) loc[k] = at(UNI[k]);
    gl_uniformBlock(id, "Frame", 5, 0); gl_uniformBlock(id, "Mats", 4, matSlot(0)); gl_uniformBlock(id, "Lamps", 5, 2); for (u32 i = 1; i < gMatBlocks; i++) { const char n[] = {'M', 'a', 't', 's', (char)('0' + i)}; gl_uniformBlock(id, n, 5, matSlot(i)); } return *this;
}
Prog& Prog::set(Uni k, f64 x, f64 y, f64 z, f64 w) {
    const u32 l = loc[k]; const f32 v[4] = {(f32)x, (f32)y, (f32)z, (f32)w}; if (!l || !memcmp(v, val[k], 16)) return *this; memcpy(val[k], v, 16);
    switch (UNI[k].n) { case 1: gl_uniform1f(l, v[0]); break; case 2: gl_uniform2f(l, v[0], v[1]); break; case 3: gl_uniform3f(l, v[0], v[1], v[2]); break; case 4: gl_uniform4f(l, v[0], v[1], v[2], v[3]); break; } return *this;
}
void bind(Smp k, const Tex& t) { const u32 u = (u32)SMP[k].n; if (N.unit[u] == t.id) return; N.unit[u] = t.id; unit(u); gl_bindTexture(t.target, t.id); gCalls++; }
void bindArray(u32 v) { if (N.vao != v) gl_bindVertexArray(N.vao = v); }
void bindBuffer(u32 g, u32 b) { if (g == GL_ARRAY_BUFFER) { if (N.arr == b) return; N.arr = b; } gl_bindBuffer(g, b); }
void dropBuffer(u32& b) { if (!b) return; if (N.arr == b) N.arr = 0; gl_deleteBuffer(b); b = 0; }
void Ubo::make(size_t n, int slot) { b = gl_createBuffer(); gl_bindBuffer(GL_UNIFORM_BUFFER, b); gl_bufferData(GL_UNIFORM_BUFFER, nullptr, (unsigned)n, GL_DYNAMIC_DRAW); gl_bindBufferBase(GL_UNIFORM_BUFFER, (unsigned)slot, b); }
void Ubo::up(const void* p, size_t n) { gl_bindBuffer(GL_UNIFORM_BUFFER, b); gl_bufferSubData(GL_UNIFORM_BUFFER, 0, p, (unsigned)n); }

Prog* noiseCode() { static Prog* p = program("full.vert.glsl", "noise.frag.glsl", ""); return p; }
const Noise& noise() {
    static Noise Z; if (Z.n.id) return Z; const int n = 128; Prog* P = noiseCode(); state(ST_COLOR);
    for (int k = 0; k < 2; k++) { Tex& t = k ? Z.w : Z.n; t = tex(n, n, F_RGBA8, {.linear = true, .repeat = true, .mips = 6, .d = n}); for (int z = 0; z < n; z++) { Fbo f = layerOf(t, z, false); to(f); P->use().set(uZ, z).set(uKind, k); full(); drop(f); } mips(t); } return Z;
}

}  // namespace i2m
