uniform highp sampler2D tSky;
vec2 skyUV(vec3 d) { return vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI); }
vec3 skyL(vec3 d) { return textureLod(tSky, skyUV(d), 0.0).rgb; }
