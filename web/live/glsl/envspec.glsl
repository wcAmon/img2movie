vec3 envSpec(vec3 F0, float rough, float nv) { vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022), c1 = vec4(1.0, 0.0425, 1.04, -0.04), r = rough * c0 + c1; float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y; vec2 ab = vec2(-1.04, 1.04) * a + r.zw; return F0 * ab.x + ab.y; }      // 四面八方一樣亮的時候，反光一共回來幾成。常用的近似式，只有光滑的表面準；人物和植物的邊緣光是照它一種一種材質對出來的，留著
// 同上，石頭、牆、地面用的：照影片的取樣法（path.glsl 的 vndf）一條一條加起來再擬合，大多在一成以內。上面那一個在粗糙又斜斜看的時候少了一大半（粗糙度 0.9、N·V 0.2：0.020，影片 0.047），地面就缺一層天空的顏色。最後那一項：很粗的面都有凹凸，法線歪掉，反光有一部分朝到面底下、被自己擋掉（四個場景兩萬五千塊粗糙度 0.85 以上的面，影片平均是沒有凹凸時的 0.85）
vec3 envSum(vec3 F0, float rough, float nv) { float a = rough * rough, b = pow(1.0 - min(nv, 0.999), 5.0 * exp(-0.681 * rough)) / (1.0 + 23.44 * pow(max(rough, 0.01), 2.644)), e = 1.0 - a * (0.505 + 0.095 * nv + 0.1 * a); return (F0 * (e - b) + b) * (1.0 - 0.14 * smoothstep(0.7, 0.9, rough)); }
// 環境圖是站在別的地方畫的，附近的才準：離得遠，反射出去的那條線在圖上一下子找得到、一下子找不到，平平的玻璃就變成一片碎斑。五公尺內全用圖，十二公尺外改用這個地方烘好的光（那裡的光從哪一邊來、多亮），中間慢慢換。
// 記表面的那一道把烘好的這一份先加進去，算光的那一道只補圖的那一份：兩邊算出來的要一樣，所以只看位置
float envNear(vec3 P) { float d = 1e9; for (int k = 0; k < 4; k++) if (float(k) < uSkyX.z) { vec3 e = P - uEnv[k].xyz; d = min(d, dot(e, e)); } return 1.0 - smoothstep(5.0, 12.0, sqrt(d)); }
float wideOf(float rough) { return smoothstep(0.3, 0.5, rough); }             // 反光散得多開：1 就只看大概哪一邊亮（lwide）。四個場景、四萬六千塊照不到太陽和燈的表面，和影片的反光比出來的
// 前面幾成露天，不會比這一面自己烘好的光（E，已除以 π）說的多：兩道牆中間的窄縫，空間光點量的是縫中央，會說得太多
float roomCap(float room, vec3 E, float ny) { return min(room, dot(E, vec3(0.2126, 0.7152, 0.0722)) / max(1e-4, dot(uSkyAvg.rgb, vec3(0.2126, 0.7152, 0.0722)) * (0.5 + 0.5 * ny))); }
float toSky(float room, vec3 R) { return smoothstep(0.0, 0.35, R.y - 1.0 + room); }      // 往 R 看出去，是不是天空：四周的東西擋到多高，從前面幾成露天反推
