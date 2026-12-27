uniform highp sampler2D tNr, tDepth;
vec3 worldAt(vec2 uv, float z) { vec4 q = uInvVP * vec4(vec3(uv, z) * 2.0 - 1.0, 1.0); return q.xyz / q.w; }
