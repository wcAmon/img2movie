// 測速：照影片的每個鏡頭各播三秒，再走一段路，記下每秒幾格、裡面算到多大；最後固定大小量一格要多少時間。
// 用法：addSpeed(window.scene, 存結果的函式)，會在標題旁邊多一顆「測速」
const wait = (ms) => new Promise((r) => setTimeout(r, ms)), pick = (a, k) => { const s = [...a].sort((x, y) => x - y); return s[Math.min(s.length - 1, Math.floor(s.length * k))]; };
export async function speed({ E, S, go, seek, camera, me }, tell = () => {}) {
  const R = E.R, gl = E.G.gl, rows = [], frames = (ms) => new Promise((done) => { const d = []; let t0 = 0, last = 0; const f = (t) => { if (!t0) t0 = t; else d.push(t - last); last = t; if (t - t0 < ms) requestAnimationFrame(f); else done(d); }; requestAnimationFrame(f); });
  const note = async (name, ms) => { tell(name); await wait(500); const d = await frames(ms), avg = d.reduce((a, b) => a + b, 0) / d.length; rows.push({ name, fps: +(1000 / avg).toFixed(1), slow: +pick(d, 0.95).toFixed(1), w: R.tex.A.w, h: R.tex.A.h }); };
  const was = { t: S.t, mode: S.mode, play: S.play }; go("film"); S.play = true; seek(0); tell("熱身"); await wait(5000);      // 先讓畫面大小自己調到跑得動
  for (const q of E.M.shots || []) { seek(q.from + 0.05); await note(q.name, Math.min(3000, (q.to - q.from) * 1000 - 600)); }
  seek(8); go("walk"); const end = performance.now() + 4200, turn = () => { me.yaw += 0.006; if (performance.now() < end) requestAnimationFrame(turn); }; turn(); await note("走路轉身", 3000);
  // 固定 960×540、一次畫幾格再等顯示卡做完：和螢幕更新率無關，不同機器可以直接比
  tell("固定大小"); const w = R.tex.A.w, h = R.tex.A.h, px = new Uint8Array(4), fixed = []; S.play = false; go("film");
  for (const t of [3, 15.5, 24.5]) { seek(t); await wait(400); const c = camera(0); R.resize(960, 540); const some = (n) => { for (let i = 0; i < n; i++) R.render({ ...c, pos: [c.pos[0] + 0.004 * (i % 3), c.pos[1], c.pos[2]] }, t, 16, 9); gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, px); }; some(4); const ms = []; for (let k = 0; k < 3; k++) { const a = performance.now(); some(6); ms.push((performance.now() - a) / 6); } fixed.push({ t, ms: +pick(ms, 0.4).toFixed(1) }); R.resize(w, h); S.dirty = true; }
  seek(was.t); go(was.mode); S.play = was.play; const all = rows.map((r) => r.fps);
  return { at: new Date().toISOString(), scene: E.M.title, gpu: E.G.name, device: navigator.userAgent, screen: [screen.width, screen.height, devicePixelRatio], load: E.T, quality: R.Q.shadow > 3000 ? "high" : "low", rows, fixed, worst: Math.min(...all), median: pick(all, 0.5) };
}
export function addSpeed(scene, save) {
  const b = document.createElement("button"), box = document.createElement("section"); b.textContent = "測速"; b.style.cssText = "background:var(--face);border:1px solid var(--line);font-size:14px;padding:0 12px;text-shadow:none"; document.querySelector("#head").append(b); box.className = "box"; box.hidden = true; box.setAttribute("role", "status"); box.style.cssText = "position:fixed;z-index:3;left:50%;top:14vh;transform:translateX(-50%);width:min(420px,calc(100vw - 24px));max-height:70vh;overflow:auto;padding:14px 18px;font-size:15px"; document.body.append(box);
  const p = (t, big) => { const e = document.createElement("p"); e.textContent = t; e.style.cssText = big ? "margin:0 0 6px;font-size:22px;font-weight:700" : "margin:4px 0;color:var(--dim)"; box.append(e); return e; };
  b.addEventListener("click", async () => {
    b.disabled = true; box.hidden = false; box.replaceChildren(); p("測速中，大約四十秒", true); const line = p("準備中"); let r = null; try { r = await speed(scene, (t) => { line.textContent = t; }); } catch (e) { box.replaceChildren(); p("測不完", true); p(String(e && e.message || e)); b.disabled = false; return; }
    let ok = false; try { ok = await save(r); } catch (e) { console.warn(e); } window.result = r; box.replaceChildren(); p(`一般每秒 ${Math.round(r.median)} 格，最慢 ${Math.round(r.worst)} 格`, true); for (const q of r.rows) p(`${q.name}：每秒 ${Math.round(q.fps)} 格，算 ${q.w}×${q.h}`); p(`固定 960×540 畫一格：${r.fixed.map((f) => f.ms + " 毫秒").join("、")}`); p(ok ? "結果已經存好，不用抄。" : "結果沒有存成功，請把這個畫面截圖。");
    const x = document.createElement("button"); x.className = "do"; x.textContent = "關掉"; x.style.marginTop = "8px"; x.addEventListener("click", () => { box.hidden = true; }); box.append(x); b.disabled = false;
  });
}
