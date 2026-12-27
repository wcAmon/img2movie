// 本機的房間：模擬 Nomen Land 放一個 living room 的樣子，放上去之前先把頁面和 server.js 一起跑過。不連 Nomen Land。
//   img2movie export nomen --out 資料夾
//   node web/nomen/test/room.mjs 資料夾/room [--load a.i2m,b.i2m] [--db 檔] [--port 4612] [--rtt 60] [--mbps 50]
//   開 http://127.0.0.1:4612/?op=1（屋主）、?test=1（測試訪客）、?n=2（兩個訪客）、?to=代號~秒（從分享連結來）
//
// 和平台一樣的地方：頁面在沙箱 iframe 裡（sandbox allow-scripts allow-pointer-lock、同一份 CSP、來源是 null）、用真的 SDK（nomen/room、nomen/site）、
// server.js 和 dev/ 不對外提供、server.js 在只有 room／db／console.log 的環境裡跑、每一則做多久和平台差不多（engine.mjs）、資料庫是 SQLite、各種大小和頻率的上限（roomhost.mjs）。
// SDK：平台的 https://rooms.nomen.land/sdk/v1/nomen/room.js 和 site.js，存成一個資料夾，用環境變數 SDK_DIR 指過來（不放進版本庫）。nomen/record 用 record.js 這個替身。

import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { gzipSync } from "node:zlib";
import { createRoomHost } from "./roomhost.mjs"; import { sendScene } from "./send.mjs";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const TYPES = { html: "text/html; charset=utf-8", js: "text/javascript; charset=utf-8", mjs: "text/javascript; charset=utf-8", css: "text/css; charset=utf-8", json: "application/json; charset=utf-8", txt: "text/plain; charset=utf-8" };
const sdkFile = (name) => { const f = name === "record.js" ? path.join(HERE, name) : path.join(process.env.SDK_DIR || "", name); return fs.existsSync(f) ? fs.readFileSync(f) : null; };

export async function startRoom(opts = {}) {
  const port = opts.port || 4612, origin = `http://127.0.0.1:${port}`, say = opts.quiet ? () => {} : (s) => console.log(s);
  const dbFile = opts.dbFile || ":memory:";
  const conns = new Map();   // 訪客 id → { p, res }
  const H = createRoomHost({ dir: path.resolve(opts.dir), dbFile, cpuScale: opts.cpuScale, idleStop: opts.idleStop, log: opts.quiet ? null : say, onHost: (m) => { for (const c of conns.values()) if (c.res) c.res.write(`data: ${JSON.stringify({ __host: m })}\n\n`); } });
  Object.assign(H.net, opts.net || {});
  // 檔案也走同一條模擬的線：文字先壓縮（一般的網站都會），再照頻寬排隊
  const pipe = { free: 0 }, small = new Map(), file = (res, buf, headers, key) => {
    const net = H.net, go = () => send(res, 200, buf, headers); if (!net.rate && !net.rtt) return go(); let n = small.get(key); if (n === undefined) small.set(key, n = Math.min(buf.length, gzipSync(buf).length)); const now = Date.now(); pipe.free = Math.max(now, pipe.free) + (net.rate ? n / net.rate * 1000 : 0); H.stats.files = (H.stats.files || 0) + n; setTimeout(go, pipe.free - now + net.rtt);
  };
  const CSP = `sandbox allow-scripts allow-pointer-lock; default-src 'none'; script-src 'unsafe-inline' 'unsafe-eval' 'wasm-unsafe-eval' ${origin}; style-src 'unsafe-inline' ${origin}; img-src ${origin} data: blob:; media-src ${origin} blob:; font-src ${origin}; connect-src ${origin} blob: data:; worker-src blob:; frame-ancestors ${origin}; base-uri 'none'; form-action 'none'; webrtc 'block'`;
  const send = (res, code, body, headers = {}) => { res.writeHead(code, { "cache-control": "no-store", "x-content-type-options": "nosniff", ...headers }); res.end(body); };
  const json = (res, obj, code = 200) => send(res, code, JSON.stringify(obj, null, 1), { "content-type": TYPES.json });

  const server = http.createServer(async (req, res) => {
    try {
      const u = new URL(req.url, origin), p = u.pathname;
      if (p === "/" || p === "/index.html") return send(res, 200, fs.readFileSync(path.join(HERE, "host.html")), { "content-type": TYPES.html });
      if (p === "/__host/host.js") return send(res, 200, fs.readFileSync(path.join(HERE, "host.js")), { "content-type": TYPES.js });
      if (p === "/favicon.ico") return send(res, 204, "");
      // 房間的檔案：/r/{房間}/{版本}/…
      const m = /^\/r\/lr-local\/(\d+)\/(.*)$/.exec(p);
      if (m) {
        const rel = m[2] || "index.html", at = path.join(H.dir, rel), ext = rel.slice(rel.lastIndexOf(".") + 1);
        const hidden = rel === "server.js" || rel.startsWith("dev/") || rel.split("/").some((s) => s.startsWith(".") || s === "");   // server.js 和 dev/ 平台不提供
        if (hidden || !at.startsWith(H.dir + path.sep) || !fs.existsSync(at) || !fs.statSync(at).isFile()) return send(res, 404, "not found", { "access-control-allow-origin": "*" });
        return file(res, fs.readFileSync(at), { "content-type": TYPES[ext] || "application/octet-stream", "access-control-allow-origin": "*", ...(ext === "html" ? { "content-security-policy": CSP } : { "cache-control": "max-age=31536000, immutable" }) }, H.version + rel);
      }
      const s = /^\/sdk\/v1\/nomen\/(room|site|record)\.js$/.exec(p);
      if (s) { const buf = sdkFile(s[1] + ".js"); return buf ? file(res, buf, { "content-type": TYPES.js, "access-control-allow-origin": "*" }, p) : send(res, 502, "沒有 SDK：請用環境變數 SDK_DIR 指到放 room.js、site.js 的資料夾"); }
      // 主機頁和房間之間
      const pid = u.searchParams.get("p");
      if (p === "/__room/out" && pid) {
        res.writeHead(200, { "content-type": "text/event-stream", "cache-control": "no-store", connection: "keep-alive" });
        const old = conns.get(pid);
        if (old) { H.kick(old.p, "REPLACED"); try { old.res.end(); } catch { /* 已經關了 */ } }      // 同一個帳號在另一個分頁打開：前一個停下來
        const c = { res, p: null, info: { name: u.searchParams.get("name") || "訪客", test: u.searchParams.get("test") === "1", operator: u.searchParams.get("op") === "1" }, sink: (msg) => res.write(`data: ${JSON.stringify(msg)}\n\n`) };
        c.p = H.connect(pid, c.info, c.sink);
        conns.set(pid, c);
        res.write(`data: ${JSON.stringify({ __host: { version: H.version } })}\n\n`);
        req.on("close", () => { if (conns.get(pid) === c) { conns.delete(pid); H.disconnect(c.p); } });
        return;
      }
      if (p === "/__room/in" && pid && req.method === "POST") {
        let body = "";
        for await (const chunk of req) { body += chunk; if (body.length > 65536) break; }
        const c = conns.get(pid);
        let msg = null;
        try { msg = JSON.parse(body); } catch { /* 不是 JSON：當作沒收到 */ }
        if (c && msg) {
          if (msg.t === "gone") { H.disconnect(c.p); c.p = H.connect(pid, c.info, c.sink); }   // 頁面重新載入了：舊的那條通道結束，等新的 hello
          else if (msg.t === "violation") H.violations.push({ at: Date.now(), code: "PAGE", detail: String(msg.what || "") });
          else H.fromPage(c.p, msg);
        }
        return send(res, 204, "");
      }
      if (p === "/__ctl/state") return json(res, { ...H.summary(), net: H.net, calls: H.calls.slice(-30) });
      if (p === "/__ctl/restart" && req.method === "POST") { await H.restart(); return json(res, { version: H.version }); }
      if (p === "/__ctl/blip" && pid && conns.get(pid)) { H.blip(conns.get(pid).p, Number(u.searchParams.get("ms")) || 1500); return json(res, { ok: true }); }
      send(res, 404, "not found");
    } catch (e) { try { send(res, 500, String(e && e.stack ? e.stack : e)); } catch { /* 已經回了 */ } }
  });
  await new Promise((resolve, reject) => { server.once("error", reject); server.listen(port, "127.0.0.1", resolve); }).catch(async (e) => { await H.close(); throw e; });      // 埠有人在用：跑 server.js 的行程也要收掉
  return {
    url: origin + "/", port, H, conns,
    conn: (pid) => conns.get(pid) && conns.get(pid).p,
    async close() { for (const c of conns.values()) { try { c.res.end(); } catch { /* 已經關了 */ } } server.closeAllConnections && server.closeAllConnections(); await new Promise((r) => server.close(r)); await H.close(); },
  };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const a = process.argv.slice(2), val = (k) => { const i = a.indexOf(k); return i < 0 ? undefined : a[i + 1]; }, dir = a[0];
  if (!dir || !fs.existsSync(path.join(dir, "index.html"))) { console.error("用法：node room.mjs 套件的資料夾 [--load a.i2m,b.i2m] [--db 檔] [--port 4612] [--rtt 60] [--mbps 50]\n套件用 img2movie export nomen --out 資料夾 做"); process.exit(1); }
  try {
    const R = await startRoom({ port: Number(val("--port")) || 4612, dir, dbFile: val("--db"), quiet: !a.includes("-v") }); for (const f of (val("--load") || "").split(",").filter(Boolean)) console.log(`放進 ${path.basename(f)}：${(await sendScene(R.H, f, { fast: true })).messages} 則`);
    Object.assign(R.H, { ahead: 0, real: true }); Object.assign(R.H.net, { rtt: Number(val("--rtt")) || 0, rate: (Number(val("--mbps")) || 0) * 125000 }); console.log(`本機房間：${R.url}　屋主：${R.url}?op=1　兩個訪客：${R.url}?n=2　狀態：${R.url}__ctl/state`);
  } catch (e) { console.error(e && e.code === "EADDRINUSE" ? "這個埠有人在用了（是不是已經開著一個？）" : e); process.exit(1); }
}
