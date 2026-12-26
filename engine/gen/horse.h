// 馬：骨架＋雕塑＋馬具＋鬃尾的毛根。之後由 anim/horse_actor 讓牠走起來。
#pragma once
#include "sculpt.h"

namespace i2m {
// 毛髮：引導髮（會被模擬）＋算圖用的髮絲（從引導髮內插）
struct HairRoot { Vec3 p, n, dir; f32 len; int bone; f32 stiff; int group; int fix = 0; };        // fix>0：前 fix 個點照 HairSet::rest 梳好的樣子跟著骨頭，其餘才模擬     // 引導髮：根、頭皮法線、起始方向、長度、骨頭、硬度、組
struct HairStrand { u32 g[3]; f32 w[3]; Vec3 off; f32 len, rnd, curl; u8 group; bool matte = false; };   // matte：鬍子又粗又捲、方向很亂，反光散開  // 髮絲：跟哪三根引導髮、權重、根部偏移
struct HairSet { std::vector<HairRoot> guides; std::vector<Vec3> rest; std::vector<HairStrand> strands; int pts = 12, segs = 10; f32 width = 0.0006f; u32 mat = 0; f32 clump = 0.6f, wave = 0, waveLen = 0.12f, frizz = 0.004f; f32 taper = 0.4f; u32 mat2 = 0;      // mat2：鬍子的材質
    u32 matOf(const HairStrand& s) const { return s.matte ? mat2 : mat; } f32 waveOf(const HairStrand& s) const { return s.matte ? mmin(wave, 0.003f) : wave; } f32 frizzOf(const HairStrand& s) const { return s.matte ? mmin(frizz, 0.004f) : frizz; } };      // 鬍子只有幾公分，不照長髮的幅度捲

struct HorseBuild {
    Model m;                                                                  // 身體＋馬具，已經綁好骨頭
    HairSet mane, tail;
    f32 legLenF = 0, legLenH = 0;
};
bool buildHorse(GenCtx& c, const Json& def, HorseBuild& out, const std::string& where);
}  // namespace i2m
