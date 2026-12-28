// 人物先畫一遍深度：只決定哪些點不畫（皮膚和衣服的背面），條件要和 cast.frag.glsl 一模一樣（tests/speed.cpp 會核對）。
// 有 discard 的程式，顯示卡沒辦法先挑出最前面那一層：疊了幾層就要算幾次光。先有深度，後面那一遍每個像素只算一次
#include "frame.glsl"
#include "mats.glsl"
#if KIND == 6
#include "throat.glsl"
#endif
in vec3 vP, vN, vF; flat in ivec2 vM;
void main() {
#if KIND == 6 || KIND == 9
    vec3 V = normalize(uCam.xyz - vP), Ng = normalize(cross(dFdx(vP), dFdy(vP))), n = normalize(vN); if (dot(n, Ng) < 0.0) Ng = -Ng; bool front = dot(Ng, V) > 0.0 || dot(n, V) > 0.05;
#if KIND == 6
    if (!front && !throat(vP)) discard;
#else
    float shell = matOf(vM.x).k.y; if (vF.x < 0.0 && shell > 1.5 && gl_FrontFacing) front = true;
    if (!front && vF.x < 0.0 && shell > 0.5) discard;
#endif
#endif
}
