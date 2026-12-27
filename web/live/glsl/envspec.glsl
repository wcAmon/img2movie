vec3 envSpec(vec3 F0, float rough, float nv) { vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022), c1 = vec4(1.0, 0.0425, 1.04, -0.04), r = rough * c0 + c1; float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y; vec2 ab = vec2(-1.04, 1.04) * a + r.zw; return F0 * ab.x + ab.y; }      // 四面八方一樣亮的時候，反光一共回來幾成
// 環境圖是站在別的地方畫的，附近的才準：離得遠，反射出去的那條線在圖上一下子找得到、一下子找不到，平平的玻璃就變成一片碎斑。五公尺內全用圖，十二公尺外改用這個地方烘好的光（那裡的光從哪一邊來、多亮），中間慢慢換。
// 記表面的那一道把烘好的這一份先加進去，算光的那一道只補圖的那一份：兩邊算出來的要一樣，所以只看位置
float envNear(vec3 P) { float d = 1e9; for (int k = 0; k < 4; k++) if (float(k) < uSkyX.z) { vec3 e = P - uEnv[k].xyz; d = min(d, dot(e, e)); } return 1.0 - smoothstep(5.0, 12.0, sqrt(d)); }
