// 全畫面的每一道共用：讀 G-buffer、從深度還原位置
in vec2 vT;
uniform highp sampler2D tA, tNr, tE, tVel, tDepth;
vec3 worldAt(vec2 uv, float z) { vec4 q = uInvVP * vec4(vec3(uv, z) * 2.0 - 1.0, 1.0); return q.xyz / q.w; }
