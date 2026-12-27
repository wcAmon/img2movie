// 影像：PNG／JPEG 編碼（自己寫的，不靠函式庫）、讀檔（任何格式都交給 ffmpeg 解成 PPM）。
#pragma once
#include "math.h"

namespace i2m {

struct Image {                                              // 8 位元、RGB、第一列在最上面
    int w = 0, h = 0;
    std::vector<u8> px, a;                                  // a：不透明度，去背的圖才有（顏色已經墊成白底）
    Image() {}
    Image(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 3) {}
    u8* at(int x, int y) { return &px[((size_t)y * w + x) * 3]; }
    const u8* at(int x, int y) const { return &px[((size_t)y * w + x) * 3]; }
    int alpha(int x, int y) const { return a.empty() || x < 0 || y < 0 || x >= w || y >= h ? 255 : a[(size_t)y * (size_t)w + (size_t)x]; }
    Vec3 lin(int x, int y) const { const u8* p = at(x, y); return {srgbToLin(p[0] / 255.0f), srgbToLin(p[1] / 255.0f), srgbToLin(p[2] / 255.0f)}; }
};

std::vector<u8> encodePng(const u8* rgb, int w, int h);
bool writePng(const std::string& path, const Image& im);
// 基線 JPEG。每一列 MCU 各自編碼（用重啟標記接起來），可以多執行緒。quality 1–100；sub420：色度減半
void encodeJpeg(const u8* rgb, int w, int h, int quality, std::vector<u8>& out, bool sub420 = true);
bool writeImage(const std::string& path, const Image& im, int quality = 93);        // 依副檔名存成 .png 或 .jpg
bool loadImage(const std::string& path, Image& out, std::string* err = nullptr);
Image resize(const Image& im, int w, int h);                                        // 面積平均／雙線性
void blit(Image& dst, const Image& src, int x, int y);
void drawText(Image& im, int x, int y, const std::string& s, Vec3 c = Vec3(1), int scale = 2);   // 5×7 ASCII 小字（標註用）
void fillRect(Image& im, int x0, int y0, int x1, int y1, Vec3 c, f32 a = 1);
void drawLine(Image& im, f32 x0, f32 y0, f32 x1, f32 y1, Vec3 c, f32 a = 1);

}  // namespace i2m
