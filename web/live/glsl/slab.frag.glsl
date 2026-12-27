// 會動的東西從正上方看：每一格最低、最高到哪裡（畫的時候混合方式是 MIN 和 MAX）
in float vY; out vec4 oY;
void main() { oY = vec4(vY); }
