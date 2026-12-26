// 場景資料 → 顯示卡：模型的清單放進貼圖、固定網格放進頂點緩衝、每一件東西的位置放在陣列裡
export function makeScene(G, D) {
  const gl = G.gl, J = D.scene, S = { json: J, models: J.models, n: J.items };
  S.leaf = G.list(D.leaf); S.stem = G.list(D.stem); S.blade = G.list(D.blade); S.fuzz = G.list(D.fuzz);
  { const n = D.limb.length / 4, a = new Float32Array(Math.max(1, n) * 4); a.set(D.limb); S.limb = G.tex(Math.max(1, n), 1, "rgba32f", { data: a }); }
  { const n = D.style.length / 8, a = new Float32Array(n * 2 * 4); for (let i = 0; i < n; i++) { a.set(D.style.subarray(i * 8, i * 8 + 4), i * 4); a.set(D.style.subarray(i * 8 + 4, i * 8 + 8), (n + i) * 4); } S.style = G.tex(n, 2, "rgba32f", { data: a }); }
  S.noiseN = G.tex(128, 128, "rgba8", { data: D.noiseN, d: 128, linear: true, repeat: true, mips: 6 }); S.noiseW = G.tex(128, 128, "rgba8", { data: D.noiseW, d: 128, linear: true, repeat: true, mips: 6 });
  S.sky = G.tex(J.sky.w, J.sky.h, "rgba16f", { data: D.sky, linear: true }); S.mats = G.ubo(160 * 24, 1); S.mats.data.set(D.mats); S.mats.up();
  // 烘好的光：每個頂點一份；空間裡的光點（牆裡面的點沒有意義，拿旁邊的補）
  S.light = G.list(D.light, 4, "rgba16f");
  { const I = D.volInfo, W = Math.max(I[0].n[0], I[1].n[0]), H = Math.max(I[0].n[1], I[1].n[1]), Z = I[0].n[2] + I[1].n[2], T = [0, 1, 2].map(() => new Float32Array(W * H * Z * 4)); let z0 = 0; S.vol = [];
    for (const g of I) {
      const [nx, ny, nz] = g.n, N = nx * ny * nz, v = D.vol.subarray(g.at * 16, (g.at + N) * 16), a = new Float32Array(N * 12); let ok = new Uint8Array(N); for (let i = 0; i < N; i++) { ok[i] = v[i * 16 + 12] < 0.3 ? 1 : 0; for (let k = 0; k < 12; k++) a[i * 12 + k] = v[i * 16 + k]; }
      for (let pass = 0; pass < 4; pass++) { const o2 = ok.slice(); for (let z = 0; z < nz; z++) for (let y = 0; y < ny; y++) for (let x = 0; x < nx; x++) { const i = (z * ny + y) * nx + x; if (ok[i]) continue; let n = 0; const s = new Float64Array(12); for (let q = 0; q < 27; q++) { const X = x + q % 3 - 1, Y = y + ((q / 3) | 0) % 3 - 1, K = z + ((q / 9) | 0) - 1; if (X < 0 || Y < 0 || K < 0 || X >= nx || Y >= ny || K >= nz) continue; const j = (K * ny + Y) * nx + X; if (!ok[j]) continue; n++; for (let k = 0; k < 12; k++) s[k] += a[j * 12 + k]; } if (n) { o2[i] = 1; for (let k = 0; k < 12; k++) a[i * 12 + k] = s[k] / n; } } ok = o2; }
      for (let z = 0; z < nz; z++) for (let y = 0; y < ny; y++) for (let x = 0; x < nx; x++) { const i = ((z * ny + y) * nx + x) * 12, o = (((z + z0) * H + y) * W + x) * 4; for (let c = 0; c < 3; c++) for (let k = 0; k < 4; k++) T[c][o + k] = a[i + k * 3 + c]; }
      S.vol.push([...g.lo, 1 / g.step], [nx, ny, nz, z0]); z0 += nz;
    }
    S.vol.push([1 / W, 1 / H, 1 / Z, 0]); S.volT = T.map((d) => G.tex(W, H, "rgba16f", { data: d, d: Z, linear: true })); }
  // 索引：每一種小形狀一份，編號＝第幾筆 × 間隔 + 第幾個角
  const ib = (n, stride, pat) => { const a = new Uint32Array(n * pat.length); for (let i = 0, k = 0; i < n; i++) for (const p of pat) a[k++] = i * stride + p; const b = gl.createBuffer(); gl.bindVertexArray(null); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, b); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, a, gl.STATIC_DRAW); return { b, per: pat.length }; };
  const most = (f) => Math.max(1, ...S.models.map(f)), pin = []; for (let k = 0; k < 8; k++) pin.push(k, 9 + k, 10 + k, k, 10 + k, k + 1); for (let k = 0; k < 8; k++) pin.push(k, k + 1, 18 + k, 9 + k, 26 + k, 10 + k);
  S.inst = gl.createBuffer(); S.vb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, S.vb); gl.bufferData(gl.ARRAY_BUFFER, D.vtx, gl.STATIC_DRAW); S.ib = gl.createBuffer(); gl.bindVertexArray(null); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, S.ib); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, D.idx, gl.STATIC_DRAW);
  const vao = (index, solid) => { const v = gl.createVertexArray(); gl.bindVertexArray(v); if (solid) { gl.bindBuffer(gl.ARRAY_BUFFER, S.vb); const at = (l, n, t, nm, o, int) => { gl.enableVertexAttribArray(l); if (int) gl.vertexAttribIPointer(l, n, t, 28, o); else gl.vertexAttribPointer(l, n, t, nm, 28, o); }; at(0, 3, gl.UNSIGNED_SHORT, true, 0); at(1, 1, gl.UNSIGNED_SHORT, false, 6, true); at(2, 2, gl.SHORT, true, 8); at(3, 4, gl.UNSIGNED_BYTE, true, 12); at(4, 4, gl.UNSIGNED_BYTE, false, 16, true); at(5, 4, gl.UNSIGNED_BYTE, true, 20); } gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, index); for (let k = 8; k < 13; k++) { gl.enableVertexAttribArray(k); gl.vertexAttribDivisor(k, 1); } gl.bindVertexArray(null); return v; };
  const K = (n, stride, pat) => { const q = ib(n, stride, pat); return { ...q, vao: vao(q.b, false) }; };
  S.shape = {
    leaf7: K(most((m) => m.leaf[0][1]), 8, [0, 5, 1, 0, 2, 5, 1, 5, 3, 5, 2, 4, 3, 5, 6, 5, 4, 6]), leaf13: K(most((m) => m.leaf[1][1]), 16, [0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 6, 0, 6, 7, 0, 7, 8, 0, 8, 9, 0, 9, 10, 0, 10, 11, 0, 11, 12, 0, 12, 1]),
    leaf2: K(most((m) => Math.max(m.leaf[0][1], m.leaf[1][1], m.leaf[2][1])), 4, [0, 1, 2, 0, 2, 3]), pinna: K(most((m) => m.leaf[2][1]), 64, pin), stem: K(most((m) => m.stem[1]), 4, [0, 1, 2, 0, 2, 3]),
    blade4: K(most((m) => m.blade[1]), 16, [0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 7, 4, 7, 6, 6, 7, 8]), blade2: K(most((m) => m.blade[1]), 16, [0, 1, 5, 0, 5, 4, 4, 5, 8]), blade1: K(most((m) => m.blade[1]), 16, [0, 1, 8]), fuzz: K(most((m) => m.fuzz[1]), 4, [0, 1, 2]), solid: { vao: vao(S.ib, true) },
  };
  // 每一件東西：外接球
  S.items = D.items; S.sph = new Float32Array(S.n * 4); S.model = new Uint16Array(S.n); S.scale = new Float32Array(S.n);
  for (let i = 0; i < S.n; i++) {
    const o = i * 20, x = D.items, m = J.models[x[o + 16]], c = [0, 1, 2].map((k) => (m.lo[k] + m.hi[k]) / 2), r = Math.hypot(...[0, 1, 2].map((k) => (m.hi[k] - m.lo[k]) / 2)), s = Math.max(Math.hypot(x[o], x[o + 4], x[o + 8]), Math.hypot(x[o + 1], x[o + 5], x[o + 9]), Math.hypot(x[o + 2], x[o + 6], x[o + 10]));
    for (let k = 0; k < 3; k++) S.sph[i * 4 + k] = x[o + k * 4] * c[0] + x[o + k * 4 + 1] * c[1] + x[o + k * 4 + 2] * c[2] + x[o + k * 4 + 3]; S.sph[i * 4 + 3] = r * s; S.model[i] = x[o + 16]; S.scale[i] = s;
  }
  for (const m of J.models) { m.windKind = m.limb[1] > 1 ? 2 : 0; }
  for (let i = 0; i < S.n; i++) { const m = J.models[S.model[i]]; if (S.items[i * 20 + 17] > 0 && !m.windKind) m.windKind = 1; }
  // 天空光的球諧係數
  const L = new Float64Array(27), px = D.sky, w = J.sky.w, h = J.sky.h; let ws = 0;
  for (let y = 0; y < h; y += 2) { const th = Math.PI * (y + 0.5) / h, st = Math.sin(th), Y = Math.cos(th); for (let x = 0; x < w; x += 2) { const ph = 2 * Math.PI * ((x + 0.5) / w - 0.5), X = Math.sin(ph) * st, Z = -Math.cos(ph) * st, da = st, b = [0.282095, 0.488603 * Y, 0.488603 * Z, 0.488603 * X, 1.092548 * X * Y, 1.092548 * Y * Z, 0.315392 * (3 * Z * Z - 1), 1.092548 * X * Z, 0.546274 * (X * X - Y * Y)], o = (y * w + x) * 4; ws += da; for (let k = 0; k < 9; k++) for (let c = 0; c < 3; c++) L[k * 3 + c] += px[o + c] * b[k] * da; } }
  const q = [0.886227, 1.023328, 1.023328, 1.023328, 0.858086, 0.858086, 0.247708, 0.858086, 0.429043]; S.sh = q.map((e, k) => [0, 1, 2].map((c) => L[k * 3 + c] * (4 * Math.PI / ws) * e));
  return S;
}
