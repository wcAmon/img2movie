// 拿引擎。平台不收 .wasm，所以匯出時把壓縮過的引擎寫成文字、放在一個 JS 檔裡；這裡邊解開邊交給瀏覽器編譯。
// 引擎改成單一個檔案之後（engine() 取代 shaders()＋wasm()），只要改這一個檔。
const unpack = async (f) => { const { default: s } = await f(); const r = await fetch("data:application/octet-stream;base64," + s); return new Response(r.body.pipeThrough(new DecompressionStream("gzip")), { headers: { "content-type": "application/wasm" } }); };
const once = (f) => { let p = null; return () => p || (p = f().catch((e) => { p = null; throw e; })); };
export const files = { shaders: once(async () => (await fetch(new URL("../app/shaders.json", import.meta.url))).json()), wasm: once(async () => (await unpack(() => import("../app/live.wasm.gz.js"))).arrayBuffer()) };
export const walk = once(() => import("../app/walk.mjs"));
export const warm = () => { for (const f of [walk, files.shaders, files.wasm]) f().catch(() => {}); };      // 還在大廳的時候先拿好：這些是房間的檔案，不佔訊息的名額
