// nomen/record 的替身：平台真的那一份會先問訪客，再把檔案存到他的裝置。這裡只交給外面那一頁記下來（window.__saved）。
const wait = new Map(); let n = 0;
addEventListener("message", (e) => { const d = e.data; if (e.source !== parent || !d || d.nomen !== "stub-record-done") return; const ok = wait.get(d.id); wait.delete(d.id); if (ok) ok({ name: d.name, via: "test" }); });
export const record = { save(blob, name) { if (!(blob instanceof Blob) || typeof name !== "string" || !name || name.length > 60) return Promise.reject(Object.assign(new Error("record: ARGUMENT"), { code: "ARGUMENT" })); return new Promise((ok) => { wait.set(++n, ok); parent.postMessage({ nomen: "stub-record", id: n, blob, name }, "*"); }); } };
