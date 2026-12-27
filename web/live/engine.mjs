// 開場：下載、編著色器、解開場景同時進行；第一眼的畫面好了就交出去，人物和細的石頭在背後繼續收
import { makeGL } from "./gl.mjs"; import { makeLive, openWasm } from "./live.mjs"; import { makeRenderer, QUALITY } from "./render.mjs"; import { makeCast, makeTrack } from "./cast.mjs"; import { loadScene, fromWeb, KIND } from "./load.mjs"; import { sub, cross, norm, turned } from "./math.mjs";
export { QUALITY, fromWeb };
export const lookAt = (pos, at, fov, exposure) => { const F = norm(sub(at, pos)), R = norm(cross(F, [0, 1, 0])); return { pos, F, R, U: cross(R, F), fov, exposure }; };
export const wait = () => new Promise((r) => { const c = new MessageChannel(); c.port1.onmessage = () => r(); c.port2.postMessage(0); });      // 讓瀏覽器喘口氣
const frame = () => new Promise((r) => requestAnimationFrame(r));

// from：場景從哪裡拿（預設是網站上的資料夾）；files：引擎自己的兩個檔案（shaders.json、live.wasm.bin）。on(在做什麼, 完成幾成)
// 回傳的 E：第一眼的畫面已經可以畫。E.done：全部收齊；E.camera(t)：電影在第 t 秒的鏡頭（人物的時間軸還沒到之前是參考圖的鏡頭）
export async function boot(canvas, { base = "./", files = null, from = fromWeb("data/"), quality = "high", debug = 0, on = () => {}, nobody = false }) {
  const t0 = performance.now(), T = {}, lap = (k) => { T[k] = Math.round(performance.now() - t0); }, G = makeGL(canvas), get = files || { shaders: () => fetch(base + "shaders.json").then((r) => r.json()), wasm: () => fetch(base + "live.wasm.gz.bin").then((r) => new Response(r.body.pipeThrough(new DecompressionStream("gzip"))).arrayBuffer()) }; on("下載場景", 0);
  const [M, src, mod] = await Promise.all([from.list(), get.shaders(), get.wasm().then((b) => WebAssembly.compile(b))]); Object.assign(G.chunks, src); lap("目錄"); if (M.format !== 1) throw new Error("這個場景的格式比較新，請更新引擎");
  // 電影版的同一份材質程式：只換掉查噪聲的兩行（瀏覽器用 8 位元的圖）
  let m = src["material.glsl"]; m = m.slice(0, m.indexOf("Surf evalSurf(")).replace(/^struct HitI.*$/m, "").replace(/^const uint K_PLAIN.*$/m, (l) => l.replace(/= (\d+)/g, "= $1u")).replace(/^vec4 nz\(.*$/m, "vec4 nz(vec3 p, float lod) { return (textureLod(tN, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.25, 3.2, 3.2, 3.2); }").replace(/^vec4 wz\(.*$/m, "vec4 wz(vec3 p, float lod) { return (textureLod(tW, p * 0.125, lod) * 2.0 - 1.0) * vec4(1.5, 1.0, 1.0, 1.0); }"); G.chunks["material.glsl"] = m;
  const X = await openWasm(mod), R = makeRenderer(G, quality, debug, M.uses), E = { G, R, X, gl: G.gl, M, T, base, walk: false, first: null, head: null }, some = !nobody && M.pieces.some((p) => p[0] === KIND.PART); if (some) R.people(); let slot = 0, seen = null, whole = null; const firstUp = new Promise((r) => { seen = r; }); E.done = new Promise((r) => { whole = r; });
  E.track = null; E.camera = (t) => R.K ? R.K.camera(t) : E.track ? E.track(t) : E.first; E.move = (p, dx, dz) => { const q = X.walk_move(...p, dx, dz); return [...new Float32Array(X.memory.buffer, q, 3)]; }; E.open = (p, q) => E.walk ? X.walk_free(p[0], p[1], p[2], q[0], q[2]) : 1; E.near = (p) => { const q = X.walk_near(...p); return [...new Float32Array(X.memory.buffer, q, 3)]; };
  const ready = async (P, name) => { for (let n = 0; n < P.length; ) { n = P.filter((p) => p.ready()).length; if (name) on(name, n / P.length); if (n < P.length) await new Promise((r) => setTimeout(r, 25)); } for (const p of P) { p.use(); await wait(); } };
  const jobs = loadScene(from, mod, M, (what, k, n, all) => { E.got = [n, all]; if (!E.first) on(what, k); if (E.onmore) E.onmore(n, all); }, {
    walk: (b) => { const p = X.alloc(b.byteLength); new Uint8Array(X.memory.buffer).set(b, p); E.walk = !!X.walk_load(p, b.byteLength); X.release(p); },
    scene: async (D, last) => { const early = !E.head; lap(early ? "解開" : "細的解開"); const S = await makeLive(G, D, X, slot, early ? undefined : wait); slot ^= 1; E.D = D; E.head = D.scene; if (early) { const f = D.scene.first; E.first = { ...turned([f[0], f[1], f[2]], [f[3], f[4], f[5], f[6]]), fov: f[7], lens: f[8], focus: f[9], exposure: f[10] }; } else await firstUp; R.scene(S); if (early) seenScene(); else if (last) await swapped(); lap(early ? "場景" : "細的"); },
    cast: async (list) => { if (!some) { E.track = makeTrack(X, list.filter(([k]) => !k)); if (E.oncast) E.oncast(null); return; } await sceneUp; const K = await makeCast(G, { pieces: list, mats: E.D.mats, castMat: E.head.castMat }, X, R.Q, wait); await ready(R.castPrograms()); await firstUp; R.cast(K); lap("人物"); if (E.oncast) E.oncast(K); },
  });
  // 太陽的影子一次畫多少看機器快慢：畫面還沒出來的時候盡量快，在背後換細的那一份時不能讓畫面頓
  const shade = async (grow, top, quick, slow, say) => { for (let k = 0, n = 2.5e5, a = performance.now(); k < 1; ) { k = R.shadowStep(n); if (say) say(k); G.gl.flush(); await frame(); const b = performance.now(); n = Math.max(2.5e5, Math.min(top, n * (b - a < quick ? grow : b - a > slow ? 0.6 : 1))); a = b; } };
  let seenScene = null; const sceneUp = new Promise((r) => { seenScene = r; }), swapped = async () => { await shade(1.2, 1.5e6, 20, 30); while (R.prepStep() < 1) await frame(); };
  jobs.then(() => { lap("全部"); whole(E); }, (e) => { E.failed = e; if (E.onfail) E.onfail(e); console.error(e); fail(e); }); let fail = () => {}; const broken = new Promise((_, no) => { fail = no; }); broken.catch(() => {});
  await Promise.race([sceneUp, broken]); await Promise.race([ready(R.programs(), "編著色器"), broken]); lap("著色器"); await shade(1.7, 4e6, 24, 45, (k) => on("畫太陽的影子", k));
  lap("影子"); for (let k = 0; k < 1; ) { k = R.prepStep(); if (k < 1) on("畫倒影和燈光", k); G.gl.flush(); await frame(); } lap("倒影"); seen(); return E;
}
