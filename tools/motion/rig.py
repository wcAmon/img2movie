#!/usr/bin/env python3
"""自己寫動作片段的工具箱：骨架、轉動、平滑曲線、反算腿和手臂、把腳釘在地上、讀寫片段。需要 Python 3 和 numpy。

一段動作是兩個陣列，每秒 30 格：
  hip[格, 3]      骨盆在哪裡（公尺）
  q[格, 30, 4]    每個關節相對上一節轉了多少（四元數 x y z w）；完全不轉就是 T 字姿勢
座標和影片一樣：往前是 -Z、他的右邊是 +X、Y 向上，地面 0。身材是標準的（站直時骨盆離地 1.01 公尺），引擎會照每個人的腿長縮放。
euler(x, y, z) 的三個數字和影片裡 "pose" 的一樣，docs/skills/motion/SKILL.md 那張表可以直接用。

看一段現成的動作（哪幾格踩著地、走多快、骨盆多高）：python3 tools/motion/rig.py run
做一段新的：照抄 examples/runner/tools/make_motion.py
"""
import os
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
GRAVITY = 9.81 / 900      # 公尺／格²：人在空中，骨盆每一格往下的速度就多這麼多

# 30 個關節：名字、接在第幾個後面、T 字姿勢時的位置。檔案裡就照這個次序
JOINTS = [
    ("Hips", -1, 0.0000, 1.0099, 0.0000),
    ("Spine1", 0, 0.0000, 1.0599, 0.0005),
    ("Spine2", 1, 0.0000, 1.1313, 0.0008),
    ("Chest", 2, 0.0000, 1.2069, 0.0090),
    ("Neck1", 3, 0.0000, 1.4699, 0.0145),
    ("Neck2", 4, 0.0000, 1.5470, -0.0085),
    ("Head", 5, 0.0000, 1.6083, -0.0280),
    ("Jaw", 6, 0.0000, 1.6130, -0.0480),
    ("LeftEye", 6, -0.0295, 1.6758, -0.1070),
    ("RightEye", 6, 0.0295, 1.6758, -0.1070),
    ("LeftShoulder", 3, -0.0151, 1.4466, -0.0046),
    ("LeftArm", 10, -0.1655, 1.4411, 0.0123),
    ("LeftForeArm", 11, -0.4529, 1.4411, 0.0123),
    ("LeftHand", 12, -0.7239, 1.4411, 0.0123),
    ("LeftHandThumbEnd", 13, -0.8171, 1.4190, -0.0736),
    ("LeftHandMiddleEnd", 13, -0.9026, 1.4375, 0.0151),
    ("RightShoulder", 3, 0.0151, 1.4466, -0.0046),
    ("RightArm", 16, 0.1655, 1.4411, 0.0123),
    ("RightForeArm", 17, 0.4529, 1.4411, 0.0123),
    ("RightHand", 18, 0.7239, 1.4411, 0.0123),
    ("RightHandThumbEnd", 19, 0.8171, 1.4190, -0.0736),
    ("RightHandMiddleEnd", 19, 0.9026, 1.4375, 0.0151),
    ("LeftLeg", 0, -0.1000, 0.9261, -0.0236),
    ("LeftShin", 22, -0.1000, 0.4944, -0.0156),
    ("LeftFoot", 23, -0.1000, 0.0732, 0.0192),
    ("LeftToeBase", 24, -0.1000, 0.0119, -0.1097),
    ("RightLeg", 0, 0.1000, 0.9261, -0.0236),
    ("RightShin", 26, 0.1000, 0.4944, -0.0156),
    ("RightFoot", 27, 0.1000, 0.0732, 0.0192),
    ("RightToeBase", 28, 0.1000, 0.0119, -0.1097),
]
J = {name: i for i, (name, *_) in enumerate(JOINTS)}
PARENT = [p for _, p, *_ in JOINTS]
REST = np.array([xyz for _, _, *xyz in JOINTS])
BONE = np.array([REST[j] - (REST[p] if p >= 0 else 0) for j, p in enumerate(PARENT)])      # 從上一節看過去，這一節在哪裡
LEG = {"L": (22, 23, 24, 25), "R": (26, 27, 28, 29)}                                       # 大腿、小腿、腳、腳趾
ARM = {"L": (10, 11, 12, 13), "R": (16, 17, 18, 19)}                                       # 鎖骨、上臂、前臂、手
SOLE = np.array([[0, -0.0732, 0.070], [0, -0.0732, -0.125]])                               # 從腳踝看：腳跟底、前掌底
TIP = np.array([0, -0.0119, -0.075])                                                       # 從腳趾關節看：鞋尖底
TOE_Y = REST[25][1]


# ---------- 轉動 ----------
def mul(a, b):
    """先轉 b、再轉 a"""
    ax, ay, az, aw = np.moveaxis(np.asarray(a, float), -1, 0)
    bx, by, bz, bw = np.moveaxis(np.asarray(b, float), -1, 0)
    return np.stack([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz], -1)


def inv(q):
    return np.asarray(q, float) * np.array([-1, -1, -1, 1.0])


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def rotate(q, v):
    q, v = np.asarray(q, float), np.asarray(v, float)
    t = 2 * np.cross(q[..., :3], v)
    return v + q[..., 3:4] * t + np.cross(q[..., :3], t)


def axis(v, deg):
    h = np.radians(deg) / 2
    return np.append(unit(v) * np.sin(h), np.cos(h))


def euler(x, y, z):
    """影片裡 "pose" 的三個數字（度）→ 四元數"""
    return mul(mul(axis([0, 1, 0], y), axis([1, 0, 0], x)), axis([0, 0, 1], z))


def angles(q):
    """euler 的反過來：四元數 → 三個數字（度）"""
    q = np.asarray(q, float)
    X, Y, Z = (rotate(q, np.broadcast_to(np.eye(3)[i], q.shape[:-1] + (3,))) for i in range(3))
    return np.degrees(np.stack([np.arcsin(np.clip(-Z[..., 1], -1, 1)), np.arctan2(Z[..., 0], Z[..., 2]), np.arctan2(X[..., 1], Y[..., 1])], -1))


def between(a, b):
    """把方向 a 轉到方向 b 的最短轉動"""
    a, b = unit(a), unit(b)
    d = float(np.dot(a, b))
    return axis([1, 0, 0], 180) if d < -0.99999 else unit(np.append(np.cross(a, b), 1 + d))


def frame(x, y):
    """+X 指向 x、+Y 盡量指向 y 的轉動"""
    x = unit(x)
    y = unit(np.asarray(y, float) - x * np.dot(x, y))
    m = np.stack([x, y, np.cross(x, y)], 1)
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0], [m[1, 0] + m[0, 1], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[2, 0] + m[0, 2], m[2, 1] + m[1, 2], m[2, 2] - m[0, 0] - m[1, 1], 0],
                  [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]]])
    return np.linalg.eigh(k)[1][:, 3]


def mix(a, b, u):
    """兩個轉動中間；u 0 是 a、1 是 b"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    return unit(a + (b * np.where(np.sum(a * b, -1, keepdims=True) < 0, -1.0, 1.0) - a) * u)


def heading(q):
    """水平朝哪裡（度；0 是 -Z，往左是正的）"""
    f = rotate(q, np.array([0, 0, -1.0]))
    return np.degrees(np.arctan2(-f[..., 0], -f[..., 2]))


def log(q):
    q = np.asarray(q, float) * (1 if q[3] >= 0 else -1)
    s = np.linalg.norm(q[:3])
    return q[:3] * (2 if s < 1e-8 else 2 * np.arctan2(s, q[3]) / s)


def exp(v):
    a = np.linalg.norm(v)
    return np.array([0, 0, 0, 1.0]) if a < 1e-9 else np.append(v / a * np.sin(a / 2), np.cos(a / 2))


# ---------- 隨時間變 ----------
def ease(u):
    u = np.clip(u, 0, 1)
    return u * u * (3 - 2 * u)


def ramp(n, a, b):
    """第 a 格是 0、第 b 格是 1，中間慢進慢出"""
    return float(ease((n - a) / (b - a)))


def curve(keys):
    """[(格, 值), …] → 經過每一點的平滑曲線 f(格)。可以多寫第三個數「這一格的速度」；沒寫就取前後兩點的平均，頭尾是 0"""
    t = [k[0] for k in keys]
    y = [np.asarray(k[1], float) for k in keys]
    v = [np.asarray(k[2], float) if len(k) > 2 else np.zeros_like(y[i]) if i in (0, len(keys) - 1) else (y[i + 1] - y[i - 1]) / (t[i + 1] - t[i - 1]) for i, k in enumerate(keys)]

    def f(n):
        if n <= t[0] or n >= t[-1]:
            return y[0] if n <= t[0] else y[-1]
        i = max(j for j in range(len(t) - 1) if t[j] <= n)
        h = t[i + 1] - t[i]
        u = (n - t[i]) / h
        return (2 * u**3 - 3 * u**2 + 1) * y[i] + (u**3 - 2 * u**2 + u) * h * v[i] + (3 * u**2 - 2 * u**3) * y[i + 1] + (u**3 - u**2) * h * v[i + 1]
    return f


def turns(keys, start=0, end=0):
    """[(格, 四元數), …] → 平滑的轉動 f(格)，經過每一格不停頓。start、end：頭尾的轉速（log(mul(inv(前一格), 後一格))），接在別的動作中間才不會頓一下"""
    t = [k[0] for k in keys]
    y = [unit(k[1]) for k in keys]
    d = [log(mul(inv(y[i]), y[i + 1])) for i in range(len(y) - 1)]
    v = [start + np.zeros(3)] + [0.5 * (d[i - 1] / (t[i] - t[i - 1]) + d[i] / (t[i + 1] - t[i])) for i in range(1, len(y) - 1)] + [end + np.zeros(3)]

    def f(n):
        if n <= t[0] or n >= t[-1]:
            return y[0] if n <= t[0] else y[-1]
        i = max(j for j in range(len(t) - 1) if t[j] <= n)
        h = t[i + 1] - t[i]
        u = (n - t[i]) / h
        return mul(y[i], exp((u**3 - 2 * u**2 + u) * h * v[i] + (3 * u**2 - 2 * u**3) * d[i] + (u**3 - u**2) * h * v[i + 1]))
    return f


def smooth(x, w):
    """前後各 w 格的加權平均"""
    k = np.hanning(2 * w + 3)[1:-1]
    return np.convolve(np.pad(x, (w, w), mode="edge"), k / k.sum(), "valid")


# ---------- 讀、寫 ----------
def load(name):
    """內建片段的名字，或片段的資料夾 → hip, q"""
    d = name if os.path.isdir(name) else os.path.join(ROOT, "assets/motion", name)
    p = np.fromfile(os.path.join(d, "root_positions.f32"), np.float32).reshape(-1, 3).astype(float)
    r = np.fromfile(os.path.join(d, "local_rotations_xyzw.f32"), np.float32).reshape(-1, 30, 4).astype(float)
    return p * [-1, 1, -1], r * [-1, 1, -1, 1]                       # 檔案裡的人面向 +Z、左邊是 +X


def save(folder, hip, q, note=""):
    os.makedirs(folder, exist_ok=True)
    r = unit(q)
    for t in range(1, len(r)):
        r[t] *= np.where(np.sum(r[t] * r[t - 1], -1, keepdims=True) < 0, -1, 1)
    (np.asarray(hip) * [-1, 1, -1]).astype(np.float32).tofile(os.path.join(folder, "root_positions.f32"))
    (r * [-1, 1, -1, 1]).astype(np.float32).tofile(os.path.join(folder, "local_rotations_xyzw.f32"))
    if note:
        open(os.path.join(folder, "prompt.txt"), "w").write(note + "\n")


class Source:
    """現成片段的第 a 到 b 格，擺正成往正前方直直走、不左右飄。at(格) 可以有小數 → 骨盆、30 個關節"""

    def __init__(self, name, a=0, b=10**9):
        hip, q = load(name)
        p = hip[a:b + 1]
        dx, dz = (np.polyfit(np.arange(len(p)), p[:, i], 1)[0] for i in (0, 2))
        r = axis([0, 1, 0], -np.degrees(np.arctan2(-dx, -dz)) if np.hypot(dx, dz) * len(p) > 0.5 else 0)
        self.hip = rotate(r, hip - [hip[a, 0], 0, hip[a, 2]])
        self.hip[:, 0] -= smooth(self.hip[:, 0], 22)
        self.q = q.copy()
        self.q[:, 0] = mul(r, q[:, 0])

    def at(self, f):
        f = min(max(f, 0), len(self.hip) - 1.001)
        i, u = int(f), f - int(f)
        return self.hip[i] * (1 - u) + self.hip[i + 1] * u, mix(self.q[i], self.q[i + 1], u)


# ---------- 骨架 ----------
def fk(hip, q):
    """每個關節在哪裡、朝哪裡（世界）。可以是一格，也可以是一整段"""
    q = np.asarray(q, float)
    p, w = np.zeros(q.shape[:-1] + (3,)), np.zeros_like(q)
    for j, g in enumerate(PARENT):
        p[..., j, :] = hip if g < 0 else p[..., g, :] + rotate(w[..., g, :], np.broadcast_to(BONE[j], p[..., g, :].shape))
        w[..., j, :] = q[..., j, :] if g < 0 else unit(mul(w[..., g, :], q[..., j, :]))
    return p, w


def bend(q, joint, x, y, z, own=False):
    """在這一格原來的樣子上再轉一點。整節照身體的方向轉；own=True 照它自己現在的方向轉"""
    e, j = euler(x, y, z), J[joint]
    q[j] = unit(mul(q[j], e) if own else mul(e, q[j]))


def leg(hip, q, side, ankle, foot, toe=None):
    """反算一條腿（一格，直接改 q）：腳踝放到 ankle、腳掌轉到 foot（世界），膝蓋維持原來彎的方向。搆不到就伸直，回傳差幾公尺"""
    a, b, c, d = LEG[side]
    p, w = fk(hip, q)
    A, B = np.linalg.norm(BONE[b]), np.linalg.norm(BONE[c])
    v = ankle - p[a]
    far = np.linalg.norm(v)
    L = min(far, (A + B) * 0.997)
    v = unit(v)
    ankle = p[a] + v * L
    front = rotate(foot, [0, 0, -1.0]) * [1, 0, 1]
    front = unit(front - v * np.dot(front, v))
    pole = p[b] - p[a]
    pole = pole - v * np.dot(pole, v)
    pole = unit((pole - front * min(np.dot(pole, front), 0)) * 0.7 + front * 0.10)      # 腿快伸直時改用腳尖的方向，膝蓋才不會突然翻到後面
    cs = (A * A + L * L - B * B) / (2 * A * L)
    knee = p[a] + v * A * cs + pole * A * np.sqrt(max(0, 1 - cs * cs))
    r = between(p[b] - p[a], knee - p[a])
    thigh, shin = mul(r, w[a]), mul(r, w[b])
    shin = mul(between(rotate(shin, BONE[c]), ankle - knee), shin)
    q[a], q[b], q[c] = unit(mul(inv(w[0]), thigh)), unit(mul(inv(thigh), shin)), unit(mul(inv(shin), foot))
    if toe is not None:
        q[d] = toe
    return far - L


def palm(side, fingers, back):
    """手掌的轉動（世界）：手指指向 fingers、手背朝 back"""
    return frame(np.asarray(fingers, float) * (1 if side == "R" else -1), back)


def arm(hip, q, side, center, hand, elbow, weight=1.0):
    """反算一隻手臂（一格，直接改 q）：手掌中心放到 center、手掌轉到 hand（palm() 的結果），手肘往 elbow 的方向凸。weight：和原來的動作混多少。
    回傳手臂伸多直：1 是全直，超過 1 就是搆不到"""
    s, a, b, c = ARM[side]
    m = 1 if side == "R" else -1
    p, w = fk(hip, q)
    A, B = np.linalg.norm(BONE[b]), np.linalg.norm(BONE[c])
    wrist = np.asarray(center, float) - rotate(hand, [0.069 * m, -0.024, -0.005])
    v = wrist - p[a]
    straight = np.linalg.norm(v) / (A + B)
    L = min(np.linalg.norm(v), (A + B) * 0.995)
    v = unit(v)
    wrist = p[a] + v * L
    pole = unit(elbow - v * np.dot(elbow, v))
    cs = (A * A + L * L - B * B) / (2 * A * L)
    mid = p[a] + v * A * cs + pole * A * np.sqrt(max(0, 1 - cs * cs))
    n = np.cross(mid - p[a], wrist - mid) * m                       # 手肘彎的軸：T 字姿勢時兩隻手都是 +Y
    up, fore = frame((mid - p[a]) * m, n), frame((wrist - mid) * m, n)
    for j, local in ((a, mul(inv(w[s]), up)), (b, mul(inv(up), fore)), (c, mul(inv(fore), hand))):
        q[j] = mix(q[j], local, weight)
    return straight


# ---------- 踩地 ----------
def find_steps(hip, q):
    """哪隻腳從第幾格到第幾格踩著地（腳尖夠低、夠慢）→ [("L", 開始, 結束), …]，照時間排"""
    p, _ = fk(hip, q)
    r = []
    for s in "LR":
        t = p[:, LEG[s][3]]
        v = np.linalg.norm(np.gradient(t, axis=0), axis=1) * 30
        on = (v < 0.9) & (t[:, 1] < np.percentile(t[:, 1], 10) + 0.05)
        i = 0
        while i < len(on):
            e = i
            while e < len(on) and on[e]:
                e += 1
            if e - i >= 4:
                r.append((s, i, e - 1))
            i = max(e, i + 1)
    return sorted(r, key=lambda c: c[1])


def plant(hip, q, steps):
    """把腳釘在地上（直接改 q）。steps：[(哪隻腳, 第幾格踩下, 第幾格離地, {選項}), …]，照時間排；最後一步寫到最後一格。
    踩著的時候腳尖不動，腳跟照原來的動作抬；兩步中間照原來的軌跡走，加上前後兩步的修正量慢慢換過去，而且不會低過地面。
    選項：at [x, z] 踩在哪裡、heading 腳尖朝哪裡（度，往左是正的）、heel [(格, 腳跟抬幾度), …]、flat True 整個腳掌貼地。
    回傳踩著的時候腿最多差幾公尺才搆得到、在第幾格：超過 0.02 就把骨盆放低，或讓那一步踩近一點"""
    p, w = fk(hip, q)
    end = len(q)
    worst = (0, 0)
    for s in "LR":
        f, t = LEG[s][2], LEG[s][3]
        mine = [(a, min(b, end - 1), o[0] if o else {}) for side, a, b, *o in steps if side == s]
        pose = {}
        for a, b, o in mine:
            use = slice(a, max(a + 1, min(b, a + 14) + 1))
            at = o.get("at", p[use, t][:, [0, 2]].mean(0))
            y0 = o.get("heading", heading(w[use, f]).mean())
            heel = curve(o["heel"]) if "heel" in o else None
            for n in range(a, b + 1):
                x, y, _ = angles(w[n, f])
                if heel:
                    x = -heel(n)
                elif o.get("flat"):
                    x = 0
                else:
                    x = min(0.0, x) * (1.0 if b - n < 4 else 0.6)
                r = euler(x, y0 if o.get("flat") else y0 + (y - y0) * 0.35, 0)
                pose[n] = np.array([at[0], TOE_Y, at[1]]) - rotate(r, BONE[t]), r, euler(max(0.0, -x) * 0.9, 0, 0)
        for n in range(end):
            if n not in pose:
                before = [b for a, b, _ in mine if b < n]
                after = [a for a, b, _ in mine if a > n]
                a, b = before[-1] if before else after[0], after[0] if after else before[-1]
                u = ramp(n, before[-1] if before else -1, after[0] if after else end)
                off = [(pose[m][0] - p[m, f], mul(pose[m][1], inv(w[m, f]))) for m in (a, b)]
                r = unit(mul(mix(off[0][1], off[1][1], u), w[n, f]))
                at = p[n, f] + off[0][0] * (1 - u) + off[1][0] * u
                toe = mix(pose[a][2], q[n, t], ramp(n, a, a + 5)) if before else q[n, t]
                low = min((at + rotate(r, x))[1] for x in (*SOLE, BONE[t] + rotate(toe, TIP)))
                high = 0.004 + 0.03 * np.sin(np.pi * (n - a) / max(1, b - a))
                pose[n] = at + [0, max(0.0, high - low), 0], r, toe
        for n in range(end):
            short = leg(hip[n], q[n], s, *pose[n])
            if any(a <= n <= b for a, b, _ in mine):
                worst = max(worst, (short, n))
    return worst


def placing(hip, q, scale=1.0):
    """片段照影片的座標做好以後（走進來、停、轉身、走出去是一整段），角色的 at、turn 要寫多少，才會剛好落在那裡。scale：這個人的腿是標準身材的幾倍。
    引擎會把片段轉到 turn 的方向，這裡是同一條規則（engine/anim/take.cpp）：從頭到尾平均面向走的方向（差 15 度以內），turn 就是走的方向；不然是第一格的朝向"""
    v = hip[-1] - hip[0]; way = float(np.degrees(np.arctan2(-v[0], -v[2]))); turn = float(heading(q[0, 0]))
    if np.hypot(v[0], v[2]) > 0.4 and abs(np.mean([(float(heading(a)) - way + 180) % 360 - 180 for a in q[:, 0]])) < 15: turn = way
    return {"at": [round(float(hip[0, 0]) * scale, 4), round(float(hip[0, 2]) * scale, 4)], "turn": round(turn, 2)}


def report(hip, q, steps=None):
    """印出來檢查：每一步踩在哪裡、滑多快、鞋底最低到哪裡"""
    steps = steps or find_steps(hip, q)
    p, w = fk(hip, q)
    for s, a, b, *_ in steps:
        b = min(b, len(q) - 1)
        t = p[a:b + 1, LEG[s][3]]
        v = np.linalg.norm(np.diff(t[:, [0, 2]], axis=0), axis=1).max() * 30 if b > a else 0
        print(f"  {'左' if s == 'L' else '右'}腳 第 {a}–{b} 格踩著，腳尖在前面 {-t[:, 2].mean():.2f}、右邊 {t[:, 0].mean():.2f} 公尺，滑得最快每秒 {v * 100:.0f} 公分")
    low = [(min((p[n, LEG[s][2]] + rotate(w[n, LEG[s][2]], x))[1] for x in SOLE), n) for s in "LR" for n in range(len(q))]
    print(f"  全長 {len(q)} 格（{len(q) / 30:.2f} 秒）；骨盆從前面 {-hip[0][2]:.2f} 走到 {-hip[-1][2]:.2f} 公尺，高 {hip[:, 1].min():.2f}–{hip[:, 1].max():.2f}；鞋底最低 {min(low)[0] * 100:.1f} 公分（第 {min(low)[1]} 格）")


if __name__ == "__main__":
    for name in sys.argv[1:] or ["run"]:
        s = Source(name)
        print(name)
        report(s.hip, s.q)
        print("  每半秒走多快（公尺／秒）：" + " ".join(f"{-(s.hip[min(i + 15, len(s.hip) - 1), 2] - s.hip[i, 2]) * 2:.1f}" for i in range(0, len(s.hip) - 1, 15)))
