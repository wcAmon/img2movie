// 會動的東西擋住地面多少天空光：從每一格的地面往四周走，一路記下哪幾段仰角被角色的最低到最高擋住。不會動的東西打包時已經烘好了，這裡只補會動的
#include "frame.glsl"
#include "volume.glsl"
uniform highp sampler2D tSlab; uniform vec4 uSlab;                            // 正中間在哪（x、z）、1/半寬、半寬
in vec2 vT; out vec2 oV;                                                      // 看得到幾成的天空、這裡的地面多高
int ones(uint x) { x -= x >> 1 & 0x55555555u; x = (x & 0x33333333u) + (x >> 2 & 0x33333333u); return int((x + (x >> 4) & 0x0F0F0F0Fu) * 0x01010101u >> 24); }
void main() {
    vec2 c = uSlab.xy + (vT * 2.0 - 1.0) * uSlab.w; float y0 = floorAt(c); ivec2 n = textureSize(tSlab, 0); int shut = 0, roof = 0;      // roof：半公尺外也在底下的有幾個方向
    for (int i = 0; i < DIRS; i++) {
        float a = (float(i) + 0.5) * 6.2831853 / float(DIRS); vec2 e = vec2(cos(a), sin(a)); uint m = 0u;
        for (int k = 0; k < STEPS; k++) {
            float r = 4.5 * sq((float(k) + 0.6) / float(STEPS)); vec2 h = max(texelFetch(tSlab, clamp(ivec2(((c + e * r - uSlab.xy) * uSlab.z * 0.5 + 0.5) * vec2(n)), ivec2(0), n - 1), 0).ra - y0, 0.0); if (h.y <= h.x) continue;
            uvec2 b = uvec2(h * h / (h * h + r * r) * 32.0 + 0.5); m |= (b.y > 31u ? 0xFFFFFFFFu : (1u << b.y) - 1u) & ~(b.x > 31u ? 0xFFFFFFFFu : (1u << b.x) - 1u);      // 仰角照 sin² 分成 32 段：每一段照到地面的光一樣多
        }
        shut += ones(m); vec2 h = texelFetch(tSlab, clamp(ivec2(((c + e * 0.5 - uSlab.xy) * uSlab.z * 0.5 + 0.5) * vec2(n)), ivec2(0), n - 1), 0).ra; if (h.y > h.x) roof++;
    }
    float s = float(shut) / float(32 * DIRS); oV = vec2(1.0 - s - 0.2 * s * s * smoothstep(0.5, 1.0, float(roof) / float(DIRS)), y0);      // light.frag 會加回擋住的東西自己反出來的光；車底那麼大一片，深處照不到光，沒有光可以反：先扣掉。腳底只有一小塊，不扣
}
