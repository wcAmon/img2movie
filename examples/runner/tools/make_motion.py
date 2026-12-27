#!/usr/bin/env python3
"""跑過來 → 跳過矮牆 → 減速停下 → 雙手撐膝喘氣 → 站直，做成一個 9.4 秒的片段。
底子用內建的片段，只有它們沒有的部分（騰空、撐膝、呼吸）自己寫關鍵格。要做別的動作：把這支複製到 films/名字/tools/ 改。

執行（2 秒）：python3 examples/runner/tools/make_motion.py [輸出的資料夾]
影片裡寫 "motion": "motion/run-jump-rest"。最後印的「矮牆放在哪裡」「停在哪裡」是從 "at" 往前幾公尺（標準身材；別的身高照比例）。
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../../../tools/motion"))      # 骨架、曲線、反算、釘腳都在那裡的 rig.py
from rig import *

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(HERE, "../motion/run-jump-rest"))
OFF, LAND = 56, 72                                       # 右腳離地、左腳落地：在空中 16 格＝0.53 秒
STOP = 112                                               # 差不多停下來
LEAN, REST_ON, REST_OFF, UPRIGHT = 120, 147, 198, 226    # 開始彎腰、手撐好、開始起身、站直
END = 282
run, walk, idle = Source("run", 44, 149), Source("walk", 180, 239), Source("idle")
hip, q, step = np.zeros((END, 3)), np.zeros((END, 30, 4)), np.zeros(END)      # step：這一格往前幾公尺

# ---------- 1. 底子：每一格取自哪一段的第幾格 ----------
# 跑到第 104 格起跳；騰空的時候跑步幾乎停著等（16 格只前進 5 格）；落地後跑兩步，換成 walk 最後停下來的那兩步
run_at = lambda n: np.interp(n, [0, 56, 72, 80, 85, 93, 97, 111], [48, 104, 109, 115.5, 119, 126, 130, 143])
walk_at = lambda n: np.interp(n, [86, 97, 111, 123, 134, 148], [177, 189, 204, 218, 232, 238.9])
slower = curve([(0, 1), (72, 1), (82, 0.97), (92, 0.80), (100, 0.86)])         # 落地以後一步比一步短
for n in range(END):
    h, a = run.at(run_at(n))
    d = (run.at(run_at(n - 1))[0] - h)[2] * slower(n)
    u = ramp(n, 88, 98)
    if u > 0:
        h2, a2 = walk.at(walk_at(n))
        d = d * (1 - u) + (walk.at(walk_at(n - 1))[0] - h2)[2] * 1.08 * u
        h, a = h * (1 - u) + h2 * u, mix(a, a2, u)
    hip[n], q[n], step[n] = h, a, d

# ---------- 2. 騰空：等速往前，高低是真的拋物線 ----------
for n in range(OFF - 7, LAND + 6):
    u = ramp(n, OFF - 7, OFF) * (1 - ramp(n, LAND, LAND + 6))
    step[n] = step[n] * (1 - u) + 3.32 / 30 * u
hip[:, 2] = -np.cumsum(step)
y = hip[:, 1].copy()
T, up, land = LAND - OFF, 1.0, 0.978                     # 起跳時骨盆多高（腳尖蹬直）、落地時多高（膝蓋微彎）
v = (land - up) / T + GRAVITY * T / 2                    # 起跳的速度由騰空幾格決定
before = curve([(48, y[48], y[49] - y[48]), (52, 0.875, 0), (OFF, up, v)])                                             # 先蹲一點再蹬
after = curve([(LAND, land, v - GRAVITY * T), (LAND + 4, 0.828, 0), (85, 0.906, 0.004), (90, y[90], y[91] - y[90])])      # 落地往下沉，再站起來
for n in range(48, 91):
    t = n - OFF
    hip[n, 1] = before(n) if t <= 0 else up + v * t - GRAVITY / 2 * t * t if n <= LAND else after(n)

# ---------- 3. 上半身加料：手臂擺大一點、騰空時張開、身體往前傾 ----------
phase = lambda n: np.interp(n, [-5, 6, 17, 27, 38, 49, 72, 85, 97, 111, 128], np.pi * np.arange(-2, 9))      # 每踩一步加 π；雙數是左腳
swing = curve([(16, 21), (56, 24), (66, 16), (72, 14), (88, 15), (108, 6), (124, 0)])
spread = curve([(49, 0), (61, 1), (66, 1), (82, 0)])
lean = curve([(16, -5), (46, -5), (52, -8), (62, -9), (72, -4), (80, -6), (92, 1), (116, 0)])
for n in range(END):
    c, s, k = np.cos(phase(n)), spread(n), 1 - ramp(n, 98, 128)
    bend(q[n], "RightArm", swing(n) * c + 14 * s, 0, 30 * s)
    bend(q[n], "LeftArm", -swing(n) * c + 4 * s, 0, -34 * s)
    bend(q[n], "RightForeArm", 0, (-16 - 6 * c) * k - 24 * s, 0)
    bend(q[n], "LeftForeArm", 0, (16 - 6 * c) * k + 30 * s, 0)
    for joint, part in (("Spine1", 0.5), ("Spine2", 0.5), ("Neck1", -0.5), ("Head", -0.4)):
        bend(q[n], joint, lean(n) * part, 0, 0)

# ---------- 4. 撐膝喘氣、站直 ----------
breath = np.sin(np.cumsum([2 * np.pi / curve([(0, 26), (166, 27), (206, 34), (END, 62)])(n) for n in range(END)]))      # 一口氣 26 格，慢慢緩下來
breath *= [curve([(116, 0), (144, 1), (186, 0.85), (216, 0.75), (246, 0.5), (END, 0.35)])(n) for n in range(END)]
STOOP = {"Hips": -33, "Spine1": -5, "Spine2": -8, "Chest": -12.5, "Neck1": 12, "Neck2": 8, "Head": 8}                     # 每一節往前彎幾度（負的）；脖子抬回來看前面的地
down = lambda n: ramp(n, LEAN, REST_ON - 2) * (1 - ramp(n, REST_OFF, UPRIGHT))
for n in range(LEAN, END):
    stand = idle.at(20 + 0.8 * max(0, n - REST_OFF))[1]
    for joint, e in (("RightArm", (0, 12, -75)), ("LeftArm", (0, -12, 75)), ("RightForeArm", (0, 22, 0)), ("LeftForeArm", (0, -22, 0))):
        stand[J[joint]] = mix(stand[J[joint]], euler(*e), 0.7)
    q[n] = mix(q[n], stand, ramp(n, REST_OFF + 4, UPRIGHT + 6))
    neck = ramp(n, LEAN + 5, REST_ON) * (1 - ramp(n, REST_OFF - 2, UPRIGHT - 4))                                          # 脖子晚一點跟上
    for joint, x in STOOP.items():
        q[n, J[joint]] = mix(q[n, J[joint]], euler(x, 0, 0), neck if joint in ("Neck1", "Neck2", "Head") else down(n))
    b = breath[n]
    for joint, x in (("Chest", 2.6), ("Spine2", 1.4), ("Neck1", -1.6)):
        bend(q[n], joint, x * b, 0, 0, own=True)
    bend(q[n], "RightShoulder", 0, 0, 2.6 * b)
    bend(q[n], "LeftShoulder", 0, 0, -2.6 * b)

# ---------- 5. 每一步踩在哪裡 ----------
toes = fk(hip, q)[0][:, [25, 29]]
mid = (toes[111:119, 1, 2].mean() + toes[123:135, 0, 2].mean()) / 2                                                       # 停下來的地方：兩腳的中間
steps = [("L", 0, 2), ("R", 6, 12), ("L", 17, 22), ("R", 27, 33), ("L", 38, 45),
         ("R", 49, OFF, {"heel": [(49, 0), (52, 4), (54, 24), (55, 48), (56, 72)]}),                                      # 起跳：蹬到腳尖
         ("L", LAND, 81), ("R", 85, 93), ("L", 97, 114),
         ("R", 111, END, {"at": [0.153, mid + 0.02], "heading": -9, "flat": True}),                                       # 最後兩腳與肩同寬，腳尖微微朝外
         ("L", 123, END, {"at": [-0.153, mid - 0.02], "heading": 9, "flat": True})]
for n in range(STOP, END):                                                                                               # 站定以後，骨盆回到兩腳中間；撐膝的時候往後坐、往下沉
    u, k = ramp(n, STOP, STOP + 20), down(n)
    stand = np.array([0.008 * np.sin(n / 40), 0.998 - 0.022 * (1 - ramp(n, UPRIGHT - 4, UPRIGHT + 16)), mid + 0.115])
    low = np.array([0, 0.842 + 0.006 * breath[n], mid + 0.115 + 0.22])
    hip[n] = (hip[n] * (1 - u) + stand * u) * (1 - k) + low * k
short, when = plant(hip, q, steps)

# ---------- 6. 騰空的腿：自己寫關鍵格，頭尾接上踩地的樣子和速度 ----------
def in_air(side, a, b, keys):
    """keys：(第幾格, 大腿往前抬、往外張, 膝蓋彎, 腳尖往上)，度"""
    m = -1 if side == "L" else 1
    pose = [(n, euler(up, 0, out * m), euler(-knee, 0, 0), euler(foot, 0, 0)) for n, up, out, knee, foot in keys]
    for i, j in enumerate(LEG[side][:3]):
        f = turns([(a, q[a, j])] + [(p[0], p[1 + i]) for p in pose] + [(b, q[b, j])], log(mul(inv(q[a - 1, j]), q[a, j])), log(mul(inv(q[b, j]), q[b + 1, j])))
        for n in range(a + 1, b):
            q[n, j] = f(n)
    q[a + 1:b, LEG[side][3]] = euler(4, 0, 0)

in_air("L", 47, LAND, [(52, 36, 4, 108, 6), (57, 76, 3, 100, 8), (62, 92, 3, 74, 6), (67, 70, 2, 34, 2)])                 # 前腿：抬高、往前伸
in_air("R", OFF, 78, [(59, -22, 8, 46, -30), (63, 0, 16, 106, -18), (67, 24, 18, 116, -4), (72, 30, 10, 98, 2)])          # 後腿：收起來跟過去

# ---------- 7. 手撐在膝蓋上 ----------
reach = 0
for n in range(LEAN, UPRIGHT + 2):
    k = ramp(n, LEAN + 3, REST_ON) * (1 - ramp(n, REST_OFF + 3, UPRIGHT - 2))
    p, _ = fk(hip[n], q[n])
    for s in "LR" if k > 0 else "":
        m, (a, b, c, _) = 1 if s == "R" else -1, LEG[s]
        thigh, shin = unit(p[b] - p[a]), unit(p[c] - p[b])
        back = np.array([0.10 * m, 0.55, -0.85])
        back = unit(back - thigh * np.dot(back, thigh))                                                                  # 手背朝前上方
        hand = palm(s, thigh * 0.45 + shin * 0.62 + [0.30 * m, 0, 0], back)                                              # 手指順著膝蓋往下、往外
        r = arm(hip[n], q[n], s, p[b] - thigh * 0.046 + rotate(hand, [0, 1, 0]) * 0.037, hand, np.array([0.75 * m, 0.10, 0.65]), k)
        reach = max(reach, r if k == 1 else 0)

# ---------- 8. 檢查、存檔 ----------
save(OUT, hip, q, "跑過來、跳過矮牆、停下、雙手撐膝喘氣、站直（tools/make_motion.py 做的）")
report(hip, q, steps)
print(f"  起跳骨盆高 {up:.2f}、最高 {hip[OFF:LAND, 1].max():.2f}；腿最多差 {short * 100:.1f} 公分才踩得到（第 {when} 格）；撐膝時手臂伸到 {reach * 100:.0f}%")
p, w = fk(hip, q)
soles = [(n, *(p[n, j] + rotate(w[n, j], x))) for s in "LR" for n in range(OFF - 8, LAND + 6) for j, pts in ((LEG[s][2], SOLE), (LEG[s][3], [TIP])) for x in pts]
wide, tall = 0.30, 0.46
gap = lambda c: min(y - tall for _, _, y, z in soles if abs(-z - c) < wide / 2 + 0.04)
best = max(np.arange(-toes[OFF, 1, 2] + 0.8, -toes[OFF, 1, 2] + 1.9, 0.01), key=gap)
print(f"  矮牆（高 {tall}、厚 {wide}）放在前面 {best:.2f} 公尺：腳底離牆頂最少 {gap(best) * 100:.0f} 公分。停在前面 {-hip[-1][2]:.2f} 公尺")
print("  第幾秒：起跳 %.2f、落地 %.2f、彎腰 %.2f、撐好 %.2f、起身 %.2f、站直 %.2f" % tuple(t / 30 for t in (OFF, LAND, LEAN, REST_ON, REST_OFF, UPRIGHT)))
print("→ " + OUT)
