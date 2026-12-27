// 從外面看得到哪些髮絲：每一點記下是第幾根（render.cpp 的 comb）
flat in highp uint vWho; out vec4 oA;
void main() { oA = vec4(float(vWho & 255u), float(vWho >> 8 & 255u), float(vWho >> 16), 255.0) / 255.0; }
