// 字型檔 → 字的輪廓（立體的字、招牌）。自己讀 TrueType 的 glyf 和 OpenType 的 CFF，不靠系統的排版程式：同一個字型檔，每台電腦做出來的形狀一樣。
// 字型檔可能是壞的、惡意的：讀每個數字都先看範圍，組合字和副程式的層數、步數、點數都有上限，讀不懂就當成沒有這個字形。
#pragma once
#include <memory>

#include "../geo/region.h"

namespace i2m {

class Font {
public:
    std::string path, family, local, style; int face = 0, faces = 1, weight = 400; bool italic = false;      // local：中文名字（沒有就空白）；face：.ttc 裡的第幾套
    f32 em = 1000, cap = 700, top = 880;                                      // 字型自己的單位：字框的邊長、大寫字母多高、字框的上緣離基線多高
    static std::shared_ptr<const Font> open(const std::string& path, int face = 0, std::string* err = nullptr);
    static std::shared_ptr<const Font> parse(std::string data, int face = 0, std::string* err = nullptr);
    u32 glyph(u32 code) const;                                                // 字 → 第幾個字形；0＝這個字型沒有這個字
    f32 wide(u32 g) const { return metric(hmtx_, nh_, g, em); }               // 橫排往右走多少
    f32 tall(u32 g) const { return metric(vmtx_, nv_, g, em); }               // 直排往下走多少
    bool outline(u32 g, f32 tol, Rings& out) const;                           // 曲線切成折線，偏差不超過 tol（字型單位）；false＝檔案壞了
    bool isFamily(const std::string& plain) const, isFull(const std::string& plain) const;      // 是不是這個家族、這個全名（plainName 之後的）
    std::string title() const;                                                // 給人看的名字：「宋體-繁 Bold」
    ~Font();

private:
    struct Tab { size_t at = 0, n = 0; }; struct Index { size_t at = 0, data = 0, end = 0; u32 n = 0, sz = 0; };
    struct Pt { f32 x, y; bool on, last; }; struct Pen;
    std::string own_; const u8* d_ = nullptr; size_t n_ = 0; void* map_ = nullptr;      // 整個檔案：自己留一份，或映射到檔案上（中文字型動不動五十 MB，只碰用得到的幾頁）
    Tab glyf_, loca_, hmtx_, vmtx_, cff_; size_t cmap4_ = 0, cmap12_ = 0; bool longLoca_ = false, symbol_ = false; u32 count_ = 0, nh_ = 0, nv_ = 0; std::vector<std::string> fam_, full_; Index chars_, gsub_, fds_; size_t fdsel_ = 0; std::vector<Index> sub_;
    u32 u1(size_t a) const { return a < n_ ? d_[a] : 0; }
    u32 u2(size_t a) const { return a + 2 <= n_ ? (u32)d_[a] << 8 | d_[a + 1] : 0; }
    u32 u4(size_t a) const { return u2(a) << 16 | u2(a + 2); }
    i32 s2(size_t a) const { return (i16)u2(a); }
    f32 metric(const Tab& t, u32 n, u32 g, f32 def) const { return n && t.n >= 4 ? (f32)u2(t.at + 4 * (size_t)mmin(g, n - 1)) : def; }
    bool init(int face, std::string* err); void names(const Tab& t);
    Index index(size_t at) const; bool item(const Index& x, u32 i, size_t* at, size_t* n) const; size_t dict(size_t at, size_t n, u32 op, f64* v, size_t most) const;
    bool initCff(); bool simple(u32 g, std::vector<Pt>& p, int depth, int& left) const; bool charstring(u32 g, Pen& pen) const;
};
typedef std::shared_ptr<const Font> FontRef;

std::string plainName(const std::string& s);                                  // 比對名字用：小寫，去掉空白和連字號
std::vector<u32> codesOf(const std::string& utf8);
std::string utf8Of(u32 code);
const std::vector<FontRef>& systemFonts();                                    // 系統資料夾裡讀得懂的字型（第一次用到才找，只看檔頭）
std::vector<FontRef> filmFonts(const std::string& dir);                       // 影片資料夾和它的 fonts/ 裡的
// 挑字型：want 是名字、檔案路徑（相對於影片資料夾），或「黑體、明體、楷體、圓體」這種通稱；空白就挑一個這些字都有的。找不到會說缺哪個字、有哪些可以用
FontRef pickFont(const std::string& dir, const std::string& want, const std::vector<u32>& codes, std::string* err);
struct Json;
// 一個模型裡的字用到哪些字型檔（加進模型快取的雜湊：換一台電腦、換了字型檔就重做）。tell：每一段字用了哪個檔案，給人看的
std::string fontsIn(const std::string& dir, const Json& def, const std::string& where, std::vector<std::string>* tell = nullptr);

}  // namespace i2m
