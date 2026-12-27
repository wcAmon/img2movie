// WebGL2 的薄包裝：著色器（#include、錯誤指到行）、貼圖、畫布、計時
export const HEAD = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\nprecision highp sampler2DShadow;\nprecision highp sampler2DArray;\nprecision highp usampler2D;\nprecision highp isampler2D;\n";

export function makeGL(canvas) {
  const gl = canvas.getContext("webgl2", { alpha: false, antialias: false, depth: false, stencil: false, powerPreference: "high-performance", preserveDrawingBuffer: false });
  if (!gl) throw new Error("這個瀏覽器開不了 WebGL 2");
  const flt = gl.getExtension("EXT_color_buffer_float"); if (!flt && !gl.getExtension("EXT_color_buffer_half_float")) throw new Error("這台裝置的顯示晶片不能畫到浮點貼圖");
  gl.getExtension("OES_texture_float_linear");
  const T = gl.getExtension("EXT_disjoint_timer_query_webgl2"), par = gl.getExtension("KHR_parallel_shader_compile"), dbg = gl.getExtension("WEBGL_debug_renderer_info");
  const G = { gl, name: dbg ? gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : "", chunks: {}, hasTimer: !!T };
  const inc = (s, seen) => s.replace(/^[ \t]*#include\s+"([^"]+)"[ \t]*$/gm, (_, n) => { if (seen.has(n)) return ""; seen.add(n); if (G.chunks[n] == null) throw new Error("沒有著色器 " + n); return inc(G.chunks[n], seen); });
  const comp = (type, name, defs) => { const s = gl.createShader(type), src = HEAD + defs + inc(G.chunks[name], new Set()); gl.shaderSource(s, src); gl.compileShader(s); s.src = src; s.name = name; return s; };
  const logOf = (s) => { if (gl.getShaderParameter(s, gl.COMPILE_STATUS)) return ""; const L = s.src.split("\n"); return `[${s.name}]\n` + (gl.getShaderInfoLog(s) || "").split("\n").slice(0, 8).map((l) => { const m = l.match(/0:(\d+)/); return m ? l + "\n      " + (L[m[1] - 1] || "").slice(0, 220) : l; }).join("\n"); };
  G.program = (vs, fs, defs = {}) => {
    const d = Object.entries(defs).map(([k, v]) => `#define ${k} ${v}\n`).join(""), p = gl.createProgram(), a = comp(gl.VERTEX_SHADER, vs, d), b = comp(gl.FRAGMENT_SHADER, fs, d); gl.attachShader(p, a); gl.attachShader(p, b); gl.linkProgram(p);
    const P = { p, u: null, name: vs + "+" + fs + " " + JSON.stringify(defs), ready: () => !par || gl.getProgramParameter(p, par.COMPLETION_STATUS_KHR) };
    P.use = () => {
      if (!P.u) {
        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(P.name + "\n" + logOf(a) + logOf(b) + (gl.getProgramInfoLog(p) || ""));
        P.u = {}; gl.useProgram(p); let unit = 0; const n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); P.tex = {};
        for (let i = 0; i < n; i++) { const f = gl.getActiveUniform(p, i), l = gl.getUniformLocation(p, f.name); if (!l) continue; const k = f.name.replace("[0]", ""); if ([gl.SAMPLER_2D, gl.SAMPLER_3D, gl.SAMPLER_2D_SHADOW, gl.SAMPLER_2D_ARRAY, gl.UNSIGNED_INT_SAMPLER_2D, gl.INT_SAMPLER_2D].includes(f.type)) { P.tex[k] = { unit, target: f.type === gl.SAMPLER_3D ? gl.TEXTURE_3D : f.type === gl.SAMPLER_2D_ARRAY ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D }; gl.uniform1i(l, unit++); } else P.u[k] = { l, t: f.type }; }
        for (const [b, k] of [["Frame", 0], ["Mats", 1], ["Lamps", 2]]) { const i = gl.getUniformBlockIndex(p, b); if (i !== gl.INVALID_INDEX) gl.uniformBlockBinding(p, i, k); }
      }
      gl.useProgram(p); return P;
    };
    P.set = (k, ...v) => { const u = P.u[k]; if (!u) return P; const x = v; switch (u.t) { case gl.INT: gl.uniform1i(u.l, x[0]); break; case gl.FLOAT: gl.uniform1f(u.l, x[0]); break; case gl.FLOAT_VEC2: gl.uniform2f(u.l, x[0], x[1]); break; case gl.FLOAT_VEC3: gl.uniform3f(u.l, x[0], x[1], x[2]); break; case gl.FLOAT_VEC4: gl.uniform4f(u.l, x[0], x[1], x[2], x[3]); break; default: throw new Error("uniform 型別 " + k); } return P; };
    P.bind = (k, t, smp = null) => { const q = P.tex[k]; if (!q) return P; gl.activeTexture(gl.TEXTURE0 + q.unit); gl.bindTexture(q.target, t.t); gl.bindSampler(q.unit, smp); return P; };
    return P;
  };
  const F = { rgba8: [gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE], rgb10a2: [gl.RGB10_A2, gl.RGBA, gl.UNSIGNED_INT_2_10_10_10_REV], rgba16f: [gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT], rgb9e5: [gl.RGB9_E5, gl.RGB, gl.UNSIGNED_INT_5_9_9_9_REV], r11f: [gl.R11F_G11F_B10F, gl.RGB, gl.HALF_FLOAT], rg16f: [gl.RG16F, gl.RG, gl.HALF_FLOAT], r8: [gl.R8, gl.RED, gl.UNSIGNED_BYTE], rgba32f: [gl.RGBA32F, gl.RGBA, gl.FLOAT], rgba32ui: [gl.RGBA32UI, gl.RGBA_INTEGER, gl.UNSIGNED_INT], rgba16i: [gl.RGBA16I, gl.RGBA_INTEGER, gl.SHORT], d24: [gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT] };
  if (!flt) F.r11f = F.rgba16f;                                             // 有些手機只能畫到 16 位元浮點
  G.tex = (w, h, fmt, { data = null, d = 0, layers = 0, linear = false, repeat = false, mips = 1 } = {}) => {      // d：3D 貼圖有幾層；layers：一疊 2D 貼圖有幾張
    const t = gl.createTexture(), tg = d ? gl.TEXTURE_3D : layers ? gl.TEXTURE_2D_ARRAY : gl.TEXTURE_2D, f = F[fmt]; gl.bindTexture(tg, t); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    if (layers) gl.texStorage3D(tg, mips, f[0], w, h, layers); else if (d) { gl.texStorage3D(tg, mips, f[0], w, h, d); if (data) gl.texSubImage3D(tg, 0, 0, 0, 0, w, h, d, f[1], data instanceof Float32Array ? gl.FLOAT : f[2], data); } else { gl.texStorage2D(tg, mips, f[0], w || 1, h || 1); if (data && w && h) gl.texSubImage2D(tg, 0, 0, 0, w, h, f[1], data instanceof Float32Array ? gl.FLOAT : f[2], data); }
    gl.texParameteri(tg, gl.TEXTURE_MAG_FILTER, linear ? gl.LINEAR : gl.NEAREST); gl.texParameteri(tg, gl.TEXTURE_MIN_FILTER, mips > 1 ? gl.LINEAR_MIPMAP_LINEAR : linear ? gl.LINEAR : gl.NEAREST); for (const a of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T, gl.TEXTURE_WRAP_R]) gl.texParameteri(tg, a, repeat ? gl.REPEAT : gl.CLAMP_TO_EDGE); if (mips > 1 && data) gl.generateMipmap(tg);
    return { t, w, h, d, layers, fmt };
  };
  // 一層一層畫出來的 3D 貼圖
  G.volume = (n, mips, paint) => { const t = G.tex(n, n, "rgba8", { d: n, linear: true, repeat: true, mips }), f = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.viewport(0, 0, n, n); for (let z = 0; z < n; z++) { gl.framebufferTextureLayer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, t.t, 0, z); paint(z); G.full(); } gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.deleteFramebuffer(f); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_3D, t.t); gl.generateMipmap(gl.TEXTURE_3D); return t; };
  // 材質用的兩塊噪聲：整個頁面只做一次
  let noise = null; G.noise = () => { if (!noise) { const P = G.program("full.vert.glsl", "noise.frag.glsl"); noise = [0, 1].map((k) => G.volume(128, 6, (z) => P.use().set("uZ", z).set("uKind", k))); } return noise; };
  G.drop = (...ts) => { for (const t of ts.flat()) if (t) gl.deleteTexture(t.t); };
  // 一長串紀錄 → 寬 2048 的貼圖
  G.list = (u32, per = 4, fmt = "rgba32ui") => { const n = u32.length / per, h = Math.max(1, Math.ceil(n / 2048)), a = new u32.constructor(2048 * h * per); a.set(u32); return G.tex(2048, h, fmt, { data: a }); };
  G.fbo = (cs, dep = null) => { const f = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, f); cs.forEach((c, i) => gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + i, gl.TEXTURE_2D, c.t, 0)); if (dep) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, dep.t, 0); gl.drawBuffers(cs.length ? cs.map((_, i) => gl.COLOR_ATTACHMENT0 + i) : [gl.NONE]); if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) throw new Error("畫布不完整"); const s = cs[0] || dep; return { f, w: s.w, h: s.h }; };
  G.layer = (x, k, deep = false) => { const f = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, f); gl.framebufferTextureLayer(gl.FRAMEBUFFER, deep ? gl.DEPTH_ATTACHMENT : gl.COLOR_ATTACHMENT0, x.t, 0, k); gl.drawBuffers([deep ? gl.NONE : gl.COLOR_ATTACHMENT0]); return { f, w: x.w, h: x.h }; };      // 一疊貼圖裡的一張
  G.to = (b) => { gl.bindFramebuffer(gl.FRAMEBUFFER, b ? b.f : null); if (b) gl.viewport(0, 0, b.w, b.h); else gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight); };
  const fs = gl.createVertexArray(); G.full = () => { gl.bindVertexArray(fs); gl.drawArrays(gl.TRIANGLES, 0, 3); };
  G.ubo = (n, slot) => { const b = gl.createBuffer(), data = new Float32Array(n); gl.bindBuffer(gl.UNIFORM_BUFFER, b); gl.bufferData(gl.UNIFORM_BUFFER, data.byteLength, gl.DYNAMIC_DRAW); gl.bindBufferBase(gl.UNIFORM_BUFFER, slot, b); return { data, up() { gl.bindBuffer(gl.UNIFORM_BUFFER, b); gl.bufferSubData(gl.UNIFORM_BUFFER, 0, data); } }; };
  // 每一道花多少時間（顯示卡的計時器；沒有就只能量整格）
  const Q = { on: false, ms: {}, n: {}, pend: [] }; let cur = null; G.prof = Q;
  G.mark = (name) => { if (!Q.on || !T) return; if (cur) { gl.endQuery(T.TIME_ELAPSED_EXT); Q.pend.push(cur); cur = null; } if (name) { const q = gl.createQuery(); gl.beginQuery(T.TIME_ELAPSED_EXT, q); cur = { q, name }; } };
  G.poll = () => { Q.pend = Q.pend.filter((e) => { if (!gl.getQueryParameter(e.q, gl.QUERY_RESULT_AVAILABLE)) return true; if (!gl.getParameter(T.GPU_DISJOINT_EXT)) { Q.ms[e.name] = (Q.ms[e.name] || 0) + gl.getQueryParameter(e.q, gl.QUERY_RESULT) / 1e6; Q.n[e.name] = (Q.n[e.name] || 0) + 1; } gl.deleteQuery(e.q); return false; }); };
  return G;
}
