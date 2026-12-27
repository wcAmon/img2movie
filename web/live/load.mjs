// 一包一包收場景：目錄（scene.json）說有哪些包、照什麼順序。解開和排葉子都在背景執行緒做，畫面不會停住
import { openWasm } from "./live.mjs";
export const KIND = { HEAD: 0, GRID: 1, ITEMS: 2, PLANT: 3, LEAFLIGHT: 4, SOLID: 5, TIME: 6, PART: 7, HAIR: 8, WALK: 9, EXTRA: 10 };      // 和 engine/live/bundle.h 的 PieceKind 一樣

// 收包和排清單。這個函式和 openWasm 會整段搬進背景執行緒，所以裡面不能用到外面的東西
function packer(X) {
  const KEYS = { leaf: 0, stem: 0, blade: 0, fuzz: 0, vtx: 0, idx: 0, cl: 1, models: 1, items: 1, groups: 1, limb: 2, style: 2, recs: 2, light: 0, vol: 2, floor: 2, mats: 2, sky: 0, scene: 3, skyA: 1, haze: 2 };      // 次序和 engine/live/wasm.cpp 的 span 一樣；0 整數、1 位元組、2 小數、3 文字
  return {
    take(kind, index, b) { const p = X.alloc(b.byteLength); new Uint8Array(X.memory.buffer).set(new Uint8Array(b), p); const ok = X.pk_take(kind, index, p, b.byteLength); X.release(p); if (!ok) throw new Error(`第 ${kind}-${index} 包解不開`); },
    build() { X.pk_build(); const D = {}; Object.entries(KEYS).forEach(([k, t], i) => { const b = X.memory.buffer.slice(X.pk_array(i), X.pk_array(i) + X.pk_size(i)); D[k] = t === 0 ? new Uint32Array(b) : t === 1 ? new Uint8Array(b) : t === 2 ? new Float32Array(b) : JSON.parse(new TextDecoder().decode(b)); }); return D; },
  };
}
// 背景執行緒：開不了（有些內嵌的頁面不准）就在原地做，只是解開的時候畫面會頓
async function backstage(mod) {
  const local = async () => { const P = packer(await openWasm(mod)); return { take: async (k, i, b) => P.take(k, i, b), build: async () => P.build(), end() {} }; };
  try {
    const src = `${openWasm}\n${packer}\nlet P; onmessage = async ({ data: [id, what, ...a] }) => { try { if (what === "open") { P = packer(await openWasm(a[0])); postMessage([id, 1]); } else if (what === "take") { P.take(...a); postMessage([id, 1]); } else { const D = P.build(); postMessage([id, D], Object.values(D).filter((x) => x.buffer).map((x) => x.buffer)); } } catch (e) { postMessage([id, null, String(e && e.message || e)]); } };`;
    const url = URL.createObjectURL(new Blob([src], { type: "text/javascript" })), w = new Worker(url), wait = new Map(); let n = 0, dead = null; const fail = (m) => { dead = m; for (const q of wait.values()) q[1](new Error(m)); wait.clear(); };
    w.onmessage = ({ data: [id, r, e] }) => { const q = wait.get(id); wait.delete(id); if (r === null) q[1](new Error(e)); else q[0](r); }; w.onerror = (e) => fail("背景執行緒：" + (e.message || "開不起來"));
    const ask = (m, move = []) => new Promise((ok, no) => { if (dead) return no(new Error(dead)); wait.set(++n, [ok, no]); w.postMessage([n, ...m], move); });
    await ask(["open", mod]); URL.revokeObjectURL(url); return { take: (k, i, b) => ask(["take", k, i, b], [b]), build: () => ask(["build"]), end: () => w.terminate() };
  } catch (e) { console.warn(e); return local(); }
}
export const fromWeb = (base) => ({ list: async () => { const r = await fetch(base + "scene.json"); if (!r.ok) throw new Error(`找不到場景（${r.status}）`); return r.json(); }, piece: async (p) => { const r = await fetch(`${base}p/${p[3]}.bin`); if (!r.ok) throw new Error(`下載失敗（${r.status}）`); return r.arrayBuffer(); } });      // 從網站的資料夾拿；別的地方（例如 Nomen Land 的房間）只要換掉這兩個函式

// from：去哪裡拿（list 拿目錄、piece 拿一包）；on(這一段在做什麼, 完成幾成)；got：scene(陣列, 是不是最後一份)、cast([[種類, 位元組]…])、walk(位元組)
export async function loadScene(from, mod, M, on, got, ahead = 6) {
  const T = M.pieces, all = T.reduce((a, p) => a + p[4], 0), first = T.slice(0, M.first).reduce((a, p) => a + p[4], 0); let have = 0, next = 0; const box = T.map(() => null), wake = []; const B = backstage(mod);
  const pull = async () => { while (next < T.length) { const i = next++; for (let k = 0; ; k++) { try { box[i] = await from.piece(T[i]); break; } catch (e) { if (k >= 3) { box[i] = e; break; } await new Promise((r) => setTimeout(r, 400 << k)); } } have += T[i][4]; on("下載場景", Math.min(1, have / first), have, all); if (wake[i]) wake[i](); } }; for (let k = 0; k < ahead; k++) pull();      // 照順序拿，同時拿幾包；失敗的多試幾次
  const need = async (i) => { if (!box[i]) await new Promise((r) => { wake[i] = r; }); const b = box[i]; box[i] = null; if (b instanceof Error) throw b; return b; }, W = await B, cast = []; let more = false;
  const people = T.reduce((a, p, i) => p[0] >= KIND.TIME && p[0] <= KIND.HAIR ? i : a, -1);
  for (let i = 0; i < T.length; i++) {
    const [kind, index] = T[i], b = await need(i); if (kind === KIND.WALK) got.walk(new Uint8Array(b)); else if (kind >= KIND.TIME && kind <= KIND.HAIR) cast.push([kind - KIND.TIME, new Uint8Array(b)]); else { await W.take(kind, index, b); more = true; }
    if (i === people) await got.cast(cast); if (i + 1 === M.first || (i + 1 === T.length && more)) { more = false; await got.scene(await W.build(), i + 1 === T.length); }
  } W.end();
}
