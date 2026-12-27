// 場景資料 → 顯示卡，還有每一格「哪些小叢要畫」：真正的決定在 engine/live/live.cpp（WASM），這裡只負責搬資料和下繪製指令
const SHAPES = ["solid", "leaf7", "leaf13", "pinna", "leaf2", "leaf1", "stem", "blade4", "blade2", "blade1", "fuzz"], TRI = { leaf7: 6, leaf13: 12, pinna: 32, leaf2: 2, leaf1: 1, stem: 2, blade4: 7, blade2: 3, blade1: 1, fuzz: 1 }, PACK = 128, WIND = 32;
export const REC = { leaf7: "leaf", leaf13: "leaf", pinna: "leaf", leaf2: "leaf", leaf1: "leaf", stem: "stem", blade4: "blade", blade2: "blade", blade1: "blade", fuzz: "fuzz" };

// 開一份 WASM（背景執行緒也用這個函式：它的原始碼會整段搬過去，所以裡面不能用到外面的東西）
export async function openWasm(mod) {
  const imp = {}; for (const i of WebAssembly.Module.imports(mod)) (imp[i.module] = imp[i.module] || {})[i.name] = i.name === "proc_exit" ? (c) => { throw new Error("WASM 結束 " + c); } : () => 0;
  const x = (await WebAssembly.instantiate(mod, imp)).exports; if (x._initialize) x._initialize(); return x;
}
// D：排好的陣列（load.mjs 給的）；slot：放在 WASM 的哪一格（0 或 1，兩份場景輪流用）；rest：搬一塊歇一下，畫面才不會停住
export async function makeLive(G, D, X, slot = 0, rest = async () => {}) {
  const gl = G.gl, J = D.scene, S = { json: J, X, slot, tex: {}, bufs: [], vaos: [] }, u8 = () => new Uint8Array(X.memory.buffer), put = (k, a) => { const p = X.alloc(a.byteLength); u8().set(new Uint8Array(a.buffer, a.byteOffset, a.byteLength), p); X.load(slot, k, p, a.byteLength); X.release(p); };
  put(0, D.cl); put(1, D.models); put(2, D.items); put(3, D.groups); S.nItems = D.items.byteLength / 96; await rest();
  for (const k of ["leaf", "stem", "blade", "fuzz"]) { S.tex[k] = G.list(D[k]); await rest(); }
  { const n = S.nItems, a = new Float32Array(2048 * Math.ceil(n / 512) * 4); a.set(D.recs); S.item = G.tex(2048, Math.ceil(n / 512), "rgba32f", { data: a }); await rest(); }
  { const n = D.limb.length / 4; S.limb = G.tex(n, 1, "rgba32f", { data: D.limb }); }
  { const n = D.style.length / 8, h = Math.ceil(n / 1024), a = new Float32Array(1024 * h * 2 * 4); for (let i = 0; i < n; i++) { const x = i & 1023, y = (i >> 10) * 2; a.set(D.style.subarray(i * 8, i * 8 + 4), (y * 1024 + x) * 4); a.set(D.style.subarray(i * 8 + 4, i * 8 + 8), ((y + 1) * 1024 + x) * 4); } S.style = G.tex(1024, h * 2, "rgba32f", { data: a }); }
  [S.noiseN, S.noiseW] = G.noise();
  S.sky = G.tex(J.sky.w, J.sky.h, "rgb9e5", { data: D.sky, linear: true }); S.skyA = G.tex(J.sky.w, J.sky.h, "r8", { data: D.skyA, linear: true }); G.mats = G.mats || G.ubo(Math.max(160 * 24, D.mats.length), 1); G.mats.data.set(D.mats.subarray(0, G.mats.data.length)); G.mats.up();
  S.windT = G.tex(WIND, WIND, "rg16f", { linear: true }); const ws = 2.8, wl = [0, 1].map((i) => Math.round((J.vol[0].lo[i] + (J.vol[0].n[i * 2] - 1) * J.vol[0].step / 2) / ws) * ws - ws * WIND / 2);      // 以走得到的範圍為中心
  S.windU = [wl[0], wl[1], 1 / (ws * WIND), 1 / WIND]; const w = J.wind;
  S.wind = (t) => { const p = X.wind(w[0], w[2], w[3], w[4], w[5], wl[0], wl[1], ws, t); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, S.windT.t); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, WIND, WIND, gl.RG, gl.FLOAT, new Float32Array(X.memory.buffer, p, WIND * WIND * 2)); };
  // 烘好的光：每個頂點一份；空間裡的光點分密的和疏的兩層，上下疊在同一塊 3D 貼圖裡，旁邊一張記每一格的地面多高
  S.light = G.list(D.light, 1, "rgb9e5"); { const n = J.vol[0].n[0] * J.vol[0].n[2]; let s = 0; for (let i = 0; i < n; i++) s += D.floor[i]; S.ground = s / n; }
  { const I = J.vol, W = Math.max(I[0].n[0], I[1].n[0]), H = Math.max(I[0].n[1], I[1].n[1]), Z = I[0].n[2] + I[1].n[2], T = [0, 1, 2].map(() => new Float32Array(W * H * Z * 4)), F = new Float32Array(W * Z * 2), O = new Float32Array(W * H * Z * 2); let z0 = 0, p = 0, q = 0; S.vol = [];
    for (const g of I) {
      const [nx, ny, nz] = g.n; for (let z = 0; z < nz; z++) { for (let x = 0; x < nx; x++) F[((z + z0) * W + x) * 2] = D.floor[q++]; for (let y = 0; y < ny; y++) for (let x = 0; x < nx; x++) { const o = (((z + z0) * H + y) * W + x) * 4; O[o / 2] = D.haze[p / 12]; for (let c = 0; c < 3; c++) for (let k = 0; k < 4; k++) T[c][o + k] = D.vol[p++]; } }
      S.vol.push([...g.lo, 1 / g.step, z0], [nx, ny, nz, 0], [1 / g.up[0], 1 / Math.log2(g.up[1]), g.up[2], 0]); z0 += nz;
    }
    S.vol.push([1 / W, 1 / H, 1 / Z, 0]); S.volT = T.map((d) => G.tex(W, H, "rgba16f", { data: d, d: Z, linear: true })); S.volS = G.tex(W, H, "rg16f", { data: O, d: Z, linear: true }); S.floor = G.tex(W, Z, "rg16f", { data: F, linear: true }); }
  await rest();
  // 每一種小形狀一份索引：編號＝叢裡第幾筆 × 間隔 + 第幾個角
  const pin = []; for (let k = 0; k < 8; k++) pin.push(k, 9 + k, 10 + k, k, 10 + k, k + 1); for (let k = 0; k < 8; k++) pin.push(k, k + 1, 18 + k, 9 + k, 26 + k, 10 + k);
  const P = { leaf7: [8, [0, 5, 1, 0, 2, 5, 1, 5, 3, 5, 2, 4, 3, 5, 6, 5, 4, 6]], leaf13: [16, [0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 6, 0, 6, 7, 0, 7, 8, 0, 8, 9, 0, 9, 10, 0, 10, 11, 0, 11, 12, 0, 12, 1]], leaf2: [4, [0, 1, 2, 0, 2, 3]], leaf1: [4, [0, 1, 2]], pinna: [64, pin], stem: [4, [0, 1, 2, 0, 2, 3]], blade4: [16, [0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4, 4, 5, 7, 4, 7, 6, 6, 7, 8]], blade2: [16, [0, 1, 5, 0, 5, 4, 4, 5, 8]], blade1: [16, [0, 1, 8]], fuzz: [4, [0, 1, 2]] };
  S.vb = gl.createBuffer(); S.bufs.push(S.vb); gl.bindBuffer(gl.ARRAY_BUFFER, S.vb); gl.bufferData(gl.ARRAY_BUFFER, D.vtx, gl.STATIC_DRAW); await rest(); const ibuf = (a) => { const b = gl.createBuffer(); S.bufs.push(b); gl.bindVertexArray(null); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, b); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, a, gl.STATIC_DRAW); return b; };
  const vao = (index, solid) => { const v = gl.createVertexArray(); S.vaos.push(v); gl.bindVertexArray(v); if (solid) { gl.bindBuffer(gl.ARRAY_BUFFER, S.vb); const at = (l, n, t, nm, o, int) => { gl.enableVertexAttribArray(l); if (int) gl.vertexAttribIPointer(l, n, t, 20, o); else gl.vertexAttribPointer(l, n, t, nm, 20, o); }; at(0, 3, gl.UNSIGNED_SHORT, true, 0); at(1, 1, gl.UNSIGNED_SHORT, false, 6, true); at(2, 2, gl.SHORT, true, 8); at(3, 4, gl.UNSIGNED_BYTE, true, 12); at(4, 4, gl.UNSIGNED_BYTE, false, 16, true); } gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, index); for (const k of [8, 9]) { gl.enableVertexAttribArray(k); gl.vertexAttribDivisor(k, 1); } gl.bindVertexArray(null); return v; };
  S.shape = { solid: { vao: vao(ibuf(D.idx), true) } }; for (const [k, [st, pat]] of Object.entries(P)) { const a = new Uint16Array(PACK * pat.length); for (let i = 0, q = 0; i < PACK; i++) for (const p of pat) a[q++] = i * st + p; S.shape[k] = { vao: vao(ibuf(a), false), per: pat.length }; }
  // 一個視角：鏡頭是一個，太陽的影子圖是另一個
  S.makeView = (view) => {
    const V = { S, bufs: [0, 1, 2].map(() => { const b = gl.createBuffer(); S.bufs.push(b); return { b, cap: 0 }; }), k: 0, buf: null, draws: new Uint32Array(0), n: 0, tris: 0, seen: 0 }, X1 = slot, X2 = view;
    V.cull = (pl, eye, ppm, q, bit, soft = 0, occ = null) => {
      const p = X.view(), f = new Float32Array(X.memory.buffer, p, 63), u = new Uint32Array(X.memory.buffer, p, 63); pl.forEach((a, i) => f.set(a, i * 4)); if (eye) f.set(eye, 24); f[27] = ppm; u[28] = eye ? 0 : 1; u[29] = bit; u[30] = pl.length; u[31] = occ && occ.turn ? 1 : 0; f.set([q.leafPx, q.leafNear, q.pinnaNear, q.leafTri, q.bladePx, q.blade2, q.blade4, q.stemPx, q.stemTol, q.minPx, soft], 32); u[62] = occ ? 1 : 0; if (occ) { f.set(occ.vp, 43); f[59] = occ.px; f[60] = occ.py; f[61] = occ.move; }
      const n = X.cull(X1, X2); V.draws = new Uint32Array(X.memory.buffer, X.draws(X1, X2), n * 8).slice(); V.n = X.ninst(X1, X2); V.tris = X.tris(X1, X2); V.seen = X.seen(X1, X2);
      const B = V.bufs[V.k = (V.k + 1) % 3]; V.buf = B.b; gl.bindBuffer(gl.ARRAY_BUFFER, B.b); const bytes = V.n * 32; if (bytes > B.cap) { B.cap = Math.ceil(bytes * 1.3); gl.bufferData(gl.ARRAY_BUFFER, B.cap, gl.DYNAMIC_DRAW); } if (bytes) gl.bufferSubData(gl.ARRAY_BUFFER, 0, new Uint8Array(X.memory.buffer, X.insts(X1, X2), bytes));
    };
    V.count = () => { const o = {}, d = V.draws; for (let i = 0; i < d.length; i += 8) { const k = SHAPES[d[i]], q = o[k] = o[k] || [0, 0]; q[0] += k === "solid" ? d[i + 5] / 3 * d[i + 3] : d[i + 1] * d[i + 3] * TRI[k]; q[1]++; } return o; };      // 送進顯示卡的三角形（含縮成零的）、幾次繪製
    // 切成小份：每份最多這麼多個三角形（一口氣送太多，手機會以為顯示卡當了）
    V.split = (most) => { const d = V.draws, o = []; for (let i = 0; i < d.length; i += 8) { const k = SHAPES[d[i]], tri = k === "solid" ? d[i + 5] / 3 : d[i + 1] * TRI[k], n = Math.max(1, Math.floor(most / tri)); for (let a = 0; a < d[i + 3]; a += n) { const c = Math.min(n, d[i + 3] - a); o.push({ d: [d[i], d[i + 1], d[i + 2] + a, c, d[i + 4], d[i + 5], d[i + 6], d[i + 7]], tri: tri * c }); } } V.draws = new Uint32Array(o.flatMap((x) => x.d)); return o.map((x) => x.tri); };
    // progs(形狀, 材質種類)：用哪個程式畫；回傳 null 就跳過
    V.draw = (progs, from = 0, to = 1e9) => {
      const d = V.draws; let last = null; gl.activeTexture(gl.TEXTURE0);
      for (let i = from * 8; i < Math.min(d.length, to * 8); i += 8) {
        const sh = SHAPES[d[i]], P = progs(sh, d[i + 6]); if (!P) continue; const q = S.shape[sh];
        if (P !== last) { P.use().set("uWind", ...S.windU).bind("tItem", S.item).bind("tLimb", S.limb).bind("tWind", S.windT).bind("tStyle", S.style).bind("tN", S.noiseN).bind("tW", S.noiseW).bind("tLight", S.light).bind("tVR", S.volT[0]).bind("tVG", S.volT[1]).bind("tVB", S.volT[2]).bind("tFloor", S.floor); if (P.more) P.more(P); if (REC[sh]) P.bind("tRec", S.tex[REC[sh]]); last = P; }
        gl.bindVertexArray(q.vao); gl.bindBuffer(gl.ARRAY_BUFFER, V.buf); gl.vertexAttribIPointer(8, 4, gl.UNSIGNED_INT, 32, d[i + 2] * 32); gl.vertexAttribPointer(9, 4, gl.FLOAT, false, 32, d[i + 2] * 32 + 16);
        if (sh === "solid") gl.drawElementsInstanced(gl.TRIANGLES, d[i + 5], gl.UNSIGNED_INT, d[i + 4] * 4, d[i + 3]); else gl.drawElementsInstanced(gl.TRIANGLES, d[i + 1] * q.per, gl.UNSIGNED_SHORT, 0, d[i + 3]);
      }
    };
    return V;
  };
  S.free = () => { X.unload(slot); for (const b of S.bufs) gl.deleteBuffer(b); for (const v of S.vaos) gl.deleteVertexArray(v); G.drop(Object.values(S.tex), S.item, S.limb, S.style, S.sky, S.skyA, S.windT, S.light, S.volT, S.volS, S.floor); };      // 換上比較細的那一份之後，舊的要自己收
  return S;
}
