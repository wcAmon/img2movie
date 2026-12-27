// 自己存的鏡頭：放在房間的資料庫，只有自己看得到，換一台裝置也在。房間的頁面不能用 localStorage
import { ask } from "./net.mjs"; import { small } from "./up.mjs";
const LONG = 3300; export function keeper(id, cams, tell) {
  const list = [], known = new Map(); for (const [k, d] of cams) if (d) { list.push(d); known.set(d, { k, was: JSON.stringify(d) }); }
  async function store(c, o) {
    let pic = ""; for (const most of [2300, 1300]) { try { const b = await small(await (await fetch(c.pic)).blob(), 104, 60, most); pic = `data:${b[0] === 0xff ? "image/jpeg" : "image/webp"};base64,` + btoa(String.fromCharCode(...b)); } catch {} if (JSON.stringify({ ...c, pic }).length <= LONG) break; pic = ""; }      // 一則訊息放得下一個鏡頭：縮圖要小
    const a = await ask({ op: "cam", id, k: o.k, d: { ...c, pic } }).catch(() => null); if (a && a.t === "ok") return; o.was = ""; tell(a && a.why === "CAMS" ? "一個場景最多存 18 個鏡頭，這一個離開後就沒有了。先刪掉幾個舊的" : "這個鏡頭還沒存進房間，離開後就沒有了。等一下再存一次");
  }
  return { get: () => list, put(v) {
    const here = new Set(v); for (const [c, o] of [...known]) if (!here.has(c)) { known.delete(c); ask({ op: "uncam", id, k: o.k }).catch(() => {}); }
    for (const c of v) { const was = JSON.stringify(c); let o = known.get(c); if (o && o.was === was) continue; if (!o) known.set(c, o = { k: Date.now().toString(36) + Math.floor(Math.random() * 1296).toString(36) }); o.was = was; store(c, o); }
  } };
}
