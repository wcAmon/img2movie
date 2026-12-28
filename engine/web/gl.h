// WebGL2，從 WASM 直接叫。瀏覽器不讓 WASM 自己碰顯示卡，所以每個函式都經過網頁上一個什麼都不算的插座（web/live/gl.mjs），
// 貼圖、程式、緩衝這些東西在那邊用編號記著。這裡另外記得「現在接著什麼」：一樣的設定不必再過一次橋。
#pragma once
#include "../core/base.h"
#include "names.h"

#define GLI(ret, name, ...) extern "C" __attribute__((import_module("gl"), import_name(#name))) ret gl_##name(__VA_ARGS__)
// 東西
GLI(unsigned, createTexture); GLI(unsigned, createBuffer); GLI(unsigned, createFramebuffer); GLI(unsigned, createVertexArray); GLI(unsigned, createSampler);
GLI(void, deleteTexture, unsigned id); GLI(void, deleteBuffer, unsigned id); GLI(void, deleteFramebuffer, unsigned id); GLI(void, deleteVertexArray, unsigned id);
// 程式。createProgram 只是送出去編；programCheck：連結好了沒有出錯（出錯就把訊息丟給網頁）
GLI(unsigned, createProgram, const char* vs, int nv, const char* fs, int nf); GLI(int, programReady, unsigned p); GLI(void, programCheck, unsigned p);
GLI(unsigned, uniformLocation, unsigned p, const char* name, int n); GLI(void, uniformBlock, unsigned p, const char* name, int n, int slot);
GLI(void, useProgram, unsigned p); GLI(void, uniform1i, unsigned l, int x); GLI(void, uniform1f, unsigned l, float x); GLI(void, uniform2f, unsigned l, float x, float y); GLI(void, uniform3f, unsigned l, float x, float y, float z); GLI(void, uniform4f, unsigned l, float x, float y, float z, float w); GLI(void, uniform4fv, unsigned l, const float* v, int n);
// 接上去
GLI(void, activeTexture, unsigned e); GLI(void, bindTexture, unsigned target, unsigned id); GLI(void, bindSampler, unsigned unit, unsigned id); GLI(void, samplerParameteri, unsigned id, unsigned k, unsigned v);
GLI(void, bindBuffer, unsigned target, unsigned id); GLI(void, bindBufferBase, unsigned target, unsigned i, unsigned id); GLI(void, bindFramebuffer, unsigned target, unsigned id); GLI(void, bindVertexArray, unsigned id);
// 資料
GLI(void, texStorage2D, unsigned target, int mips, unsigned f, int w, int h); GLI(void, texStorage3D, unsigned target, int mips, unsigned f, int w, int h, int d); GLI(void, texParameteri, unsigned target, unsigned k, unsigned v); GLI(void, generateMipmap, unsigned target); GLI(void, pixelStorei, unsigned k, int v);
GLI(void, texSubImage2D, unsigned target, int level, int x, int y, int w, int h, unsigned f, unsigned type, const void* p); GLI(void, texSubImage3D, unsigned target, int level, int x, int y, int z, int w, int h, int d, unsigned f, unsigned type, const void* p);
GLI(void, bufferData, unsigned target, const void* p, unsigned n, unsigned use); GLI(void, bufferSubData, unsigned target, unsigned at, const void* p, unsigned n); GLI(void, getBufferSubData, unsigned target, unsigned at, void* p, unsigned n);      // bufferData 的 p 是 0：只配空間
GLI(void, enableVertexAttribArray, int l); GLI(void, vertexAttribPointer, int l, int n, unsigned type, int norm, int stride, unsigned at); GLI(void, vertexAttribIPointer, int l, int n, unsigned type, int stride, unsigned at); GLI(void, vertexAttribDivisor, int l, int d);
// 畫布
GLI(void, framebufferTexture2D, unsigned slot, unsigned id); GLI(void, framebufferTextureLayer, unsigned slot, unsigned id, int level, int layer); GLI(void, drawBuffers, int n); GLI(unsigned, checkFramebufferStatus, unsigned target); GLI(void, blitFramebuffer, int a, int b, int c, int d, int e, int f, int g, int h, unsigned mask, unsigned filter);
GLI(void, viewport, int x, int y, int w, int h); GLI(void, clearColor, float r, float g, float b, float a); GLI(void, clear, unsigned mask);
// 設定
GLI(void, enable, unsigned k); GLI(void, disable, unsigned k); GLI(void, depthMask, int on); GLI(void, depthFunc, unsigned f); GLI(void, colorMask, int r, int g, int b, int a); GLI(void, blendFunc, unsigned a, unsigned b); GLI(void, blendEquationSeparate, unsigned rgb, unsigned a); GLI(void, polygonOffset, float a, float b);
// 畫
GLI(void, drawArrays, unsigned m, int at, int n); GLI(void, drawArraysInstanced, unsigned m, int at, int n, int c); GLI(void, drawElements, unsigned m, int n, unsigned type, unsigned at); GLI(void, drawElementsInstanced, unsigned m, int n, unsigned type, unsigned at, int c);
// 讀回來、等
GLI(void, readPixels, int x, int y, int w, int h, unsigned f, unsigned type, unsigned at); GLI(unsigned, fenceSync); GLI(int, syncDone, unsigned id); GLI(void, deleteSync, unsigned id); GLI(void, flush);
GLI(void, mark, int k);                                                       // 量每一道花多少時間（平常不會叫）：從這裡開始是第 k 道，-1 結束
#undef GLI

namespace i2m {

enum GlNum : u32 {
    GL_TRIANGLES = 4, GL_TRIANGLE_STRIP = 5, GL_DEPTH_TEST = 0x0B71, GL_DITHER = 0x0BD0, GL_BLEND = 0x0BE2, GL_POLYGON_OFFSET_FILL = 0x8037, GL_LESS = 0x0201, GL_LEQUAL = 0x0203, GL_COLOR_BUFFER_BIT = 0x4000, GL_DEPTH_BUFFER_BIT = 0x100,
    GL_ZERO = 0, GL_ONE = 1, GL_SRC_COLOR = 0x0300, GL_SRC_ALPHA = 0x0302, GL_ONE_MINUS_SRC_ALPHA = 0x0303, GL_FUNC_ADD = 0x8006, GL_MIN = 0x8007, GL_MAX = 0x8008,
    GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE_3D = 0x806F, GL_TEXTURE_2D_ARRAY = 0x8C1A, GL_TEXTURE0 = 0x84C0, GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803, GL_TEXTURE_WRAP_R = 0x8072, GL_TEXTURE_COMPARE_MODE = 0x884C, GL_TEXTURE_COMPARE_FUNC = 0x884D, GL_COMPARE_REF_TO_TEXTURE = 0x884E,
    GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_LINEAR_MIPMAP_LINEAR = 0x2703, GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_UNPACK_ALIGNMENT = 0x0CF5,
    GL_RGBA8 = 0x8058, GL_RGB10_A2 = 0x8059, GL_RGBA16F = 0x881A, GL_RGB9_E5 = 0x8C3D, GL_R11F_G11F_B10F = 0x8C3A, GL_RG16F = 0x822F, GL_R16F = 0x822D, GL_R8 = 0x8229, GL_RGBA32F = 0x8814, GL_RGBA32UI = 0x8D70, GL_RGBA16I = 0x8D88, GL_DEPTH_COMPONENT24 = 0x81A6,
    GL_RGBA = 0x1908, GL_RGB = 0x1907, GL_RG = 0x8227, GL_RED = 0x1903, GL_RGBA_INTEGER = 0x8D99, GL_DEPTH_COMPONENT = 0x1902, GL_BYTE = 0x1400, GL_UNSIGNED_BYTE = 0x1401, GL_SHORT = 0x1402, GL_UNSIGNED_SHORT = 0x1403, GL_UNSIGNED_INT = 0x1405, GL_FLOAT = 0x1406, GL_HALF_FLOAT = 0x140B, GL_UNSIGNED_INT_2_10_10_10_REV = 0x8368, GL_UNSIGNED_INT_5_9_9_9_REV = 0x8C3E,
    GL_FRAMEBUFFER = 0x8D40, GL_READ_FRAMEBUFFER = 0x8CA8, GL_DRAW_FRAMEBUFFER = 0x8CA9, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_ATTACHMENT = 0x8D00, GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
    GL_ARRAY_BUFFER = 0x8892, GL_ELEMENT_ARRAY_BUFFER = 0x8893, GL_UNIFORM_BUFFER = 0x8A11, GL_PIXEL_PACK_BUFFER = 0x88EB, GL_STATIC_DRAW = 0x88E4, GL_DYNAMIC_DRAW = 0x88E8, GL_STREAM_READ = 0x88E1,
};
enum Fmt : u8 { F_RGBA8, F_RGB10A2, F_RGBA16F, F_RGB9E5, F_R11F, F_RG16F, F_R16F, F_R8, F_RGBA32F, F_RGBA32UI, F_RGBA16I, F_D24 };

struct Tex { u32 id = 0; int w = 0, h = 0, d = 0; u32 target = GL_TEXTURE_2D; Fmt fmt = F_RGBA8; };      // d：3D 貼圖有幾層、一疊 2D 有幾張
struct Fbo { u32 id = 0; int w = 0, h = 0; };
struct TexOpt { bool linear = false, repeat = false; int mips = 1, d = 0, layers = 0; };      // d：3D；layers：一疊 2D
Tex tex(int w, int h, Fmt f, TexOpt o = {});
void fill(const Tex& t, const void* p, u32 type = 0);                         // 整張。type：0＝照格式，GL_HALF_FLOAT、GL_FLOAT 都可以指定
void rows(const Tex& t, const void* p, size_t n, u32 type = 0);               // 從頭填 n 格：滿的列一次、剩下的半列一次
void mips(const Tex& t);
void drop(Tex& t); void drop(Fbo& f); void dropBuffer(u32& b);
Tex list(const void* p, size_t n, Fmt f, int width = 2048);                   // 一長串紀錄 → 這麼寬的貼圖
Fbo fbo(std::initializer_list<const Tex*> cs, const Tex* dep = nullptr);
Fbo layerOf(const Tex& t, int k, bool deep);                                  // 一疊貼圖裡的一張
void to(const Fbo& f); void toScreen(int w, int h); void viewAt(int x, int y, int w, int h);      // viewAt：只畫這一塊（下一次 to 會畫回整張）
void over(const Fbo& f);                                                      // 換到這張，而且接下來會整張蓋過去（只畫顏色）：先清掉，顯示卡才不必把舊的一格一格讀回來
void split();                                                                 // 同一張畫布，後面畫的另外算一道。Apple 的顯示卡要等一道裡所有的頂點都算完才開始算像素；拆開來，前半的像素和後半的頂點可以同時算。別家的沒量過，不拆
void copy(const Fbo& from, const Fbo& to, bool deep = false);                 // 顏色（deep：深度）照抄一份（一樣大）
void stretch(const Fbo& from, const Fbo& to);                                 // 縮放成另一個大小
void full();                                                                  // 一個蓋滿畫面的三角形

// 畫法：每一道寫出自己要的全部設定，只有和現在不一樣的才送
enum GlState : u32 { ST_DEPTH = 1, ST_WRITE = 2, ST_COLOR = 4, ST_OFFSET = 8, ST_BLEND = 16, ST_SAME = 32 };      // 比深度、寫深度、寫顏色、把面往後推一點（影子圖）、混色、一樣遠的也畫（深度已經先畫好了）
void state(u32 want); void blend(u32 src, u32 dst);

struct Prog {
    u32 id = 0; bool open = false; std::string name; u32 loc[UNI_COUNT] = {}; f32 val[UNI_COUNT][4] = {}; u64 uni = 0, smp = 0;      // 原始碼裡宣告了哪幾個名字（names.h 的第幾個）
    bool ready() const { return open || gl_programReady(id); }
    Prog& use();                                                              // 第一次：檢查編好了沒有、問出每個名字在哪裡
    Prog& set(Uni k, f64 x, f64 y = 0, f64 z = 0, f64 w = 0);                 // 沒有這個名字、或和上次一樣：不送
};
Prog* program(const char* vs, const char* fs, const std::string& defs);       // defs：一行一個 #define
struct Defs { std::string s; Defs& add(const char* k, const std::string& v) { s += std::string("#define ") + k + " " + v + "\n"; return *this; } Defs& add(const char* k, int v) { return add(k, std::to_string(v)); } Defs with(const Defs& b) const { Defs o = *this; o.s += b.s; return o; } };
void bind(Smp k, const Tex& t);                                               // 每一種貼圖固定插在一格（names.h），換程式不必重插
void bindArray(u32 vao); void bindBuffer(u32 target, u32 b);                  // 記得現在接的是哪一個
struct Ubo { u32 b = 0; void make(size_t bytes, int slot); void up(const void* p, size_t n); };

void glStart(bool floatTargets, bool firstVertex, bool apple);                            // floatTargets：畫得到 11、10 位元的浮點貼圖（有些手機只能 16 位元）；firstVertex：平塗的數值照三角形的第一個頂點，不是最後一個（gl.mjs 的 openGL）；apple：Apple 的顯示卡（split）
void lead(u32* tri, size_t n);                                                // 三角形的索引上傳之前過一次：照第一個頂點的，每個三角形轉一格，平塗的還是原來那個頂點
struct Noise { Tex n, w; }; const Noise& noise(); Prog* noiseCode();         // 材質用的兩塊噪聲：整個頁面只做一次。noiseCode：先把它的程式送出去編
extern u32 gMatBlocks; inline int matSlot(u32 i) { return i ? 2 + (int)i : 1; }      // 材質表分成幾塊、第 i 塊接在哪一格（0 是每一格的數值，2 是燈）
extern int gCalls;                                                            // 檢查用：過了幾次橋（只算繪製和接貼圖）

}  // namespace i2m
