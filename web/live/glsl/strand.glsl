// 髮絲的每一點在哪裡（hairpt 算好的）、每一根的紀錄：頂點程式擺位置、像素程式打光都要查
uniform highp sampler2D tPts; uniform highp usampler2D tStrand;
uniform vec4 uH0, uH1, uH2, uH3;                                              // uH2：隔幾段接一段；這一束從第幾根開始、先畫其中第幾根、一共幾根（暫停細修時每次換一批）；uH3：寬（公尺）、尖端收細、材質、第二種材質
vec3 at(highp sampler2D T, int s, int k) { int M = int(uH0.z); return texelFetch(T, ivec2((s % M) * (int(uH0.y) + 1) + k, s / M + int(uH0.w)), 0).xyz; }
uvec4 strand(int s, int k) { s += int(uH1.z); return texelFetch(tStrand, ivec2((s & 511) * 4 + k, s >> 9), 0); }      // k = 3 的第四個數：0–7 位元是亂數、8 是第二種材質、16–23 是多寬幾個 1/64（comb.h）
