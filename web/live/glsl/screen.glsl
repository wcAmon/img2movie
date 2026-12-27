// 全畫面的每一道共用：讀 G-buffer、從深度還原位置
in vec2 vT;
uniform highp sampler2D tA, tE, tVel;
#include "world.glsl"
