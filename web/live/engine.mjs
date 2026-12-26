// 開場：下載場景 → 編著色器 → 畫影子圖。網頁和量測程式都從這裡拿到同一個引擎
import { makeGL } from "./gl.mjs"; import { makeLive, loadWasm } from "./live.mjs"; import { makeRenderer, QUALITY } from "./render.mjs"; import { sub, cross, norm } from "./math.mjs";
export { QUALITY };
export const lookAt = (pos, at, fov, exposure) => { const F = norm(sub(at, pos)), R = norm(cross(F, [0, 1, 0])); return { pos, F, R, U: cross(R, F), fov, exposure }; };
export const wait = () => new Promise((r) => { const c = new MessageChannel(); c.port1.onmessage = () => r(); c.port2.postMessage(0); });      // 讓瀏覽器喘口氣

// 一個檔案：開頭是目錄（JSON），後面接著每一份陣列，整個用 gzip 壓過
async function readPak(url, on) {
  const r = await fetch(url); if (!r.ok) throw new Error(`下載失敗（${r.status}）`); const all = +r.headers.get("x-size") || 0; let got = 0;
  const count = new TransformStream({ transform(c, k) { got += c.byteLength; on(got, all); k.enqueue(c); } }), b = new Uint8Array(await new Response(r.body.pipeThrough(count).pipeThrough(new DecompressionStream("gzip"))).arrayBuffer()), n = new DataView(b.buffer).getUint32(0, true), J = JSON.parse(new TextDecoder().decode(b.subarray(4, 4 + n))), D = { scene: J.scene }, T = { u8: Uint8Array, u16: Uint16Array, u32: Uint32Array, f32: Float32Array };
  for (const [k, f] of Object.entries(J.files)) { const t = T[f.type]; D[k] = new t(b.buffer, J.base + f.at, f.n); } return D;
}
export async function boot(canvas, { base = "./", scene, bytes = 0, quality = "high", debug = 0, on = () => {} }) {
  const t0 = performance.now(), T = {}, lap = (k) => { T[k] = Math.round(performance.now() - t0); }, G = makeGL(canvas); on("下載場景", 0);
  const [D, src, wasm] = await Promise.all([readPak(scene, (n, all) => on("下載場景", Math.min(1, n / (all || bytes || Infinity)), n)), fetch(base + "shaders.json").then((r) => r.json()), fetch(base + "live.wasm.bin").then((r) => r.arrayBuffer())]); Object.assign(G.chunks, src); lap("下載"); on("排好每一片葉子", 0); await wait();
  // 電影版的同一份材質程式：只換掉查噪聲的兩行（瀏覽器用 8 位元的圖）
  let m = src["material.glsl"]; m = m.slice(0, m.indexOf("Surf evalSurf(")).replace(/^struct HitI.*$/m, "").replace(/^const uint K_PLAIN.*$/m, (l) => l.replace(/= (\d+)/g, "= $1u")).replace(/^vec4 nz\(.*$/m, "vec4 nz(vec3 p, float lod) { return (textureLod(tN, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.25, 3.2, 3.2, 3.2); }").replace(/^vec4 wz\(.*$/m, "vec4 wz(vec3 p, float lod) { return (textureLod(tW, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.5, 1.0, 1.0, 1.0); }"); G.chunks["material.glsl"] = m;
  const X = await loadWasm(wasm), S = makeLive(G, D, X), R = makeRenderer(G, S, quality, debug); lap("場景"); const P = R.programs(); on("編著色器", 0);
  for (let n = 0; n < P.length; ) { n = P.filter((p) => p.ready()).length; on("編著色器", n / P.length); if (n < P.length) await new Promise((r) => setTimeout(r, 30)); } for (const p of P) { p.use(); await wait(); } lap("著色器"); on("畫太陽的影子", 0);
  for (let k = 0; k < 1; ) { k = R.shadowStep(0); on("畫太陽的影子", k); G.gl.flush(); await new Promise((r) => requestAnimationFrame(r)); } lap("影子"); return { G, S, R, X, gl: G.gl, D, T };
}
