// 拿引擎。平台不收 .wasm，所以匯出時把壓著的引擎（一個檔，著色器也在裡面）寫成文字、放在 app/engine.js。
// 這裡只把文字變回位元組：解壓和編譯由引擎自己交給瀏覽器，在背景做，不佔畫面的時間。
const once = (f) => { let p = null; return () => p || (p = f().catch((e) => { p = null; throw e; })); };
export const files = { engine: once(async () => (await fetch("data:application/octet-stream;base64," + (await import("../app/engine.js")).default)).arrayBuffer()) };
export const walk = once(() => import("../app/walk.mjs"));
export const warm = () => { for (const f of [walk, files.engine]) f().catch(() => {}); };      // 先拿好：這些是房間的檔案，不佔訊息的名額
