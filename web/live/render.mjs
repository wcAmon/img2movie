// 一格畫面：影子圖（只畫一次）→ 每個像素看到什麼 → 遮蔽、霧 → 光照 → 時間累積 → 泛光、底片
import { sub, dot, cross, norm, mul, inv, viewOf, persp, planes, halton, DEG } from "./math.mjs";

export const QUALITY = {
  high: { leafPx: 6, leafNear: 16, pinnaNear: 34, leafTri: 9, bladePx: 1.3, blade4: 60, blade2: 22, stemPx: 0.35, stemTol: 0.6, minPx: 3, shadow: 4096, fogDiv: 4, fogN: 16 },
  low: { leafPx: 7.5, leafNear: 24, pinnaNear: 44, leafTri: 11, bladePx: 1.7, blade4: 90, blade2: 30, stemPx: 0.5, stemTol: 0.8, minPx: 4, shadow: 2048, fogDiv: 4, fogN: 10 },
};
export function makeRenderer(G, S, qname, debug = 0) {                      // debug：1 只看顏色、4 只看漫射光、5 只看反光（和電影版的 RenderOpt::debug 同一套編號）
  const gl = G.gl, Q = { ...QUALITY[qname] }, J = S.json, R = { Q, stats: {}, frame: 0, shadowBox: { c: [0, 2, -7], h: 30, z: 45 } }, NOISE = debug ? { DBG: debug } : {};
  const P = { solid: {}, solidS: G.program("solid.vert.glsl", "none.frag.glsl", { SHADOW: 1 }), plant: {}, plantS: {} };
  for (const k of [0, 1, 2, 3]) P.solid[k] = G.program("solid.vert.glsl", "solid.frag.glsl", { KIND: k, ...NOISE });
  for (const [k, d] of Object.entries({ leaf7: "LEAF7", leaf13: "LEAF13", leaf2: "LEAF2", leaf1: "LEAF1", pinna: "PINNA", stem: "STEM", blade: "BLADE", fuzz: "FUZZ" })) { P.plant[k] = G.program("plant.vert.glsl", "plant.frag.glsl", { [d]: 1, ...NOISE }); P.plantS[k] = G.program("plant.vert.glsl", "none.frag.glsl", { [d]: 1, SHADOW: 1 }); }
  const F = (n, d) => G.program("full.vert.glsl", n, d); P.ao = F("ao.frag.glsl"); P.far = F("far.frag.glsl"); P.fog = F("fog.frag.glsl", { FOG_DIV: Q.fogDiv.toFixed(1), FOG_N: Q.fogN, NV: "1.25" }); P.light = F("light.frag.glsl", NOISE); P.taa = F("taa.frag.glsl"); P.down = F("down.frag.glsl"); P.up = F("up.frag.glsl"); P.post = F("post.frag.glsl", NOISE);
  R.programs = () => [P.solidS, ...Object.values(P.solid), ...Object.values(P.plant), ...Object.values(P.plantS), P.far, P.ao, P.fog, P.light, P.taa, P.down, P.up, P.post];
  const U = G.ubo(16 * 4 + 4 * 28, 0), D = U.data, at = { VP: 0, prev: 16, inv: 32, sunVP: 48, cam: 64, eye: 68, sun: 72, sunE: 76, avg: 80, fogA: 84, fogB: 88, fogC: 92, res: 96, misc: 100, jit: 104, shadow: 108, sh: 112, vol: 148 };
  const cmp = gl.createSampler(); for (const [k, v] of [[gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE], [gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL], [gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.samplerParameteri(cmp, k, v);
  const near = gl.createSampler(); for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.samplerParameteri(near, k, v);
  const view = R.view = S.makeView(0), sunView = S.makeView(1), fog = J.fog;
  D.set([...J.sky.sunDir, J.sky.sunSize * DEG], at.sun); D.set([...J.sky.sunE, 0], at.sunE); D.set([...J.sky.avg, 0], at.avg); D.set([fog[0], fog[1], fog[2], fog[3]], at.fogA); D.set([fog[4], fog[5], fog[6], fog[7]], at.fogB); S.vol.forEach((c, i) => D.set(c, at.vol + i * 4));
  // ── 太陽的影子圖 ──
  const sun = norm(J.sky.sunDir), sx = norm(cross([0, 1, 0], sun)), sy = cross(sun, sx), box = R.shadowBox;
  { const c = box.c, h = box.h, z = box.z, M = new Float32Array([sx[0] / (2 * h), sy[0] / (2 * h), -sun[0] / (2 * z), 0, sx[1] / (2 * h), sy[1] / (2 * h), -sun[1] / (2 * z), 0, sx[2] / (2 * h), sy[2] / (2 * h), -sun[2] / (2 * z), 0, 0.5 - dot(sx, c) / (2 * h), 0.5 - dot(sy, c) / (2 * h), 0.5 + dot(sun, c) / (2 * z), 1]); D.set(M, at.sunVP); D.set([2 * h / Q.shadow, Q.shadow, 2 * z, 0], at.shadow); }
  R.shadow = G.tex(Q.shadow, Q.shadow, "d24"); const shF = G.fbo([], R.shadow);
  const pick = (T, SO) => (sh, mk) => R.skip && SO === "g" && R.skip.has(sh) ? null : sh === "solid" ? (SO === "s" ? P.solidS : P.solid[mk <= 3 ? mk : 0]) : T[sh.startsWith("blade") ? "blade" : sh];
  // 太陽的影子圖：太陽不動，所以進場時畫一次。每呼叫一次畫一小份，回傳完成幾成
  let job = null; R.shadowStep = (t, most = 250000) => {
    const c = box.c, pl = [[...sx, box.h - dot(sx, c)], [...sx.map((x) => -x), box.h + dot(sx, c)], [...sy, box.h - dot(sy, c)], [...sy.map((x) => -x), box.h + dot(sy, c)]];
    D[at.cam + 3] = t; U.up(); if (!job) { S.wind(t); sunView.cull(pl, null, Q.shadow / (2 * box.h), { leafPx: 3.5, leafNear: 1e9, pinnaNear: 1e9, leafTri: 1e9, bladePx: 0.9, stemPx: 0.15, stemTol: 1, blade4: 1e9, blade2: 12, minPx: 1 }, 2, 0.03); R.stats.shadowTris = sunView.tris; job = { tri: sunView.split(most), at: 0 }; }
    G.to(shF); gl.enable(gl.DEPTH_TEST); gl.depthMask(true); gl.depthFunc(gl.LESS); gl.disable(gl.CULL_FACE); gl.colorMask(false, false, false, false); if (!job.at) gl.clear(gl.DEPTH_BUFFER_BIT); let e = job.at, n = 0; while (e < job.tri.length && (e === job.at || n + job.tri[e] <= most)) n += job.tri[e++]; gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(1.5, 2); sunView.draw(pick(P.plantS, "s"), job.at, e); job.at = e; gl.disable(gl.POLYGON_OFFSET_FILL); gl.colorMask(true, true, true, true); return job.at / job.tri.length;
  };
  // ── 跟著解析度的畫布 ──
  let W = 0, H = 0, T = null;
  R.resize = (w, h) => {
    if (T) { for (const x of [T.A, T.N, T.E, T.V, T.Z, T.ao, T.fog, T.hdr, ...T.h, T.far, ...T.bl.map((b) => b.x)]) gl.deleteTexture(x.t); for (const x of [T.gF, T.farF, T.aoF, T.fogF, T.hdrF, ...T.hF, ...T.bl.map((b) => b.f)]) gl.deleteFramebuffer(x.f); }      // 換大小時舊的要自己收，不能等瀏覽器
    W = w; H = h; const t = (f, a = w, b = h, l = false) => G.tex(a, b, f, { linear: l }); T = { A: t("rgba8"), N: t("rgb10a2"), E: t("r11f"), V: t("rg16f"), Z: t("d24"), ao: t("r8", w >> 1, h >> 1, true), fog: t("rgba16f", Math.ceil(w / Q.fogDiv), Math.ceil(h / Q.fogDiv), true), hdr: t("rgba16f", w, h, true), h: [t("rgba16f", w, h, true), t("rgba16f", w, h, true)], bl: [] };
    T.gF = G.fbo([T.A, T.N, T.E, T.V], T.Z); T.far = t("rgba8", Math.ceil(w / 8), Math.ceil(h / 8)); T.farF = G.fbo([T.far]); occ = null; for (const q of ring) { if (q.sync) gl.deleteSync(q.sync); q.sync = null; } T.aoF = G.fbo([T.ao]); T.fogF = G.fbo([T.fog]); T.hdrF = G.fbo([T.hdr]); T.hF = T.h.map((x) => G.fbo([x])); for (let k = 0, a = w >> 1, b = h >> 1; k < 6 && a > 4 && b > 4; k++, a >>= 1, b >>= 1) { const x = t("r11f", a, b, true); T.bl.push({ x, f: G.fbo([x]) }); } R.age = 0; R.tex = T;
  };
  // ── 上一兩格的深度讀回來（不等顯示卡：好了才拿）──
  const ring = [0, 1, 2].map(() => ({ b: gl.createBuffer(), n: 0, sync: null })); let occ = null, occPtr = 0, occCap = 0;
  const occPoll = () => { let best = null; for (const q of ring) if (q.sync) { const s = gl.clientWaitSync(q.sync, 0, 0); if (s === gl.ALREADY_SIGNALED || s === gl.CONDITION_SATISFIED) { gl.deleteSync(q.sync); q.sync = null; if (!best || q.frame > best.frame) best = q; } } if (!best || (occ && best.frame <= occ.frame)) return; if (best.n > occCap) { if (occPtr) S.X.release(occPtr); occPtr = S.X.alloc(occCap = best.n); } gl.bindBuffer(gl.PIXEL_PACK_BUFFER, best.b); gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 0, new Uint8Array(S.X.memory.buffer, occPtr, best.n)); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null); S.X.depth(0, occPtr, best.w, best.h, 0.06, 160); occ = { ...best }; };
  const occSend = (VP, cam, px, py) => { const q = ring.find((x) => !x.sync); if (!q) return; const w = T.far.w, h = T.far.h, n = w * h * 4; G.to(T.farF); P.far.use().bind("tDepth", T.Z); G.full(); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, q.b); if (q.n !== n) { gl.bufferData(gl.PIXEL_PACK_BUFFER, n, gl.STREAM_READ); q.n = n; } gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, 0); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null); q.sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0); gl.flush(); Object.assign(q, { vp: VP, pos: cam.pos, F: cam.F, px, py, w, h, frame: R.frame }); };
  const occNow = (cam) => { if (R.occ === false || !occ) return null; const mv = Math.hypot(...sub(cam.pos, occ.pos)), c = dot(cam.F, occ.F); return mv > 0.6 || c < 0.8 ? null : { vp: occ.vp, px: occ.px, py: occ.py, move: mv + 0.02, turn: c < 0.999995 }; };
  let prevVP = null, prevPos = null, prevT = 0, prevJ = [0, 0];
  R.render = (cam, t, outW, outH) => {                                        // cam：位置、右、上、前、fovy（度）、曝光
    const asp = outW / outH, V = viewOf(cam.pos, cam.R, cam.U, cam.F), Pm = persp(cam.fov * DEG, asp, 0.06, 160), VP0 = mul(Pm, V), k = R.frame % 16 + 1, j = R.jitter === false ? [0, 0] : [(halton(k, 2) - 0.5) * 2 / W, (halton(k, 3) - 0.5) * 2 / H], PJ = Pm.slice(); PJ[8] -= j[0]; PJ[9] -= j[1]; const VP = mul(PJ, V); if (!prevVP) { prevVP = VP0; prevPos = cam.pos; prevT = t; }
    const ppm = H / (2 * Math.tan(cam.fov * DEG / 2)); D.set(VP, at.VP); D.set(prevVP, at.prev); D.set(inv(VP), at.inv); D.set([...cam.pos, t], at.cam); D.set([...prevPos, prevT], at.eye); D.set([fog[8], fog[9], fog[10], t], at.fogC); D.set([W, H, 1 / W, 1 / H], at.res); D.set([1 / ppm, R.frame, J.grade.exposure * cam.exposure, ppm], at.misc); D.set([...j, ...prevJ], at.jit); U.up();
    const c0 = performance.now(); S.wind(t); occPoll(); view.cull(planes(VP0).slice(0, 5), cam.pos, ppm, Q, 1, 0, occNow(cam)); R.stats.cull = performance.now() - c0; R.stats.tris = view.tris; R.stats.inst = view.n; R.stats.draws = view.draws.length / 8;
    G.mark("gbuffer"); G.to(T.gF); gl.enable(gl.DEPTH_TEST); gl.depthMask(true); gl.depthFunc(gl.LESS); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); view.draw(pick(P.plant, "g")); gl.disable(gl.DEPTH_TEST); gl.depthMask(false);
    if (R.occ !== false) occSend(VP, cam, Pm[0], Pm[5]);
    G.mark("ao"); G.to(T.aoF); P.ao.use().bind("tDepth", T.Z).bind("tNr", T.N); G.full();
    G.mark("fog"); G.to(T.fogF); P.fog.use().bind("tDepth", T.Z).bind("tShadow", R.shadow, cmp).bind("tN", S.noiseN); G.full();
    G.mark("light"); G.to(T.hdrF); P.light.use().bind("tA", T.A).bind("tNr", T.N).bind("tE", T.E).bind("tDepth", T.Z).bind("tAO", T.ao).bind("tFog", T.fog).bind("tSky", S.sky).bind("tShadow", R.shadow, cmp).bind("tShadowD", R.shadow, near); G.full();
    G.mark("taa"); const o = R.frame & 1; G.to(T.hF[o]); P.taa.use().set("uKeep", R.age ? Math.min(0.92, R.age / (R.age + 1)) : 0).bind("tCur", T.hdr).bind("tHist", T.h[1 - o]).bind("tDepth", T.Z).bind("tVel", T.V); G.full();
    G.mark("bloom"); let src = T.h[o]; T.bl.forEach((b, i) => { G.to(b.f); P.down.use().set("uFirst", i ? 0 : 1).set("uTexel", 0.5 / b.x.w, 0.5 / b.x.h).bind("tSrc", src); G.full(); src = b.x; }); gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); for (let i = T.bl.length - 2; i >= 0; i--) { G.to(T.bl[i].f); P.up.use().set("uTexel", 1 / T.bl[i + 1].x.w, 1 / T.bl[i + 1].x.h).bind("tSrc", T.bl[i + 1].x); G.full(); } gl.disable(gl.BLEND);
    G.mark("post"); G.to(R.out || null); const g = J.grade; P.post.use().set("uP0", g.exposure * cam.exposure, g.bloom, g.vignette, g.grain).set("uP1", g.contrast, g.saturation, g.warmth, g.tint).set("uLift", 0, 0, 0, 0).set("uGain", 1, 1, 1, 0).set("uOut", outW, outH).bind("tHdr", T.h[o]).bind("tBloom", T.bl[0].x); G.full(); G.mark(null);
    prevVP = VP0; prevPos = cam.pos; prevT = t; prevJ = j; R.frame++; R.age++;
  };
  return R;
}
