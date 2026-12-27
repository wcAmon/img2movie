#!/usr/bin/env python3
"""跑進來 → 跳過矮牆 → 減速停下 → 雙手撐膝喘氣 → 站直。做成一個片段：motion/run-jump-rest（每秒 30 格）。

底子是內建的 run（跑、落地後兩步）、walk（最後兩步停下）、idle（站著）；跳躍的腿、撐膝、呼吸是自己寫的關鍵格。
骨盆的前進和高低另外算：跳起來那一段是真的拋物線。每一步踩在哪裡先定好，再反算腿的角度，所以踩著的腳不會滑。
座標：公尺，往前是 -Z（存檔時才換成片段的 +Z）。執行：python3 examples/runner/tools/make_motion.py
"""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import *

HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "../motion/run-jump-rest")
K = 16                     # 前面多跑幾格（下面的格數都是 K=0 時的，用 k() 換算）
S = 64 - K                 # 從 run 的第幾格開始
k_ = lambda n: n + K
TO, TD = k_(40), k_(56)    # 右腳離地的最後一格、左腳落地的第一格 → 在空中 0.53 秒
LEAN0, LEAN1 = k_(104), k_(131)               # 開始彎腰、手撐好
UP0, UP1, END = k_(182), k_(210), k_(266)     # 開始站起來、站直、結束
G = 9.81 / 900             # 重力：公尺／格²

# ---------- 小工具 ----------
def curve(keys):
    """(格, 值[, 每格的速度]) → 三次曲線；沒寫速度就取兩邊的平均"""
    k = [(a[0], np.asarray(a[1], float), None if len(a) < 3 else np.asarray(a[2], float)) for a in keys]; T = [a[0] for a in k]; V = []
    for i, (t, y, v) in enumerate(k):
        if v is None:
            if i == 0 or i == len(k) - 1: v = np.zeros_like(y)
            else: v = (k[i+1][1] - k[i-1][1]) / (k[i+1][0] - k[i-1][0])
        V.append(v)
    def f(n):
        if n <= T[0]: return k[0][1]
        if n >= T[-1]: return k[-1][1]
        i = max(j for j in range(len(T) - 1) if T[j] <= n); h = T[i+1] - T[i]; u = (n - T[i]) / h
        return (2*u**3-3*u**2+1) * k[i][1] + (u**3-2*u**2+u) * h * V[i] + (-2*u**3+3*u**2) * k[i+1][1] + (u**3-u**2) * h * V[i+1]
    return f
def log(q):
    q = np.asarray(q, float); q = q * (1 if q[3] >= 0 else -1); s = np.linalg.norm(q[:3]); return q[:3] * (2 if s < 1e-8 else 2 * np.arctan2(s, q[3]) / s)
def exp(v):
    a = np.linalg.norm(v); return np.array([0, 0, 0, 1.0]) if a < 1e-9 else np.append(v / a * np.sin(a / 2), np.cos(a / 2))
def qcurve(keys, v0=None, v1=None):
    """(格, 四元數) → 平滑的轉動；v0、v1：頭尾的角速度（弧度／格，局部座標）"""
    T = [k[0] for k in keys]; Q = [norm(k[1]) for k in keys]; D = [log(qmul(conj(Q[i]), Q[i+1])) for i in range(len(Q) - 1)]; V = []
    for i in range(len(Q)):
        if i == 0: V.append(np.zeros(3) if v0 is None else v0)
        elif i == len(Q) - 1: V.append(np.zeros(3) if v1 is None else v1)
        else: V.append(0.5 * (D[i-1] / (T[i] - T[i-1]) + D[i] / (T[i+1] - T[i])))
    def f(n):
        if n <= T[0]: return Q[0]
        if n >= T[-1]: return Q[-1]
        i = max(j for j in range(len(T) - 1) if T[j] <= n); h = T[i+1] - T[i]; u = (n - T[i]) / h
        return qmul(Q[i], exp((u**3-2*u**2+u) * h * V[i] + (-2*u**3+3*u**2) * D[i] + (u**3-u**2) * h * V[i+1]))
    return f
def smooth(x, w):
    k = np.hanning(2 * w + 3)[1:-1]; k /= k.sum(); p = np.pad(x, (w, w), mode="edge") if x.ndim == 1 else np.stack([np.pad(x[:, i], (w, w), mode="edge") for i in range(x.shape[1])], 1)
    return np.convolve(p, k, "valid") if x.ndim == 1 else np.stack([np.convolve(p[:, i], k, "valid") for i in range(x.shape[1])], 1)

class Src:
    """一段內建片段，轉成走直線（往 -Z），左右偏移歸零"""
    def __init__(s, name, a, b):
        hip, q = load(name); X = hip[a:b+1]; t = np.arange(len(X)); dx, dz = np.polyfit(t, X[:, 0], 1)[0], np.polyfit(t, X[:, 2], 1)[0]
        r = qy(-np.degrees(np.arctan2(-dx, -dz))) if np.hypot(dx, dz) * len(X) > 0.5 else qy(0); s.hip = rot(r, hip - np.array([hip[a, 0], 0, hip[a, 2]])); s.q = q.copy(); s.q[:, 0] = qmul(r, q[:, 0]); s.hip[:, 0] -= smooth(s.hip[:, 0], 22)
    def at(s, f):
        f = min(max(f, 0), len(s.hip) - 1.001); i = int(f); u = f - i; return s.hip[i] * (1 - u) + s.hip[i+1] * u, nlerp(s.q[i], s.q[i+1], u)

run, walk, idle = Src("run", 44, 149), Src("walk", 180, 239), Src("idle", 0, 200)

# ---------- 1. 底子：每一格取自哪裡 ----------
rmap = lambda n: S + n if n <= TO else 104 + (n - TO) * 5 / 16 if n <= TD else float(np.interp(n - K, [56, 64, 69, 77, 81, 95], [109, 115.5, 119, 126, 130, 143]))
wmap = lambda n: float(np.interp(n - K, [70, 81, 95, 107, 118, 132], [177, 189, 204, 218, 232, 238.9]))
hip = np.zeros((END, 3)); q = np.zeros((END, 30, 4)); step = np.zeros(END)                          # step：這一格往前走多少
slow = curve([(0, 1.0), (TD, 1.0), (k_(66), 0.97), (k_(76), 0.80), (k_(84), 0.86)])                              # 落地以後一步比一步短
for n in range(END):
    def one(src, m):
        h, a = src.at(m(n)); h0, _ = src.at(m(n - 1) if n else m(n) - 1); return h, a, -(h[2] - h0[2])
    h, a, d = one(run, rmap)
    if n > k_(72):
        h2, a2, d2 = one(walk, wmap); u = ease((n - k_(73)) / 10); h = h * (1 - u) + h2 * u; a = nlerp(a, a2, u); d = d * slow(n) * (1 - u) + d2 * 1.08 * u
    else: d = d * slow(n)
    hip[n] = h; q[n] = a; step[n] = d
FLY = 3.25 / 30; pre = step[TO-6:TO].mean()
for n in range(TO - 7, TD + 6):                                                                       # 空中：等速前進
    u = ease((n - TO + 7) / 7) if n < TO else 1 if n <= TD else 1 - ease((n - TD) / 6); step[n] = step[n] * (1 - u) + FLY * u
hip[:, 2] = -np.cumsum(step)
# 高低：起跳前蹲一點、蹬直、拋物線、落地吸收
y0, V0 = 1.012, 0.0845; yb = hip[:, 1].copy(); ya = curve([(k_(32), yb[k_(32)], yb[k_(33)] - yb[k_(32)]), (k_(36), 0.868, 0), (TO, y0, V0)]); yl = y0 + V0 * (TD - TO) - G / 2 * (TD - TO) ** 2; yc = curve([(TD, yl, V0 - G * (TD - TO)), (TD + 4, 0.822, 0), (k_(69), 0.898, 0.004), (k_(74), yb[k_(74)], yb[k_(75)] - yb[k_(74)])])
for n in range(k_(32), k_(75)): hip[n, 1] = ya(n) if n <= TO else y0 + V0 * (n - TO) - G / 2 * (n - TO) ** 2 if n <= TD else yc(n)
print(f"起跳骨盆高 {y0:.2f}、最高 {hip[TO:TD,1].max():.2f}、落地 {yl:.2f}；空中往前 {-(hip[TD,2]-hip[TO,2]):.2f} 公尺")

# ---------- 2. 上半身加料：手臂擺大一點、跳的時候張開、身體往前傾 ----------
phase = lambda n: float(np.interp(n - K, [-21, -10, 1, 11, 22, 33, 56, 69, 81, 95, 112], np.pi * np.array([-2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8])))      # 0：左腳落地（右手在前）
K_ = lambda ks: curve([(k_(a), b) for a, b in ks]); amp = K_([(0, 21), (40, 24), (50, 16), (56, 14), (72, 15), (92, 6), (108, 0)]); jump = K_([(33, 0), (45, 1), (50, 1), (66, 0)]); lean = K_([(0, -5), (30, -5), (36, -8), (46, -9), (56, -4), (64, -6), (76, 1), (100, 0)])
def add(n, name, e): q[n, I[name]] = norm(qmul(q[n, I[name]], euler(e)))                              # 在自己的座標再轉
def pre_(n, name, e): q[n, I[name]] = norm(qmul(euler(e), q[n, I[name]]))                             # 在上一節的座標轉
for n in range(END):
    c = np.cos(phase(n)) * amp(n); J = jump(n)
    pre_(n, "RightArm", [c + 14 * J, 0, 30 * J]); pre_(n, "LeftArm", [-c + 4 * J, 0, -34 * J])
    e = ease((k_(112) - n) / 30); pre_(n, "RightForeArm", [0, (-16 - 6 * np.cos(phase(n))) * e - 24 * J, 0]); pre_(n, "LeftForeArm", [0, (16 - 6 * np.cos(phase(n))) * e + 30 * J, 0])
    pre_(n, "Spine1", [lean(n) * 0.5, 0, 0]); pre_(n, "Spine2", [lean(n) * 0.5, 0, 0]); pre_(n, "Neck1", [-lean(n) * 0.5, 0, 0]); pre_(n, "Head", [-lean(n) * 0.4, 0, 0])

# ---------- 3. 撐膝的姿勢、呼吸、站直 ----------
FEET = {}                                                                                              # 最後兩隻腳站的地方，第 4 步填
LX, LY, LZ = 0.0, 0.835, 0.215                                                                         # 撐膝時骨盆：高、往後退多少（相對兩腳腳尖的中間）
sg = lambda n, a, b: float(ease((n - a) / (b - a)))
def bend(n): return sg(n, LEAN0, LEAN1 - 2) * (1 - sg(n, UP0, UP1))
breath_ph = np.zeros(END); per = curve([(0, 26), (k_(150), 27), (k_(190), 34), (END, 62)])
for n in range(1, END): breath_ph[n] = breath_ph[n-1] + 2 * np.pi / per(n)
ba = K_([(100, 0), (128, 1), (170, 0.85), (200, 0.75), (230, 0.5), (266, 0.35)])
breath = np.array([np.sin(breath_ph[n]) * ba(n) for n in range(END)])
idleq = [idle.at(20 + 0.8 * max(0, n - UP0))[1].copy() for n in range(END)]
for a in idleq:
    for nm, e in (("RightArm", [0, 12, -75]), ("LeftArm", [0, -12, 75]), ("RightForeArm", [0, 22, 0]), ("LeftForeArm", [0, -22, 0])): a[I[nm]] = nlerp(a[I[nm]], euler(e), 0.7)
POSE = {"Hips": [-33, 0, 0], "Spine1": [-5, 0, 0], "Spine2": [-8, 0, 0], "Chest": [-12.5, 0, 0], "Neck1": [12, 0, 0], "Neck2": [8, 0, 0], "Head": [8, 0, 0], "LeftShoulder": [0, 0, 4], "RightShoulder": [0, 0, -4]}
for n in range(LEAN0, END):
    k = bend(n); s = sg(n, UP0 + 4, UP1 + 6) if n > UP0 else 0
    late = sg(n, LEAN0 + 5, LEAN1) * (1 - sg(n, UP0 - 2, UP1 - 4))                                     # 脖子晚一點
    base = q[n].copy()
    if n > UP0: base = nlerp(base, idleq[n], s)
    if n > UP0: base[0] = nlerp(q[n, 0], idleq[n][0], s)
    for nm, e in POSE.items(): j = I[nm]; base[j] = nlerp(base[j], euler(e), late if nm in ("Neck1", "Neck2", "Head") else k)
    q[n] = base
    b = breath[n]; add(n, "Chest", [2.6 * b, 0, 0]); add(n, "Spine2", [1.4 * b, 0, 0]); add(n, "Neck1", [-1.6 * b, 0, 0]); pre_(n, "RightShoulder", [0, 0, 2.6 * b]); pre_(n, "LeftShoulder", [0, 0, -2.6 * b])
    t = sg(n, UP1 - 6, UP1 + 16); pre_(n, "Hips", [0, -5 * t, 0]); pre_(n, "Spine2", [0, -5 * t, 0]); pre_(n, "Chest", [0, -5 * t, 0])      # 站直以後身體轉一點朝鏡頭（他的右邊）

# ---------- 4. 每一步踩在哪裡 ----------
CON = [(s, max(0, k_(a)), min(k_(b), END - 1)) for s, a, b in (("L", -21, -14), ("R", -10, -4), ("L", 1, 6), ("R", 11, 17), ("L", 22, 29), ("R", 33, 40), ("L", 56, 65), ("R", 69, 77), ("L", 81, 98), ("R", 95, 999), ("L", 107, 999))]
LEG = {"L": (22, 23, 24, 25), "R": (26, 27, 28, 29)}; SOLE = np.array([[0, -.0964, .078], [0, -.0964, -.136]])      # 相對腳踝：腳跟底、前掌底
HEEL_TOP = 0.0
p0 = np.zeros((END, 30, 3)); w0 = np.zeros((END, 30, 4))
for n in range(END): p0[n], w0[n] = fk(hip[n], q[n])
tgt = {}                                                                                                # (腳, 開始, 結束) → 腳尖位置、腳掌水平朝向
for c in CON:
    s, a, b = c; t = LEG[s][3]; m = p0[a:min(b, k_(118)) + 1, t].mean(0); y = float(np.mean([yaw(w0[n, LEG[s][2]]) for n in range(a, min(b, k_(118)) + 1)])); tgt[c] = [np.array([m[0], TOE_Y, m[2]]), y]
R_, L_ = CON[-2], CON[-1]; mid = (tgt[R_][0] + tgt[L_][0]) / 2
tgt[R_] = [np.array([0.150, TOE_Y, mid[2] + 0.02]), -9.0]; tgt[L_] = [np.array([-0.150, TOE_Y, mid[2] - 0.02]), 9.0]      # 最後兩腳與肩同寬，腳尖微微朝外
# 站定以後，骨盆跟著兩隻腳走（重心在兩腳中間）
c0 = np.array([0, 0, mid[2]])
for n in range(k_(96), END):
    k = bend(n); u = sg(n, k_(96), k_(116)); stand = np.array([0.008 * np.sin(n / 40), 0.988 - 0.022 * (1 - sg(n, UP1 - 4, UP1 + 16)), c0[2] + 0.122]); low = np.array([0.0, LY + 0.006 * breath[n], c0[2] + 0.122 + LZ])
    hip[n] = hip[n] * (1 - u) + stand * u; hip[n] = hip[n] * (1 - k) + low * k if n >= LEAN0 else hip[n]
for n in range(END): p0[n], w0[n] = fk(hip[n], q[n])

# ---------- 5. 反算腿 ----------
A1, A2 = np.linalg.norm(OFF[23]), np.linalg.norm(OFF[24]); REACH = (A1 + A2) * 0.997; worst = {}
def leg(n, s, ankle, fq, toe_local=None):
    """髖關節照骨盆，腳踝放到 ankle、腳掌轉到 fq；膝蓋維持原來彎的方向"""
    a, b, c, d = LEG[s]; P, W = fk(hip[n], q[n]); H = P[a]; v = ankle - H; L = np.linalg.norm(v)
    if L > REACH: worst[s] = max(worst.get(s, (0, 0)), (round(L - REACH, 4), n)); ankle = H + v / L * REACH; L = REACH
    v = v / np.linalg.norm(v); fwd = rot(fq, [0, 0, -1.0]); fwd = norm(fwd * [1, 0, 1]); fwd = norm(fwd - v * np.dot(fwd, v)); pole = P[b] - H; pole = pole - v * np.dot(pole, v); dt = np.dot(pole, fwd); pole = norm((pole - fwd * min(dt, 0)) * 0.7 + fwd * 0.10)      # 腿快伸直時改用腳尖的方向，膝蓋才不會突然翻到另一邊
    cs = (A1*A1 + L*L - A2*A2) / (2 * A1 * L); K = H + v * A1 * cs + pole * A1 * np.sqrt(max(0, 1 - cs*cs))
    r1 = qmul(between(P[b] - H, K - H), W[a]); r2 = qmul(between(rot(qmul(between(P[b] - H, K - H), W[b]), OFF[c]), ankle - K), qmul(between(P[b] - H, K - H), W[b]))
    q[n, a] = norm(qmul(conj(W[0]), r1)); q[n, b] = norm(qmul(conj(r1), r2)); q[n, c] = norm(qmul(conj(r2), fq))
    if toe_local is not None: q[n, d] = toe_local
def flat(y): return qy(y)
def foot_in_contact(n, s, c):
    """踩著的時候：腳尖釘在定好的位置；腳跟照原來的動作抬起，但不會低過地面"""
    P, y = tgt[c]; f = LEG[s][2]; e = toeuler(w0[n, f]); pitch = min(0.0, e[0]) if n > c[1] + 1 else e[0]      # 負的：腳跟抬起
    last = c[2] - n; k = 1.0 if last < 4 and c[2] < END - 1 else 0.6 if c[2] < END - 1 else 0.0
    if c[2] == END - 1: pitch = pitch * (1 - sg(n, c[1], c[1] + 8))
    if c == ("R", k_(33), TO): pitch, k = float(np.interp(n - K, [33, 36, 38, 39, 40], [0, -4, -22, -42, -64])), 1.0                    # 起跳：蹬到腳尖
    fq = qmul(qy(y + (e[1] - y) * (0.35 if c[2] < END - 1 else 0)), qx(min(0.0, pitch) * k)); return P - rot(fq, OFF[LEG[s][3]]), fq, euler([max(0.0, -toeuler(fq)[0]) * 0.9, 0, 0])
sol = {"L": {}, "R": {}}
for s in "LR":
    cs = [c for c in CON if c[0] == s]
    for c in cs:
        for n in range(c[1], c[2] + 1): sol[s][n] = foot_in_contact(n, s, c)
    f, t = LEG[s][2], LEG[s][3]
    for n in range(END):                                                                                 # 擺動：原來的軌跡加上前後兩步的修正量，慢慢換過去
        if n in sol[s]: continue
        pc = [c for c in cs if c[2] < n]; nc = [c for c in cs if c[1] > n]
        def off(c, m): a, fq, _ = sol[s][m]; return a - p0[m, f], qmul(fq, conj(w0[m, f]))
        o0 = off(pc[-1], pc[-1][2]) if pc else None; o1 = off(nc[0], nc[0][1]) if nc else None
        if o0 is None: o0 = o1
        if o1 is None: o1 = o0
        a, b = (pc[-1][2] if pc else 0), (nc[0][1] if nc else END); u = float(ease((n - a) / (b - a))); d = o0[0] * (1 - u) + o1[0] * u; dq = nlerp(o0[1], o1[1], u)
        fq = norm(qmul(dq, w0[n, f])); ank = p0[n, f] + d; 
        tl = nlerp(sol[s][a][2] if pc else q[n, t], q[n, t], float(ease((n - a) / 5))); x_ = (n - a) / (b - a); lift = (0.045 if a in (k_(65), k_(77)) else 0.02) * np.sin(np.pi * min(1, x_ ** 0.7))
        ank = ank + np.array([0, lift, 0]); tip = OFF[t] + rot(tl, [0, -.0314, -.080]); low = min((ank + rot(fq, x))[1] for x in [*SOLE, tip]); need = 0.004 + 0.03 * np.sin(np.pi * x_); ank = ank + np.array([0, max(0.0, need - low), 0]); sol[s][n] = (ank, fq, tl)
for n in range(END):
    for s in "LR":
        if TO < n < TD: continue
        leg(n, s, *sol[s][n])

# ---------- 6. 空中的腿：關節角度的關鍵格 ----------
def author(s, a, b, keys):
    """第 a 格到第 b 格用 keys（格, 大腿, 小腿, 腳）；頭尾接反算出來的樣子，速度也接起來"""
    ids = LEG[s]; m = -1 if s == "L" else 1
    for i, j in enumerate(ids[:3]):
        ks = [(a, q[a, j])] + [(k_(k[0]), euler([k[1+i][0], k[1+i][1] * m, k[1+i][2] * m])) for k in keys] + [(b, q[b, j])]
        f = qcurve(ks, log(qmul(conj(q[a-1, j]), q[a, j])), log(qmul(conj(q[b, j]), q[b+1, j])))
        for n in range(a + 1, b): q[n, j] = f(n)
    for n in range(a + 1, b): q[n, ids[3]] = euler([4, 0, 0])
author("L", k_(31), TD, [(36, [36, 0, 4], [-108, 0, 0], [6, 0, 0]), (41, [76, 0, 3], [-100, 0, 0], [8, 0, 0]), (46, [92, 0, 3], [-74, 0, 0], [6, 0, 0]), (51, [70, 0, 2], [-34, 0, 0], [2, 0, 0])])
author("R", TO, k_(62), [(43, [-22, 0, 8], [-46, 0, 0], [-30, 0, 0]), (47, [0, 0, 16], [-106, 0, 0], [-18, 0, 0]), (51, [24, 0, 18], [-116, 0, 0], [-4, 0, 0]), (56, [30, 0, 10], [-98, 0, 0], [2, 0, 0])])

# ---------- 7. 手撐在膝蓋上 ----------
B1, B2 = np.linalg.norm(OFF[18]), np.linalg.norm(OFF[19]); arm_reach = []
for n in range(LEAN0, UP1 + 2):
    w = sg(n, LEAN0 + 3, LEAN1) * (1 - sg(n, UP0 + 3, UP1 - 2))
    if w <= 0: continue
    P, W = fk(hip[n], q[n])
    for s, (sh, ar, fo, ha), (lg, sn) in (("R", (16, 17, 18, 19), (26, 27)), ("L", (10, 11, 12, 13), (22, 23))):
        m = 1 if s == "R" else -1; th = norm(P[sn] - P[lg]); up = norm(np.array([0.10 * m, 0.55, -0.85])); up = norm(up - th * np.dot(up, th))
        sh_ = norm(P[sn + 1] - P[sn]); F = norm(th * 0.45 + sh_ * 0.62 + np.array([0.30 * m, 0, 0])); Y = norm(up - F * np.dot(up, F)); X = F * m; Z = np.cross(X, Y); M = np.stack([X, Y, Z], 1)
        tr = np.trace(M); hq = np.array([M[2,1]-M[1,2], M[0,2]-M[2,0], M[1,0]-M[0,1], 1 + tr]); hq = norm(hq)
        palm = P[sn] - th * 0.045 + Y * 0.036; wr = palm - rot(hq, [0.069 * m, -0.024, -0.005]); H = P[ar]; v = wr - H; L = np.linalg.norm(v); arm_reach.append((round(L / (B1 + B2), 3), n))
        if L > (B1 + B2) * 0.995: wr = H + v / L * (B1 + B2) * 0.995; L = (B1 + B2) * 0.995; v = wr - H
        v = v / L; pole = norm(np.array([0.75 * m, 0.10, 0.65])); pole = norm(pole - v * np.dot(pole, v)); cs = (B1*B1 + L*L - B2*B2) / (2 * B1 * L); E = H + v * B1 * cs + pole * B1 * np.sqrt(max(0, 1 - cs*cs))
        # 手臂的扭轉：手肘彎的平面決定
        def frame(d, n_): Zc = norm(np.cross(d, n_)); return np.stack([d, np.cross(Zc, d), Zc], 1)
        bn = norm(np.cross(E - H, wr - E))
        def toq(M): return norm(np.array([M[2,1]-M[1,2], M[0,2]-M[2,0], M[1,0]-M[0,1], 1 + np.trace(M)])) if np.trace(M) > -0.99 else norm(np.array([M[0,1]+M[1,0], 1 - M[0,0] + M[1,1] - M[2,2], M[1,2]+M[2,1], M[0,2]-M[2,0]]))
        # T 字站姿：右手臂沿 +X，手肘彎的軸是 +Y（往前彎）；左邊鏡射
        up_ax = bn if s == "R" else -bn
        def limb(d): X_ = norm(d) * m; Y_ = norm((bn if s == "R" else bn) * (1 if s == "R" else -1)); Y_ = norm(Y_ - X_ * np.dot(X_, Y_)); return toq(np.stack([X_, Y_, np.cross(X_, Y_)], 1))
        q1, q2 = limb(E - H), limb(wr - E); la, lf, lh = qmul(conj(W[sh]), q1), qmul(conj(q1), q2), qmul(conj(q2), hq)
        q[n, ar] = nlerp(q[n, ar], la, w); q[n, fo] = nlerp(q[n, fo], lf, w); q[n, ha] = nlerp(q[n, ha], lh, w)

# ---------- 8. 檢查，存檔 ----------
P, W = fks(hip, q); fw = -P[:, :, 2]
for s in "LR":
    t = LEG[s][3]; v = np.linalg.norm(np.diff(P[:, t][:, [0, 2]], axis=0), axis=1) * 30
    print({"L": "左", "R": "右"}[s], "踩著的時候腳尖最快", {f"{c[1]}-{c[2]}": round(float(v[c[1]:c[2]].max()), 3) for c in CON if c[0] == s}, "公尺／秒；前面", {c[1]: round(float(-tgt[c][0][2]), 2) for c in CON if c[0] == s})
if worst: print("腿不夠長：", worst)
print('撐膝時手臂伸多直（1 是全直）：', [a for a, n in arm_reach if n in (LEAN1 + 5, LEAN1 + 25, UP0 - 5)])
low = []
for n in range(END):
    for s in "LR":
        f = LEG[s][2]; pts = [P[n, f] + rot(W[n, f], x) for x in SOLE] + [P[n, LEG[s][3]] + rot(W[n, LEG[s][3]], [0, -.0314, -.075])]; low.append((n, s, min(x[1] for x in pts), [(-x[2], x[1]) for x in pts]))
print("鞋底最低：", min(low, key=lambda x: x[2])[:3])
# 矮牆放哪裡：兩隻腳都越過去、離牆最遠的位置
WH, WT = 0.46, 0.28; best = None
for c in np.arange(fw[TO, 29] + 0.8, fw[TO, 29] + 1.9, 0.01):
    m = min([y - WH for n, s, _, pts in low if TO - 8 < n < TD + 6 for x, y in pts if c - WT/2 - 0.04 < x < c + WT/2 + 0.04] or [9]); best = max(best or (-9, 0), (m, c))
print(f"矮牆高 {WH}、厚 {WT}：中心放在前面 {best[1]:.2f} 公尺，腳底離牆頂至少 {best[0]*100:.0f} 公分；起跳腳尖在 {fw[TO,29]:.2f}、落地腳尖在 {fw[TD,25]:.2f}")
print("走了", round(float(fw[-1, 0] - fw[0, 0]), 2), "公尺；停下的位置", round(float(fw[-1, 0]), 2), "；長", END / 30, "秒")
save(OUT, hip, q, "跑進來、跳過矮牆、停下、雙手撐膝喘氣、站直（tools/make_motion.py 做的）")
json.dump({"wall": float(best[1]), "stop": float(fw[-1, 0]), "frames": END, "events": {"takeoff": TO / 30, "land": TD / 30, "lean": LEAN0 / 30, "rest": LEAN1 / 30, "up": UP0 / 30, "upright": UP1 / 30, "end": (END - 1) / 30}, "start": float(fw[0, 0]), "takeoff": float(fw[TO, 29]), "land": float(fw[TD, 25])}, open(os.path.join(HERE, "motion.json"), "w"))
