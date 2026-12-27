// 頭髮照到的天空光。露出幾成是分顏色量的，髮絲之間多彈幾次的染色大多已經在裡面了，只再補一點點；天空的反光是白的（同 path.glsl 的 3%，加上少算的一點）。和影片兩個場景、十二塊頭髮對過
vec3 hairTint(vec3 c) { return pow(c / max(1e-4, max(c.r, max(c.g, c.b))), vec3(0.08)); }
#define HAIR_SKY 0.034
