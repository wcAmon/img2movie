// 開引擎：抓檔案、開背景執行緒解壓、把一包一包的場景餵給 WASM。畫什麼、怎麼畫、鏡頭在哪、時間多少，全部在 WASM 裡（engine/web）
//   boot(canvas, { files, from, … })。files.engine()：引擎檔（engine.wasm，壓著的也可以），給 ArrayBuffer 或 Response；from：場景從哪裡拿（fromWeb 是網站的資料夾）
import { openGL, socket } from "./gl.mjs";
const PANEL = "mode who play back speed say quiet sheet t pin shot mm stop focus ev atMm atStop atFocus own stickX stickY ringX ringY w h ms fine clock doing part up done".split(" "), DOING = ["下載場景", "編著色器", "畫太陽的影子", "畫倒影和燈光"];      // PANEL 和 engine/web/player.h 的 I2M_PANEL 一樣
export const breath = () => new Promise((r) => { const c = new MessageChannel(); c.port1.onmessage = () => r(); c.port2.postMessage(0); });      // 讓瀏覽器喘口氣
// 引擎記憶體裡的一排數字 → 有名字的物件。記憶體長大之後要重新接
export function spot(X, at, names, T = Float64Array) {
  let v = null; const see = () => v && v.length ? v : (v = new T(X.memory.buffer, at, names.length)), o = {}; names.forEach((n, i) => Object.defineProperty(o, n, { enumerable: true, get: () => see()[i], set: (x) => { see()[i] = x; } })); return o;
}

// 從網站的資料夾拿（list：已經在路上的那一個 fetch）；別的地方（例如 Nomen Land 的房間）只要換掉這兩個函式
export const fromWeb = (base, list = null) => ({ list: async () => { const r = await (list || fetch(base + "scene.json")); if (!r.ok) throw new Error(`找不到場景（${r.status}）`); return r.json(); }, piece: async (p) => { const r = await fetch(`${base}p/${p[3]}.bin`); if (!r.ok) throw new Error(`下載失敗（${r.status}）`); return r.arrayBuffer(); } });
// 引擎檔。伺服器說是 application/wasm 就邊下載邊編；其他的先收完，看開頭兩個位元組是不是還壓著
export async function compile(src) {
  let r = await src; if (r instanceof Response) { if (!r.ok) throw new Error(`引擎下載失敗（${r.status}）`); if (/^application\/wasm\b/i.test(r.headers.get("content-type") || "")) { const spare = r.clone(); try { return await WebAssembly.compileStreaming(r); } catch { r = spare; } } r = await r.arrayBuffer(); }
  const b = ArrayBuffer.isView(r) ? new Uint8Array(r.buffer, r.byteOffset, r.byteLength) : new Uint8Array(r); return WebAssembly.compile(b[0] === 0x1f && b[1] === 0x8b ? await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream("gzip"))).arrayBuffer() : b);
}

// 開一份引擎、收包和排清單。這兩個函式的原始碼也會整段搬進背景執行緒，所以裡面不能用到外面的東西。背景那一份碰不到顯示卡，插座是空的
async function start(mod, sock = null) {
  let x = null; const imp = { gl: sock ? sock.calls : {}, page: { now: () => performance.now(), fail: (p, n) => { throw new Error(new TextDecoder().decode(new Uint8Array(x.memory.buffer).slice(p, p + n))); } } };
  // 引擎放棄的時候（要不到記憶體）會先印一行字再停。fd_write 回 0 是「印好了，可是一個字也沒印」，它就一直重印，永遠停不下來；回 8（沒有這個檔）才會往下走，網頁才說得出場景太大
  for (const { module: m, name: k } of WebAssembly.Module.imports(mod)) { const o = imp[m] = imp[m] || {}; if (!o[k]) o[k] = k === "proc_exit" ? (c) => { throw new Error("引擎停了 " + c); } : k === "fd_write" ? () => 8 : () => 0; } x = (await WebAssembly.instantiate(mod, imp)).exports; if (sock) sock.memory = x.memory; x._initialize(); x.release(x.alloc((sock ? 64 : 96) << 20)); return x;      // 一次先要夠記憶體：一點一點長大，每長一次瀏覽器就可能停下來收垃圾（慢的手機一次一秒）
}
function packer(X) {
  return {
    take(kind, index, b) { let ok = 0; try { const p = X.alloc(b.byteLength); if (p) { new Uint8Array(X.memory.buffer).set(new Uint8Array(b), p); ok = X.pk_take(kind, index, p, b.byteLength); X.release(p); } } catch (e) { console.error(e); } if (!ok) throw new Error(`第 ${kind}-${index} 包解不開`); return 1; },
    build(way) { try { const p = X.pk_build(way), n = X.pk_size(); if (!n) throw new Error("擺的東西太多，引擎不排"); return X.memory.buffer.slice(p, p + n); } catch (e) { console.error(e); throw new Error("這個場景太大，瀏覽器的記憶體放不下，或是內容壞了"); } },
  };
}
async function backstage(mod) {                                               // 開不了背景執行緒（有些內嵌的頁面不准）就在原地做，只是解開的時候畫面會頓
  try {
    const src = `${start}\n${packer}\nlet P; onmessage = async ({ data: [id, what, ...a] }) => { try { if (what === "open") { P = packer(await start(a[0])); postMessage([id, 1]); } else { const r = P[what](...a); postMessage([id, r], r === 1 ? [] : [r]); } } catch (e) { postMessage([id, null, String(e && e.message || e)]); } };`;
    const url = URL.createObjectURL(new Blob([src], { type: "text/javascript" })), w = new Worker(url), wait = new Map(); let n = 0, dead = null; const fail = (m) => { dead = m; for (const q of wait.values()) q[1](new Error(m)); wait.clear(); };
    w.onmessage = ({ data: [id, r, e] }) => { const q = wait.get(id); wait.delete(id); if (r === null) q[1](new Error(e)); else q[0](r); }; w.onerror = (e) => fail("背景執行緒：" + (e.message || "開不起來"));
    const ask = (m, move = []) => new Promise((ok, no) => { if (dead) return no(new Error(dead)); wait.set(++n, [ok, no]); w.postMessage([n, ...m], move); });
    await ask(["open", mod]); URL.revokeObjectURL(url); return { take: (k, i, b) => ask(["take", k, i, b], [b]), build: (way) => ask(["build", way]), end: () => w.terminate() };
  } catch (e) { console.warn(e); return { ...packer(await start(mod)), end() {} }; }
}

// on(在做什麼, 完成幾成)：第一眼的畫面出來之前。回傳的 E：X 是引擎的函式、P 是它的樣子（PANEL）；E.done：全部收齊；E.more(收到幾個位元組, 全部)、E.fail(錯誤)：背後還在收的時候
export async function boot(canvas, { files, from = fromWeb("data/"), quality = "high", debug = 0, touch = false, still = false, nobody = false, on = () => {} }) {
  const since = performance.now(), G = openGL(canvas), sock = socket(G.gl); on(DOING[0], 0); let X = null, P = null, T = [], all = 0, first = 0, next = 0, over = false; const sum = (a) => a.reduce((n, p) => n + p[4], 0), E = { sock, gl: G.gl, name: G.name, quality, got: 0, more: null, fail: null, broken: null };
  // 目錄一到就開始拿包，不等引擎：照順序拿，同時拿六包；失敗的多試幾次
  const box = [], wake = [], pull = async () => { while (next < T.length && !over) { const i = next++; for (let k = 0; ; k++) try { box[i] = await from.piece(T[i]); break; } catch (e) { if (k >= 3) { box[i] = e; break; } await new Promise((r) => setTimeout(r, 400 << k)); } E.got += T[i][4]; if (!P || (!P.doing && !P.up)) on(DOING[0], Math.min(1, E.got / first)); if (E.more) E.more(E.got, all); if (wake[i]) wake[i](); } }, need = async (i) => { if (!box[i] && !over) await new Promise((r) => { wake[i] = r; }); const b = box[i]; box[i] = null; if (E.broken) throw E.broken; if (b instanceof Error) throw b; return b; };
  const built = compile(files.engine()), back = built.then(backstage); back.catch(() => {}); const listed = Promise.resolve(from.list()).then((M) => { const L = M && M.pieces; if (Array.isArray(L) && L.every((p) => Array.isArray(p) && [p[0], p[1], p[4]].every((x) => Number.isInteger(x) && x >= 0))) T = L; all = sum(T); first = sum(T.slice(0, M && M.first)); for (let k = 0; k < 6; k++) pull(); return M; }); let M, mod;
  const plain = (e) => e instanceof WebAssembly.RuntimeError ? new Error("引擎停了：場景的內容壞了，或是記憶體不夠") : e, put = (b) => { const p = X.alloc(b.byteLength); if (!p) throw new Error("瀏覽器的記憶體放不下這個場景"); new Uint8Array(X.memory.buffer).set(ArrayBuffer.isView(b) ? b : new Uint8Array(b), p); return p; };
  try {
    [M, mod] = await Promise.all([listed, built]); X = await start(mod, sock); P = spot(X, X.panel(), PANEL); const js = new TextEncoder().encode(JSON.stringify(M)), at = put(js), ok = X.open(at, js.length, (quality === "low" ? 1 : 0) | (touch ? 2 : 0) | (nobody ? 4 : 0) | (still ? 8 : 0) | (G.float ? 16 : 0) | (G.first ? 32 : 0) | (/Apple/.test(G.name) ? 64 : 0), debug, since); X.release(at);
    if (ok !== 1) throw new Error(ok === 4 ? "這個檔裡沒有場景" : ok === 3 ? "這個場景的材質太多種，瀏覽器一次放不下（最多 1700 種）" : ok ? "這個場景是舊版打包的，要用現在的 img2movie 重新打包一次" : "這個場景的格式比較新，請更新引擎"); if (T !== M.pieces) throw new Error("場景的目錄寫壞了");
  } catch (e) { over = true; back.then((W) => W.end(), () => {}); throw plain(e); }                     // 開不了：不再下載，背景執行緒也收掉
  Object.assign(E, { X, P, M, all }); let up = null, whole = null, no = null, busy = 0; const seen = new Promise((r, n) => { up = r; no = n; }); E.done = new Promise((r) => { whole = r; });
  const bad = (e) => { if (E.broken) return; console.error(e); E.broken = e = plain(e); over = true; no(e); if (E.fail) E.fail(e); for (const f of wake) if (f) f(); }; seen.catch(() => {});
  // 開場的步驟在引擎裡（main.cpp 的 opening、casting、finer）：它做一點，說接下來要等什麼
  const ways = [[1, (f) => breath().then(f)], [2, requestAnimationFrame.bind(window)], [4, (f) => setTimeout(f, 8)]], work = (k) => { if (E.broken) return; let w = 0; try { w = X.work(k); } catch (e) { return bad(e); } if (!P.up) { if (P.doing) on(DOING[P.doing], P.part); } else if (up) { up(); up = null; } if (P.done) whole(E); for (const [b, go] of ways) if (w & b && !(busy & b)) { busy |= b; go(() => { busy &= ~b; work(b); }); } };
  work(0); (async () => {                                                      // 交給背景執行緒的不等它回話，一包接一包：這邊正忙著上傳的時候，那邊也不會停下來
    const W = await back; try { for (let i = 0; i < T.length && !over; i++) { const [kind, index] = T[i], b = await need(i), way = X.route(i); if (way & 1) { if (!X.piece(kind, put(b), b.byteLength)) throw new Error(`第 ${kind}-${index} 包解不開`); } else Promise.resolve(W.take(kind, index, b)).catch(bad); if (way & 2) X.crate(put(await W.build(way))); work(0); } if (!over) { X.all(); work(0); } } finally { W.end(); }      // 出了錯也要把背景執行緒收掉
  })().catch(bad); await seen; return E;
}
