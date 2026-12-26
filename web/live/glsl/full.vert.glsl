out vec2 vT; void main() { vT = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(vT * 2.0 - 1.0, 0.0, 1.0); }
