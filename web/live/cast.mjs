// 人、馬、布、頭髮：每一刻的姿勢在 WASM 算（engine/live/cast.cpp），這裡搬進顯示卡、展開髮絲、畫出來
import { turned } from "./math.mjs";
const PW = 2048, OWN = [1, 2, 3, 4, 6, 8, 9, 12, 16, 17, 19];                // 自己有一個程式的材質；其他（一般、皮革、金屬、蹄、睫毛…）共用第 0 個。和 engine/live/source.h 的 castGroup 一樣
const groupOf = (mats, i) => { const k = mats[i * 24 + 20]; return k === 5 ? 4 : k === 18 ? (mats[i * 24 + 15] > 0 ? 19 : 18) : OWN.includes(k) ? k : 0; };

const give = (X, kind, b) => { const p = X.alloc(b.byteLength); new Uint8Array(X.memory.buffer).set(b, p); const ok = X.cast_load(kind, p, b.byteLength); X.release(p); if (!ok) throw new Error("人物的資料解不開"); };
const cameraOf = (X) => (t) => { const v = new Float32Array(X.memory.buffer, X.cast_camera(t), 12), at = turned([v[0], v[1], v[2]], [v[3], v[4], v[5], v[6]]); return { ...at, fov: v[7], lens: v[8], focus: v[9], exposure: v[10], shot: v[11] }; };
export const makeTrack = (X, pieces) => { for (const [k, b] of pieces) give(X, k, b); return cameraOf(X); };      // 沒有人物的場景：只有電影的鏡頭

// pieces：[種類 0 時間軸／1 表面／2 頭髮, 位元組]，照次序；mats、castMat：材質總表、人物的從第幾筆開始；rest：解一塊歇一下，畫面才不會停住
export async function makeCast(G, { pieces, mats, castMat }, X, Q, rest = async () => {}) {
  if (!pieces.length) return null;
  const gl = G.gl, mem = () => X.memory.buffer, C = { has: true, t: null, now: 0 };
  for (const [kind, b] of pieces) { give(X, kind, b); await rest(); }
  const mp = X.cast_build(castMat), H = new Float32Array(mem(), mp, 16).slice(), [fps, frames, nb, nP, nH, nA, nS, nv, ni, nm, ng, nr, gk, gr, gs] = H, T = new Float32Array(mem(), mp + 64, nP * 10 + nH * 15 + nS * 2).slice(); C.seconds = (frames - 1) / fps;
  const str = (p) => { const u = new Uint8Array(mem()); let e = p; while (u[e]) e++; return new TextDecoder().decode(u.slice(p, e)); };
  C.parts = Array.from({ length: nP }, (_, i) => { const r = T.subarray(i * 10, i * 10 + 10); return { first: r[0], n: r[1], i0: r[2], ni: r[3], moving: r[4], move: r[5], mat: r[6], cloth: r[7], actor: r[8], back: r[9], runs: [] }; });
  C.hairs = Array.from({ length: nH }, (_, i) => { const r = T.subarray(nP * 10 + i * 15); return { mat: r[0], mat2: r[1], pts: r[2], segs: r[3], bone: r[4], clump: r[5], wave: r[6], width: r[7], taper: r[8], guide: r[9], root: r[10], guides: r[11], count: r[12], actor: r[13], lit: r[14] }; });
  C.shots = Array.from({ length: nS }, (_, i) => ({ name: str(X.cast_name(0, i)), from: T[nP * 10 + nH * 15 + i * 2], to: T[nP * 10 + nH * 15 + i * 2 + 1] })); C.actors = Array.from({ length: nA }, (_, i) => str(X.cast_name(1, i)));
  // 三角形照材質分堆：同一種的一起畫
  const vb = new Uint8Array(mem(), X.cast_vtx(), nv * 48), ib = new Uint32Array(mem(), X.cast_idx(), ni), out = new Uint32Array(ni), kinds = new Set(); let w = 0;
  for (const p of C.parts) { const b = {}; for (let i = p.i0; i < p.i0 + p.ni; i += 3) { const m = p.mat + vb[ib[i] * 48 + 20], k = groupOf(mats, m); (b[k] = b[k] || []).push(ib[i], ib[i + 1], ib[i + 2]); if (!p.cloth && mats[m * 24 + 21] & 1) b[k].shut = true; } p.i0 = w; for (const [k, a] of Object.entries(b)) { out.set(a, w); p.runs.push({ k: +k, at: w, n: a.length, shut: a.shut }); kinds.add(+k); w += a.length; } } C.kinds = [...kinds]; C.tris = w / 3;
  C.vao = gl.createVertexArray(); gl.bindVertexArray(C.vao); gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, vb, gl.STATIC_DRAW); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, out, gl.STATIC_DRAW);
  for (const [l, n, t, norm, o, int] of [[0, 3, gl.FLOAT, false, 0], [1, 2, gl.SHORT, true, 12], [2, 4, gl.UNSIGNED_BYTE, true, 16], [3, 4, gl.UNSIGNED_BYTE, false, 20, 1], [4, 2, gl.FLOAT, false, 24], [5, 4, gl.UNSIGNED_SHORT, false, 32, 1], [6, 4, gl.UNSIGNED_BYTE, false, 40], [7, 1, gl.UNSIGNED_BYTE, true, 44]]) { gl.enableVertexAttribArray(l); if (int) gl.vertexAttribIPointer(l, n, t, 48, o); else gl.vertexAttribPointer(l, n, t, norm, 48, o); } gl.bindVertexArray(null);
  const rows = (n, w) => Math.max(1, Math.ceil(n / w)), two = (f) => [f(), f()], bh = rows(nb, 256), mh = rows(nm, 1024), gh = rows(ng, 2048);
  C.bone = two(() => G.tex(768, bh, "rgba32f")); C.move = two(() => G.tex(1024, mh, "rgba32ui")); C.guide = G.tex(2048, gh, "rgba32f"); { const a = new Float32Array(1024 * rows(nr, 1024) * 4); if (nr) a.set(new Float32Array(mem(), X.cast_root(), nr * 4)); C.root = G.tex(1024, rows(nr, 1024), "rgba32f", { data: a }); }
  // 身上的光：係數不變，每一刻只換十幾個顏色，乘出來的結果存在 lit（一點一格）
  const lh = rows(gr, 2048), gt = gr * gk / 4, gkh = rows(gt, 2048); { const a = new Int16Array(2048 * gkh * 4); if (gt) a.set(new Int16Array(mem(), X.cast_glow(), gt * 4)); C.glow = G.tex(2048, gkh, "rgba16i", { data: a }); } C.lit = G.tex(2048, lh, "rgba16f"); C.litF = G.fbo([C.lit]);
  C.light = (P) => { if (C.litAt === C.t) return; C.litAt = C.t; G.to(C.litF); gl.viewport(0, 0, 2048, lh); gl.disable(gl.DEPTH_TEST); P.use().bind("tGlow", C.glow).set("uGN", gk, gr, gs, 0); if (gk) gl.uniform4fv(P.u.uGlow.l, new Float32Array(mem(), X.cast_light(C.t), gk * 4)); G.full(); };
  // 髮絲：先全部擲好（次序是亂的），每一格依遠近只用前面一部分
  let sn = 0, row = 0; const all = []; for (const [i, h] of C.hairs.entries()) { h.max = Math.min(h.count, Q.hairMax); const p = X.cast_roll(i, h.max); all.push(new Uint32Array(mem(), p, h.max * 16).slice()); h.per = Math.floor(PW / (h.segs + 1)); h.at = sn; h.row = row; sn += h.max; row += rows(h.max, h.per); h.n = h.from = 0; h.w = h.width; }
  if (nH) { const a = new Uint32Array(2048 * rows(sn, 512) * 4); let k = 0; for (const x of all) { a.set(x, k); k += x.length; } C.strand = G.tex(2048, rows(sn, 512), "rgba32ui", { data: a }); C.pts = two(() => G.tex(PW, row, "rgba32f")); C.ptsF = C.pts.map((t) => G.fbo([t])); }
  const up = (tex, f, ty, w, h, arr) => { gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, tex.t); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, w, h, f, ty, arr); };
  // 換到時間 t 的樣子。jump：換鏡頭或拖時間軸，不要算移動量
  C.pose = (t, jump = false) => {
    if (t === C.t && !jump) { if (C.still) return false; C.still = true; C.prev = C.now; return false; } const same = t === C.t; C.still = same; if (!same) { C.t = t; C.now ^= 1; X.cast_pose(t); const n = C.now;
      up(C.bone[n], gl.RGBA, gl.FLOAT, 768, bh, new Float32Array(mem(), X.cast_bones(), 768 * bh * 4)); const put = (tex, f, ty, w, h, n, ptr, T) => { const full = Math.floor(n / w); if (full) up(tex, f, ty, w, full, new T(mem(), ptr, w * full * 4)); const rest = n - w * full; if (rest) { gl.bindTexture(gl.TEXTURE_2D, tex.t); gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, full, rest, 1, f, ty, new T(mem(), ptr + w * full * 16, rest * 4)); } };
      if (nm) put(C.move[n], gl.RGBA_INTEGER, gl.UNSIGNED_INT, 1024, mh, nm, X.cast_moved(), Uint32Array); if (ng) put(C.guide, gl.RGBA, gl.FLOAT, 2048, gh, ng, X.cast_guides(), Float32Array); }
    C.prev = jump || C.prev === undefined ? C.now : C.now ^ 1; C.heads = C.actors.map((_, a) => [...new Float32Array(mem(), X.cast_head(a), 3)]); return true;
  };
  // 這一格要畫幾根：越遠越少、每根越寬，蓋住的面積不變
  C.lod = (eye, ppm) => { let ch = false; for (const h of C.hairs) { const p = C.heads[h.actor], d = Math.max(0.3, Math.hypot(p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]) - 0.3), px = h.width * ppm / d, n = Math.round(Math.min(h.max, Math.max(Q.hairMin, h.count * Math.min(1, px / Q.hairPx))) / 64) * 64 || h.max; if (Math.abs(n - h.n) > h.n * 0.06 || !h.n) { h.n = Math.min(n, h.max); ch = true; } h.w = h.width * h.count / h.n; } return ch; };
  // 停下來細修的第幾次：每次換下一批髮絲，疊起來就等於擲好的全部都畫了（少少幾根加寬的，看起來像稻草）
  C.turn = (k) => { let ch = false; C.all = k > 0; for (const h of C.hairs) { const a = h.n < h.max ? k * h.n % h.max : 0; if (a !== h.from) { h.from = a; ch = true; } } return ch; };
  const hu = (P, h) => P.set("uH0", h.pts, h.segs, h.per, h.row).set("uH1", h.guide, h.root, h.at, h.bone).set("uH2", h.clump, h.wave, h.from, h.max);
  C.points = (P) => { if (!C.hairs.length || C.all && C.allAt === C.t) return; C.allAt = C.all ? C.t : null; G.to(C.ptsF[C.now]); gl.disable(gl.DEPTH_TEST); P.use().bind("tStrand", C.strand).bind("tGuide", C.guide).bind("tRoot", C.root).bind("tBone", C.bone[C.now]); for (const h of C.hairs) { hu(P, h); gl.viewport(0, h.row, h.per * (h.segs + 1), rows(C.all ? h.max : h.n, h.per)); G.full(); } };
  C.mesh = (progs) => { const at = new Float32Array(mem(), X.cast_roots(), nA * 8); gl.bindVertexArray(C.vao); for (const p of C.parts) for (const r of p.runs) { const P = progs(r.k, r); if (!P) continue; P.use().set("uPart", p.first, p.moving, p.move, p.cloth).set("uMat", p.mat).bind("tBone", C.bone[C.now]).bind("tMove", C.move[C.now]).bind("tBone0", C.bone[C.prev]).bind("tMove0", C.move[C.prev]).bind("tLit", C.lit).set("uBack", p.back, at[p.actor * 8], at[p.actor * 8 + 2]); gl.drawElements(gl.TRIANGLES, r.n, gl.UNSIGNED_INT, r.at * 4); } gl.bindVertexArray(null); };
  const none = gl.createVertexArray(); C.strands = (P, most = 1e9, minW = 0) => { gl.bindVertexArray(none); for (const h of C.hairs) { const n = Math.min(h.n, most); hu(P.use(), h).set("uH3", Math.max(minW, h.w * h.n / n), h.taper, h.mat, h.mat2).bind("tPts", C.pts[C.now]).bind("tPts0", C.pts[C.prev]).bind("tStrand", C.strand).bind("tLit", C.lit).set("uLitAt", h.lit); gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, (h.segs + 1) * 2, n); } };
  C.box = (ax) => new Float32Array(mem(), X.cast_box(...ax[0], ...ax[1], ...ax[2]), 6);
  C.where = (a) => { const r = new Float32Array(mem(), X.cast_roots() + a * 32, 8), f = turned([0, 0, 0], [r[3], r[4], r[5], r[6]]).F; return { at: [r[0], r[1], r[2]], yaw: Math.atan2(-f[0], -f[2]), head: C.heads[a] }; };      // 第 a 個角色站在哪、面向哪（0＝−Z）、頭在哪
  C.camera = cameraOf(X);
  return C;
}
