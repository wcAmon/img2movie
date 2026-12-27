#!/usr/bin/env python3
"""四個人的動作：每個人一整段（走進來 → 腳步轉身 → 站著 → 走進門），存成 ../motion/<名字>，第一格要放在哪裡寫在 ../motion/placing.json（people.py 會讀）。
走路用內建片段（run、walk、stroll），中間站著和轉身的腳步是這裡算的：踩著的腳釘在地上，離骨盆太遠就自動抬腳跟。
尺寸都是影片裡的世界座標（公尺，正面 -Z 的反方向是 +Z）；朝向和影片的 turn 一樣（0 是 -Z，往左是正的）。
執行：python3 films/restaurant/make/motion.py"""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "../../../tools/motion"))
from rig import *
OUT = os.path.normpath(os.path.join(HERE, "../motion")); FPS = 30; END = int(13.3 * FPS)
LEGS = {"girl": .722, "dad": .995, "mom": .900, "grandpa": .946}      # 腿長 ÷ 標準身材（用 check --at 量：走了幾公尺 ÷ 片段裡走了幾公尺）
Y = np.array([0, 1.0, 0]); fr = lambda sec: int(round(sec * FPS))

class Clip:                                              # 內建片段；像引擎一樣把高度對好（腳尖慢下來的時候剛好踩著地）
    def __init__(self, name):
        self.hip, self.q = load(name); p, _ = fk(self.hip, self.q); hs = []
        for s in "LR": t = p[:, LEG[s][3]]; hs += list(t[1:, 1][np.linalg.norm(np.diff(t, axis=0), axis=1) * 30 < .25])
        if len(hs) > 8: self.hip = self.hip + [0, TOE_Y - np.percentile(hs, 12.5), 0]
    def at(self, sec):
        f = min(max(sec * 30, 0), len(self.hip) - 1.001); i, u = int(f), f - int(f); return self.hip[i] * (1 - u) + self.hip[i + 1] * u, mix(self.q[i], self.q[i + 1], u)
CLIP = {k: Clip(k) for k in ("run", "walk", "stroll", "idle")}

def place(clip, a, b, head, pin, xz, S):
    """把片段的 a–b 秒轉成往 head 走，第 pin 秒的骨盆放在世界的 xz → f(秒) → 骨盆、關節（單位：標準身材）"""
    c = CLIP[clip]; d = c.at(b)[0] - c.at(a)[0]; r = axis(Y, head - np.degrees(np.arctan2(-d[0], -d[2]))); o = c.at(pin)[0] * [1, 0, 1]; to = np.array([xz[0] / S, 0, xz[1] / S])
    def f(sec): h, q = c.at(sec); q = q.copy(); q[0] = mul(r, q[0]); return rotate(r, h - o) + to, q
    return f

def stance(x, z, h, side, S, w=.098):                    # 站在 (x, z) 朝 h：那隻腳的腳尖關節在哪裡
    a = np.radians(h); f = np.array([-np.sin(a), -np.cos(a)]); r = np.array([np.cos(a), -np.sin(a)]); return tuple(np.array([x, z]) + (f * .105 + r * w * (1 if side == "R" else -1)) * S)

class Act:
    """n0：從第幾格開始自己算腳（走路已經停穩）；come(秒) 是走進來的樣子；stand：[(格, (x, z), 朝向)]"""
    def __init__(self, name, come, n0):
        self.name, self.S, self.come, self.n0 = name, LEGS[name], come, n0; h, q = come(n0 / FPS); p, w = fk(h, q); self.start = {s: (p[LEG[s][3]] * self.S, heading(w[LEG[s][2]]), w[LEG[s][2]], q[LEG[s][3]]) for s in "LR"}
        self.moves = {"L": [], "R": []}; self.hips = [(n0, (h[0] * self.S, h[2] * self.S))]; self.face = [(n0, float(heading(q[0])))]; self.leave = None; self.extra = lambda n, q: None
    def step(self, side, a, b, xz, h): self.moves[side].append((a, b, xz, h))
    def go(self, n, x, z, h, first="L", dur=15, gap=3, splay=5, feet=None):
        """第 n 格開始，兩步走到 (x, z)、朝 h"""
        for i, s in enumerate((first, "R" if first == "L" else "L")):
            a = n + i * (dur + gap); to, hh = (feet[s] if feet else (stance(x, z, h, s, self.S), h + (splay if s == "L" else -splay))); self.step(s, a, a + dur, to, hh)
        self.pose(n - 3, *self.hips[-1][1], self.face[-1][1]); self.pose(n + 2 * dur + gap + 1, x, z, h)
    def pose(self, n, x, z, h): self.hips.append((n, (x, z))); self.face.append((n, h))
    def out(self, n1, clip, frm, head, x, z, speed=1.0, dur=15, first="L"):
        """第 n1 格開始用片段走出去；走之前先把腳踩到片段第一格的位置"""
        f = place(clip, frm, 8, head, frm, (x, z), self.S); h, q = f(frm); p, w = fk(h, q); feet = {s: ((p[LEG[s][3]][0] * self.S, p[LEG[s][3]][2] * self.S), float(heading(w[LEG[s][2]]))) for s in "LR"}
        self.go(n1 - 2 * dur - 6, x, z, float(heading(q[0])), first=first, dur=dur, feet=feet); self.leave = (n1, lambda n: f(frm + (n - n1) / FPS * speed))
    def save(self, note, low=.03):
        S, n0 = self.S, self.n0; hip, q = np.zeros((END, 3)), np.zeros((END, 30, 4)); path, turn = curve([(n, np.array(p) / S) for n, p in self.hips]), curve(self.face); worst = (0, 0); held = {"L": 0., "R": 0.}; moving = [(a, b) for s in "LR" for a, b, *_ in self.moves[s]]; n1 = self.leave[0] if self.leave else END; idle = CLIP["idle"]; h0 = idle.at(0)[0]
        for n in range(END):
            if n < n0: hip[n], q[n] = self.come(n / FPS); self.extra(n, q[n]); continue
            if n >= n1: hip[n], q[n] = self.leave[1](n); self.extra(n, q[n]); continue
            u = (n * .9 / 30) % 15.6; u = u if u < 7.8 else 15.6 - u; hi, a = idle.at(u); a = a.copy(); r = axis(Y, turn(n)); a[0] = mul(r, a[0]); busy = max([ramp(n, x - 8, x) * (1 - ramp(n, y, y + 12)) for x, y in moving] or [0]); x, z = path(n); sway = rotate(r, (hi - h0) * [1, 0, 1]) * (1 - busy)
            hh = np.array([x, .990 - low * busy, z]) + sway; A = self.come(min(n, n0 + 12) / FPS); k = ramp(n, n0, n0 + 20); hh, qq = A[0] * (1 - k) + hh * k, mix(A[1], a, k)
            if self.leave: B = self.leave[1](n1); k = ramp(n, n1 - 16, n1); hh, qq = hh * (1 - k) + B[0] * k, mix(qq, B[1], k)
            self.extra(n, qq)
            for s in "LR":
                at, face, flat0, toe0 = self.start[s]; at, y0, up, u, since = np.array([at[0], at[2]]), at[1] / S, 0., None, n - n0
                for a, b, to, h in self.moves[s]:
                    if n >= b: at, face, since, y0 = np.array(to), h, 999, TOE_Y; continue
                    if n > a: u = (n - a) / (b - a); e = ease(u); at, face, up, since, y0 = at + (np.array(to) - at) * e, face + (h - face) * e, np.sin(np.pi * u), 999, TOE_Y
                    break
                tb = LEG[s][3]; toe = np.array([at[0] / S, (y0 if since < 999 else TOE_Y) + .055 * up, at[1] / S])
                def ankle(pt): f = euler(pt, face, 0); return toe - rotate(f, BONE[tb]), f
                if u is None:
                    hj = fk(hh, qq)[0][LEG[s][0]]; pt = 0.
                    while pt > -48 and np.linalg.norm(ankle(pt)[0] - hj) > .846: pt -= 1.
                    held[s] = pt
                else: pt = float(curve([(0, held[s], -60 if held[s] < -5 else 0), (.28, min(held[s], -24) - 6), (.78, 9), (1, 0)])(u))
                foot, f = ankle(pt); bend_toe = euler(max(0, -pt) * .8, 0, 0)
                if since < 14: k = ramp(since, 0, 14); f = mix(flat0, f, k); foot = toe - rotate(f, BONE[tb]); bend_toe = mix(toe0, bend_toe, k)
                short = leg(hh, qq, s, foot, f, bend_toe)
                if u is None and short > worst[0]: worst = (short, n)
            hip[n], q[n] = hh, qq
        save(os.path.join(OUT, self.name), hip, q, note)
        y0 = float(heading(q[0, 0])); v = hip[-1] - hip[0]; way = float(np.degrees(np.arctan2(-v[0], -v[2])))      # 和引擎（engine/anim/take.cpp）同一條規則：從頭到尾平均面向走的方向（差 15 度以內），turn 就是走的方向；不然是第一格的朝向
        if np.hypot(v[0], v[2]) > .4 and abs(np.mean([(float(heading(a)) - way + 180) % 360 - 180 for a in q[:, 0]])) < 15: y0 = way
        p, _ = fk(hip, q); slip = []
        for s, a, b in find_steps(hip, q):
            t = p[a:b + 1, LEG[s][3]][:, [0, 2]] * S; slip.append((round(float(np.linalg.norm(t - t.mean(0), axis=1).max()) * 100, 1), s, a, b))
        print(f"{self.name}：踩著的時候腿最多差 {worst[0]*100:.1f} 公分（第 {worst[1]} 格）；踩著的腳最多移動 {max(slip)}")
        return {"at": [round(hip[0, 0] * S, 4), round(hip[0, 2] * S, 4)], "turn": round(y0, 2)}, hip, q, S

def simple(clip, a, head, target, S, speed=1.0): f = place(clip, a, 8, head, 8, target, S); return lambda t: f(min(8, a + t * speed))
PLACE = {}; exec(open(os.path.join(HERE, "acts.py")).read()); json.dump(PLACE, open(os.path.join(OUT, "placing.json"), "w"), ensure_ascii=False, indent=1)
