float fogOD(vec3 o, vec3 d, float t) { float H = uFogA.z, k = d.y / H, b = uFogA.x * exp(-(o.y - uFogA.y) / H); return abs(k * t) < 1e-3 ? b * t : b * (1.0 - exp(-k * t)) / k; }      // 沿視線的霧有多厚：密度隨高度變薄
float fogA(float od) { return od < 2e-3 ? od * (1.0 - 0.5 * od) : 1.0 - exp(-od); }      // 這麼厚的霧擋掉幾成
#ifdef FOG_DIV
// 霧的貼圖一格代表 FOG_DIV × FOG_DIV 個像素，每一幀換格子裡的另一個像素算，時間累積會補齊。存的是「每一份霧有多亮」和量到多遠：乘上這個像素的 fogA 才是亮度
const ivec2 FOGJ[16] = ivec2[16](ivec2(0, 0), ivec2(2, 2), ivec2(2, 0), ivec2(0, 2), ivec2(1, 1), ivec2(3, 3), ivec2(3, 1), ivec2(1, 3), ivec2(1, 0), ivec2(3, 2), ivec2(3, 0), ivec2(1, 2), ivec2(0, 1), ivec2(2, 3), ivec2(2, 1), ivec2(0, 3));
ivec2 fogOff() { return FOGJ[int(mod(uMisc.y, 16.0))] * int(FOG_DIV) / 4; }
#endif
