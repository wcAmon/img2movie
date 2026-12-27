// 跑不跑得動：看最近每一格隔多久，決定裡面畫多大、東西畫多粗。不碰顯示卡、時鐘、網頁，測試直接餵它一串時間（tests/speed.cpp）
#pragma once
#include "../core/base.h"

namespace i2m {

// 目標：每秒 50 格以上。
// 太慢就馬上降，照慢多少一次降夠；要往上加就先試一秒，撐不住馬上退回來，下次隔更久才再試，所以不會忽大忽小。
// 畫小了兩次都沒有變快（處理器慢，或是省電模式把畫面鎖在 30 格）：不是畫多大的問題，大小還回去，改成東西畫粗一點；再沒有用就全部還原，過很久才再看一次。
struct Pacer {
    f64 area = 1.2e6, least = 0.16e6, most = 3.7e6, ms = 0; int lean = 0;     // 裡面畫幾個像素；最近平均幾毫秒一格；畫粗幾級（0：照原來，最多 LEAN）
    static constexpr int LEAN = 2; static constexpr f64 SLOW = 19.5, GOOD = 18.2;
    void clear() { sum_ = top_ = work_ = 0; n_ = 0; skip_ = 3; }              // 停過、切走過：重新開始量
    // 每一格一次。dt：離上一格幾毫秒；busy：主執行緒自己算掉幾毫秒；loading：背後還在收資料。回傳 area、lean 有沒有變
    bool step(f64 dt, f64 busy, bool loading) {
        if (dt > 240) { clear(); return false; } if (skip_ > 0) { skip_--; return false; } sum_ += dt; top_ = fmax(top_, dt); work_ += busy; n_++; if (sum_ < 500 || n_ < 9) return false;
        ms = (sum_ - top_) / (n_ - 1); const f64 own = work_ / n_, span = sum_; clear(); skip_ = 0; rest_ -= span; lock_ -= span;      // 最久的那一格不算：編著色器、收垃圾、換鏡頭
        if (trial_) { if (ms <= GOOD) { if (--trial_ == 0) { rest_ = 2e3; wait_ = fmax(8e3, wait_ / 2); } return false; } trial_ = 0; rest_ = wait_; wait_ = fmin(wait_ * 2, 120e3); return change(from_, had_); }
        if (ms <= SLOW) {                                                     // 夠快：隔一陣子試著往上加一級
            way_ = 0; late_ = 0; if (ms > GOOD) rest_ = fmax(rest_, 4e3); if (rest_ > 0 || (!lean && area >= most * 0.99)) return false;
            from_ = area; had_ = lean; trial_ = 2; return lean ? change(area, lean - 1) : change(fmin(most, area * 1.25), 0);
        }
        if ((lock_ > 0 && ms < stuck_ * 1.3) || (loading && ++late_ < 2)) return false; late_ = 0; rest_ = fmax(rest_, wait_);      // 還在收資料的時候慢一下是正常的（石頭、頭髮正在搬上去），連續兩次才算
        if (!way_) { way_ = own > ms * 0.6 ? LESS : SMALL; from_ = area; had_ = lean; was_ = last_ = ms; vain_ = 0; } else { vain_ = ms > last_ * 0.93 ? vain_ + 1 : 0; last_ = ms; }
        if (way_ == SMALL && vain_ >= 2) { way_ = LESS; if (lean < LEAN) return change(ms > was_ * 0.85 ? from_ : area, lean + 1); }
        if (way_ == SMALL && area > least * 1.01) return change(fmax(least, area * mclamp(16.5 / ms, 0.4, 0.85)), lean);
        if (lean < LEAN) return change(area, lean + 1); way_ = 0; stuck_ = ms; lock_ = long_; long_ = fmin(long_ * 2, 600e3); return ms > was_ * 0.93 ? change(from_, had_) : false;      // 都試過了
    }
private:
    enum { SMALL = 1, LESS = 2 }; bool change(f64 a, int l) { const bool did = a != area || l != lean; area = a; lean = l; skip_ = 3; return did; }      // 剛換完的那幾格不算
    f64 sum_ = 0, top_ = 0, work_ = 0, rest_ = 3e3, wait_ = 8e3, lock_ = 0, long_ = 60e3, stuck_ = 0, from_ = 0, was_ = 0, last_ = 0; int n_ = 0, skip_ = 0, trial_ = 0, late_ = 0, way_ = 0, vain_ = 0, had_ = 0;      // from_、had_：這一次動手以前的樣子
};

}  // namespace i2m
