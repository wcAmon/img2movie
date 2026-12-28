#!/usr/bin/env python3
# 產生 ../film.json。改這一份，再跑一次：python3 build.py
# 尺寸都是從參考圖用 cam.py 量的（門面在 z=0，廣場往 +Z，鏡頭在 z=16）
import json, math, os, random, sys
import numpy as np
from cam import *; from img import load, sample; from trace import *
HERE = os.path.dirname(os.path.abspath(__file__))
R = lambda v, n=4: [R(e, n) for e in v] if isinstance(v, (list, tuple, np.ndarray)) else (round(float(v), n) + 0.0 if isinstance(v, (float, np.floating)) else v)
M, MAT, PLACE, ACT = {}, {}, [], []                      # models、materials、place、actors
def part(kind, dims, at=None, **k): d = {kind: R(dims)}; d.update({"at": R(at)} if at is not None else {}); d.update({a: R(b) for a, b in k.items()}); return d
def box(x0, y0, z0, x1, y1, z1, **k): return part("box", [abs(x1-x0), abs(y1-y0), abs(z1-z0)], [(x0+x1)/2, (y0+y1)/2, (z0+z1)/2], **k)      # 用兩個角落寫方塊
PLAIN = ("左店", "右樓", "後面的樓", "街屋一", "街屋二", "街屋三", "木箱", "木圍籬", "花台", "樹穴")      # 遠的、不要緊的：方塊不倒圓角。圓角很花三角形，網頁版的額度要留給字和海報
def shape(name, mat, parts, **k): M[name] = {"make": "shape", "material": mat, **k, "parts": [{**p, "round": 0} if name in PLAIN and "box" in p else p for p in parts]}
# 網頁版的材質表在蘋果的裝置上只放得下 170 種；引擎只在「整列材質和順序都一樣」時才共用，所以讓同一組房子先照同樣的順序把材質登記一遍（藏在牆裡的 2 公分方塊，看不到）
TOWN = ["米牆", "灰泥", "紅磚", "木", "深木", "暗紅木", "窗玻璃", "綠漆", "藍漆", "黃銅", "綠布", "遮陽布"]
CINEMA = ["紅木", "門玻璃", "暗紅木", "暗", "黃銅", "灰泥", "地毯", "米牆", "深木", "木板", "玻璃", "畫布", "字紅", "燈罩", "木", "鐵黑", "窗玻璃", "鐵皮", "綠漆"]
def palette(names, x, y, z): return [part("box", [.02, .02, .02], [x, y+.05*i, z], material=n, round=0) for i, n in enumerate(names)]
def put(model, at=(0, 0, 0), **k): PLACE.append({**({"id": k.pop("id")} if "id" in k else {}), "model": model, "at": R(at), **{a: R(b) for a, b in k.items()}})
def note(s): PLACE.append("// " + s)

# ───────────── 材質 ─────────────
MAT.update({
 "石板": {"from": "concrete", "color": "#cbb183", "color2": "#846342", "rough": 0.86, "scale": 0.8, "bump": 1.0, "x1": 0.95},
 "縫": {"from": "soil", "color": "#6a563e", "color2": "#43351f"},
 "遠地": {"from": "brick", "color": "#bba27c", "color2": "#a48864", "color3": "#7d6a50", "x1": 1.5, "x2": 1.02, "x3": 0.0, "rough": 0.88},
 "紅牆": {"from": "plaster", "color": "#7b4344", "color2": "#5e2e31", "rough": 0.9},
 "紅木": {"from": "wood", "color": "#592628", "color2": "#2c1216", "rough": 0.55, "bump": 0.55},
 "暗紅木": {"from": "wood", "color": "#4a201e", "color2": "#301311", "rough": 0.5, "bump": 0.55},
 "木": {"from": "wood", "color": "#7f5b36", "color2": "#3a2616", "rough": 0.62, "bump": 0.7},
 "木板": {"from": "wood", "color": "#94693d", "color2": "#4e331c", "rough": 0.62, "bump": 0.7},
 "深木": {"from": "wood", "color": "#6b4a2f", "color2": "#3f2917", "rough": 0.55, "bump": 0.6},
 "畫布": {"from": "plaster", "color": "#fff1c6", "color2": "#eec078", "scale": 0.42, "rough": 0.8, "bump": 0.25, "x1": 0.85},
 "字紅": {"from": "paint", "color": "#43020f", "color2": "#39020d", "rough": 1.0},
 "黃銅": {"from": "gold", "color": "#dcae55", "color2": "#7a5628", "rough": 0.24},
 "鐵黑": {"from": "iron", "color": "#4a443c", "color2": "#2c2722", "rough": 0.5},
 "燈泡": {"from": "light", "color": "#ffc466", "x1": 9}, "燈泡殼": {"from": "glass", "color": "#ffcf85"},
 "燈罩": {"from": "light", "color": "#ffbf6c", "x1": 3.0},
 "陶": {"from": "plaster", "color": "#bd6d44", "color2": "#97532f", "rough": 0.85},
 "白陶": {"from": "plaster", "color": "#e4dccb", "color2": "#c5bba6", "rough": 0.6},
 "繩子": {"from": "cloth", "color": "#a8272e", "rough": 0.8},
 "紙": {"from": "paint", "color": "#dedad2", "color2": "#d4cdc0", "rough": 0.7},
 "米牆": {"from": "plaster", "color": "#cbba98", "color2": "#b39b75"},
 "灰泥": {"from": "plaster", "color": "#ada08b", "color2": "#8e816c"},
 "紅磚": {"from": "brick", "color": "#985944", "color2": "#7c4336", "color3": "#b6a893"},
 "闊葉": {"from": "leaf", "color": "#729a58", "color2": "#a9bd78", "spec": 0.5},
 "灌木葉": {"from": "leaf", "color": "#66963a", "color2": "#a3bd55"},
 "花葉": {"from": "leaf", "color": "#4d8335", "color2": "#82a94a"},
 "粉花": {"from": "petal", "color": "#ee8f86", "color2": "#f2a48e"},
 "黃花": {"from": "petal", "color": "#f0a463", "color2": "#f3bd7e"},
 "草": {"from": "grass", "color": "#7f9c3a", "color2": "#4d6b26"},
 "落葉橘": {"from": "leaf", "color": "#c56a2a", "color2": "#dd9040", "trans": 0.3},
 "落葉黃": {"from": "leaf", "color": "#c79a45", "color2": "#dcb768", "trans": 0.3},
 "暗": {"from": "paint", "color": "#2a211d", "rough": 0.8},
 "地毯": {"from": "felt", "color": "#7a2426"},
 "玻璃": {"from": "glass", "color": "#eef3f1"}, "門玻璃": {"from": "glass", "color": "#75a0df", "rough": 0.34}, "亭木": {"from": "wood", "color": "#946a40", "color2": "#4a301b", "rough": 0.62, "bump": 0.7},
 "柏油": {"from": "asphalt", "color": "#5a5753", "color2": "#474441"}})

# ───────────── 地面：1.02×1.5 公尺一格，每一格有幾種切法（照圖上的石板） ─────────────
CX, RZ = 1.02, [0, 1.55, 3.08, 4.61, 6.10, 7.55, 9.05, 10.55, 12.05, 13.5]
def outline(w, d, seed):                                 # 一塊石板的外形：四個角磨圓、邊不直（照圖上的樣子）
    q = random.Random(seed); P = []; h = [(-w/2, -d/2, 1, 0), (w/2, -d/2, 0, 1), (w/2, d/2, -1, 0), (-w/2, d/2, 0, -1)]
    for i, (x, y, ux, uy) in enumerate(h):
        L = w if ux else d; r0 = q.uniform(.02, .06); vx, vy = -uy, ux                                       # 沿著邊走 (ux,uy)，往內 (vx,vy)
        P += [(x+vx*r0*.95+ux*.004, y+vy*r0*.95+uy*.004), (x+(ux+vx)*r0*.28, y+(uy+vy)*r0*.28), (x+ux*r0*.95+vx*.004, y+uy*r0*.95+vy*.004)]
        n = max(2, int(L/.16)); P += [(x+ux*L*k/n+vx*q.uniform(-.004, .013), y+uy*L*k/n+vy*q.uniform(-.004, .013)) for k in range(1, n)]
    return P
def slab(name, w, d, seed, cuts=(), amp=0.007):
    o = outline(w, d, seed); M[name] = {"make": "sculpt", "material": "石板", "detail": 0.013, "noise": {"amp": amp, "size": 0.24}, "parts": [part("extrude", o, [0, -.02, 0], turn=[-90, 0, 0], depth=.04, round=.014), part("extrude", [(x*(1+.007/w), y*(1+.007/d)) for x, y in o], [0, -.056, 0], turn=[-90, 0, 0], depth=.075, color="#64503a")] + [part("box", [1.2, 0.3, 0.010], [x, 0, z], turn=[0, a, 0], op="cut", color="#5a4632") for x, z, a in cuts]}
slab("整塊1", 1.0, 1.478, 3); slab("整塊2", 1.0, 1.478, 9); slab("裂一角", 1.0, 1.478, 5, [(0.40, 0.60, 48)]); slab("裂兩角", 1.0, 1.478, 7, [(0.42, 0.62, 40), (0.43, -0.60, -52)])
slab("半塊1", 0.495, 1.478, 11); slab("半塊2", 0.495, 1.478, 13); slab("小塊1", 0.495, 0.735, 15); slab("小塊2", 0.495, 0.735, 17)
PLAN = {0: "W W L H L W", 1: "W R W W W L", 2: "R A B L L A", 3: "W H L B A H", 4: "L B A R C R", 5: "W R W W L W"}      # 圖上看得到的：第幾排，第 −3 到 2 行
rnd = random.Random(7)
# 每塊石板的深淺照參考圖：把石板的位置投影回圖上，取那一塊顏色的中位數，除以最亮那幾塊的顏色；圖外面的從量到的那些裡面抽
REF = load(os.path.join(HERE, "..", "reference.jpg")); LIN = lambda c: np.where(c <= .04045, c/12.92, ((c+.055)/1.055)**2.4); BRIGHT = LIN(np.array([0xea, 0xd1, 0xa7])/255.); SEEN = []
SIZE = {"整": (1.0, 1.478), "裂": (1.0, 1.478), "半": (.495, 1.478), "小": (.495, .735)}
def tint(m, x, z, s):
    w, d = SIZE[m[0]]; g = np.linspace(-.42, .42, 14); q = [proj(x+a*w, 0, z+b*d*s) for a in g for b in g]; q = [(u, v) for u, v in q if 2 < u < W-2 and 2 < v < H-2]
    if z > 0 and len(q) > 60:
        c = np.median(LIN(np.stack([sample(REF, np.array(u), np.array(v)) for u, v in q])), 0)/BRIGHT; k = float(np.clip(c.mean(), .50, 1.12)); c = c/c.mean(); SEEN.append([k*float(np.clip(e, .88, 1.14)) for e in c]); return SEEN[-1]
    c = rnd.choice(SEEN) if len(SEEN) > 8 else [.8, .8, .8]; k = rnd.uniform(.94, 1.06); return [k*e for e in c]
def cell(c, z0, z1, kind):
    x, z = (c + .5) * CX, (z0 + z1) / 2; sz = (z1 - z0) / 1.52
    def one(m, dx, dz, t=0, s=1): put(m, (x+dx, 0, z+dz), turn=t, scale=[1.008, 1, round(sz*s*.99, 3)], tint=tint(m, x+dx, z+dz, sz*s))
    if kind == "W": one(rnd.choice(["整塊1", "整塊2"]), 0, 0, rnd.choice([0, 180]))
    if kind in "ABC": one("裂兩角" if kind == "B" else "裂一角", 0, 0, 180 if kind == "C" else 0)
    if kind == "H": one("半塊1", -.255, 0, rnd.choice([0, 180])); one("半塊2", .255, 0, rnd.choice([0, 180]))
    if kind in "LR":
        s = -1 if kind == "L" else 1; one("小塊1", s*.255, -(z1-z0)/4, rnd.choice([0, 180])); one("小塊2", s*.255, (z1-z0)/4, rnd.choice([0, 180])); one(rnd.choice(["半塊1", "半塊2"]), -s*.255, 0, rnd.choice([0, 180]))
note("廣場的石板：圖上看得到的照圖排，其他的接下去")
for r in range(9):
    for c in range(-9, 8):
        k = PLAN[r].split()[c+3] if r in PLAN and -3 <= c <= 2 else rnd.choice("WWWHLRABW"); cell(c, RZ[r], RZ[r+1], k)
note("右邊巷子裡的石板")
for r in range(6):
    for c in (5, 6): cell(c, -1.52*(r+1), -1.52*r, rnd.choice("WWHLRA"))

# ───────────── 門面的牆：中間留門洞，左右和後面圍成一棟房子 ─────────────
XL, XR, WH, BZ = -5.2, 4.92, 6.0, -9.4                   # 左右邊、牆高、房子的背面
DX0, DX1, DH = -1.56, 1.60, 2.53                         # 門洞
shape("戲院", "紅牆", [
  box(XL, -.1, -.3, DX0, WH, 0, round=0), box(DX1, -.1, -.3, XR, WH, 0, round=0), box(DX0, DH, -.3, DX1, WH, 0, round=0),
  box(XL, -.1, BZ, -2.8, WH, -.3, round=0), box(2.8, -.1, BZ, XR, WH, -.3, round=0), box(-2.8, -.1, BZ, 2.8, WH, -3.9, round=0), box(-2.8, 2.95, -3.9, 2.8, WH, -.3, round=0),
  part("extrude", [[XL, 0], [XR, 0], [XR, .45], [3.1, .45], [2.9, .85], [1.5, .85], [1.2, 1.35], [-1.2, 1.35], [-1.5, .85], [-2.9, .85], [-3.1, .45], [XL, .45]], [0, WH, -.15], depth=.3)])
RAIL = [(XL, DX0-.05), (DX1+.05, XR)]
wain = []
for a, b in RAIL:
    n = int(round((b-a)/.152)); w = (b-a)/n
    wain += [part("box", [w-.008, .84, .03], [a+w/2, .47, .012], round=.005, repeat={"count": n, "step": [round(w, 5), 0, 0]}), box(a, .895, 0, b, .975, .06, round=.012), box(a, .965, 0, b, .99, .085, round=.01), box(a, -.05, 0, b, .11, .045, round=.008)]
shape("牆裙", "紅木", wain)
shape("上牆線條", "灰泥", [box(XL-.02, 3.56, -.02, XR+.02, 3.80, .06), box(XL-.05, 3.78, -.02, XR+.05, 3.85, .10), box(XL-.06, WH-.02, -.32, XR+.06, WH+.14, .12), box(XL-.1, WH+.12, -.34, XR+.1, WH+.2, .18),
  part("extrude", [[3.16, .45], [2.96, .92], [1.55, .92], [1.24, 1.44], [-1.24, 1.44], [-1.55, .92], [-2.96, .92], [-3.16, .45], [-3.06, .38], [-2.88, .83], [-1.48, .83], [-1.18, 1.33], [1.18, 1.33], [1.48, .83], [2.88, .83], [3.06, .38]], [0, WH, -.13], depth=.46)])
shape("直條", "紅木", [part("box", [.07, 1.55, .05], [-3.36, 5.08, .02], repeat={"count": 49, "step": [.14, 0, 0]}, round=.008), box(-3.5, 4.33, 0, 3.5, 4.42, .07), box(-3.5, 5.8, 0, 3.5, 5.9, .08)])
star = [[(.36 if i % 2 == 0 else .15)*math.sin(i*math.pi/5), (.36 if i % 2 == 0 else .15)*math.cos(i*math.pi/5)] for i in range(10)]
shape("星星", "黃銅", [part("extrude", star, [0, 0, .02], depth=.05), part("torus", [.47, .025], [0, 0, .02], turn=[90, 0, 0])])
put("戲院", id="戲院"); put("牆裙"); put("上牆線條"); put("直條"); put("星星", (0, 6.72, 0))

# ───────────── 大門 ─────────────
D = []
for s in (1, -1):
    D += [box(s*1.60, -.05, -.16, s*1.485, 2.56, .07), box(s*1.485, -.05, -.2, s*1.46, 2.32, .04), box(s*1.075, -.05, -.16, s*.965, 2.32, .055)]
    L = lambda a, b: (min(s*a, s*b), max(s*a, s*b))
    def panel(a, b, st, z=-.03):                         # 一扇：四周的框、中間橫檔、上面玻璃、下面鑲板
        x0, x1 = L(a, b); g0, g1 = x0+st, x1-st; Z = z-.05
        return [box(x0, .015, Z, g0, 2.29, z), box(g1, .015, Z, x1, 2.29, z), box(g0, 2.115, Z, g1, 2.29, z), box(g0, .835, Z, g1, 1.045, z), box(g0, .015, Z, g1, .24, z), box(g0, .24, Z-.0, g1, .835, z-.03),
                box(g0+.045, .285, z-.034, g1-.045, .79, z-.012, round=.014), box(g0, 1.045, z-.03, g1, 2.115, z-.024, material="門玻璃", round=0),
                *[box(g0, y, z-.045, g1, y+.018, z-.008, material="暗紅木") for y in (1.045, 2.097)], *[box(x, 1.045, z-.045, x+.018, 2.115, z-.008, material="暗紅木") for x in (g0, g1-.018)]]
    leaf = panel(.955, .006, .165); D += panel(1.455, 1.08, .075)
    D += [box(s*x-.006, .0, -.05, s*x+.006, 2.3, -.02, material="暗", round=0) for x in (.960, 1.4575, 1.0775)]
    leaf += [box(s*.045, .78, -.03, s*.125, 1.235, -.018, material="黃銅", round=.03), part("tube", [[s*.085, .85, -.02], [s*.085, .86, .045], [s*.085, 1.005, .06], [s*.085, 1.15, .045], [s*.085, 1.165, -.02]], r=[.013, .014, .017, .014, .013], material="黃銅", sides=20)]
    D += [part("cylinder", [.014, .11], [s*.96, y, -.012], material="黃銅") for y in (.36, 1.18, 1.98)]
    if s == 1: D += leaf
    else:                                                # 左邊那一扇會開：另外做一個模型，鉸鏈放在原點
        def mv(p): p = dict(p); q = lambda v: R([v[0]+.955, v[1], v[2]+.055]); p.update({"tube": [q(v) for v in p["tube"]]} if "tube" in p else {"at": q(p["at"])}); return p
        shape("門扇", "紅木", [mv(p) for p in leaf])
D += [box(-1.60, 2.32, -.16, 1.60, 2.42, .05), box(-1.62, 2.41, -.16, 1.62, 2.50, .08), box(-1.66, 2.49, -.16, 1.66, 2.56, .115), box(-1.46, 2.295, -.12, 1.46, 2.33, .01), box(-1.46, 2.285, -.12, 1.46, 2.297, -.005, material="暗", round=0), box(-.006, .0, -.05, .006, 2.29, -.026, material="暗", round=0), box(-1.6, 2.318, -.1, 1.6, 2.326, .052, material="暗紅木", round=0), box(-1.6, -.08, -.32, 1.6, .012, .02, material="灰泥")]
shape("大門", "紅木", D); put("大門", id="大門")
ACT.append({"id": "左門", "make": "prop", "model": "門扇", "at": [-.955, 0, -.055], "parts": [{"id": "把手", "model": {"make": "shape", "material": "黃銅", "parts": [{"ball": .004}]}, "at": [.87, 1.02, -.112]}], "keys": [{"t": 8.9, "turn": 0}, {"t": 9.5, "turn": 26}, {"t": 10.3, "turn": 76}, {"t": 12, "turn": 72}]})
# 門廳：隔著玻璃看得到的一小間
def popcorn(x, y, z, w=.212, d=.172, h=.25):             # 玻璃箱裡的爆米花：一座小丘，表面一顆一顆大小不一
    r, c = random.Random(12), [part("ellipsoid", [w*.90, h*.88, d*.90], [x, y, z], material="畫布")]
    for i in range(170):
        v, a = 1 - (i+.5)/170*.97, i*2.399963 + r.uniform(-.2, .2); k = math.sqrt(1 - v*v)*r.uniform(.93, 1.0); c.append(part("ball", r.uniform(.014, .026), [x + w*k*math.cos(a), y + h*v*r.uniform(.94, 1.03), z + d*k*math.sin(a)], material="畫布", sides=9))
    return c
shape("門廳", "米牆", palette(CINEMA, 4, 3, -5) + [box(-2.8, -.06, -3.9, 2.8, 0, -.3, material="地毯", round=0), box(-2.8, 0, -3.9, 2.8, 2.95, -3.86, round=0), box(-2.8, 0, -3.9, -2.76, 2.95, -.3, round=0), box(2.76, 0, -3.9, 2.8, 2.95, -.3, round=0), box(-2.8, 2.9, -3.9, 2.8, 2.96, -.3, round=0),
  box(-2.8, 0, -.36, DX0, 2.95, -.3, round=0), box(DX1, 0, -.36, 2.8, 2.95, -.3, round=0), box(DX0, DH, -.36, DX1, 2.95, -.3, round=0),
  box(-.85, 0, -3.86, .85, 2.15, -3.80, material="暗紅木"), box(-.78, .05, -3.81, -.02, 2.08, -3.76, material="地毯", round=.02), box(.02, .05, -3.81, .78, 2.08, -3.76, material="地毯", round=.02),
  box(-2.76, 0, -3.86, 2.76, .95, -3.83, material="深木"), box(1.5, 0, -2.9, 2.5, 1.0, -2.1, material="深木"), box(1.44, 1.0, -2.96, 2.56, 1.05, -2.04, material="木板"), *[box(*q, material="玻璃", round=0) for q in ((1.62, 1.05, -2.356, 2.1, 1.65, -2.35), (1.62, 1.05, -2.75, 2.1, 1.65, -2.744), (1.62, 1.05, -2.743, 1.626, 1.65, -2.357), (2.094, 1.05, -2.743, 2.1, 1.65, -2.357))], box(1.68, 1.618, -2.69, 2.04, 1.636, -2.41, material="燈罩", round=0), *popcorn(1.86, 1.05, -2.55), box(1.6, 1.64, -2.77, 2.12, 1.74, -2.33, material="字紅"),
  part("ball", .11, [0, 2.62, -2.2], material="燈罩"), part("cylinder", [.01, .25], [0, 2.8, -2.2], material="黃銅")])
put("門廳")

# ───────────── 招牌：木框、畫布、字、上下兩排燈泡 ─────────────
SZ = .90                                                 # 招牌的前面離牆多遠
def sg(y): return on_z(512, y, SZ)[1]
S0, S1 = 3.42, 3.16
sign = [box(-S0, sg(38), .02, S0, sg(14), SZ, round=.012), box(-S0, sg(250), .02, S0, sg(233), SZ+.03, round=.012),
  *[box(s*S1, sg(236), .06, s*2.915, sg(36), SZ-.02, round=.012) for s in (1, -1)], box(-3.0, sg(236), .02, 3.0, sg(36), SZ-.16, material="深木"),
  *[box(s*2.925, sg(233), SZ-.2, s*2.86, sg(38), SZ-.05, material="深木", round=.006) for s in (1, -1)], box(-2.92, sg(46), SZ-.2, 2.92, sg(38), SZ-.05, material="深木", round=.006), box(-2.92, sg(233), SZ-.2, 2.92, sg(222), SZ-.05, material="深木", round=.006),
  box(-2.87, sg(226), SZ-.18, 2.87, sg(42), SZ-.115, material="畫布", round=0)]
shape("招牌", "木", sign); put("招牌", id="招牌")
im = load(os.path.join(HERE, "../reference.jpg")); c = im[60:210, 318:706]; l = np.einsum("ijk,k->ij", c, np.array([.3, .59, .11], np.float32)); m = np.clip((.86-l)/.5, 0, 1); up = 3
yy, xx = np.meshgrid((np.arange(c.shape[0]*up)+.5)/up, (np.arange(c.shape[1]*up)+.5)/up, indexing="ij"); G = glyphs(blur(sample(m[..., None], xx, yy)[..., 0], 1.6), tol=.75, small=60); ZL = SZ-.115
letters = [[on_z(318+(x+.5)/up, 60+(y+.5)/up, ZL) for x, y in p] for p in G]
shape("招牌字", "字紅", [part("extrude", [[x, y-3.55] for x, y in p], depth=.022) for p in letters]); put("招牌字", (0, 3.55, ZL+.010))
shape("燈泡座", "黃銅", [part("cylinder", [.022, .05], [0, .062, 0], sides=14), part("lathe", [[0, -.056], [.03, -.048], [.05, -.023], [.056, 0], [.05, .024], [.03, .043], [.02, .05]], smooth=True, material="燈泡殼", sides=20), part("ellipsoid", [.037, .04, .037], [0, -.004, 0], material="燈泡", sides=14)])
put("燈泡座", (-3.147, 2.768, SZ-.06), id="下排燈泡", repeat={"count": 24, "step": [.2736, 0, 0]})
put("燈泡座", (-3.21, sg(14)+.062, SZ-.10), id="上排燈泡", tilt=[180, 0], repeat={"count": 23, "step": [.2918, 0, 0]})

# ───────────── 牆上的燈 ─────────────
shape("壁燈", "鐵黑", [part("cylinder", [.062, .03], [0, .22, .015], turn=[90, 0, 0]), part("cylinder", [.035, .05], [0, .22, .03], turn=[90, 0, 0]), part("tube", [[0, .22, .03], [0, .27, .07], [0, .345, .12], [0, .35, .17], [0, .29, .185], [0, .22, .185]], r=.0125, sides=16),
  part("lathe", [[0, .235], [.028, .23], [.04, .205], [.055, .18], [.098, .135], [.103, .122], [.095, .12], [0, .15]], [0, 0, .185]), part("lathe", [[.066, .135], [.078, .09], [.092, .03], [.115, -.035], [.111, -.036], [.088, .03], [.074, .09], [.062, .135]], [0, 0, .185], material="燈罩"), part("ball", .035, [0, .06, .185], material="燈罩")])
LY = 1.94
for i, x in enumerate((-1.872, 1.872)): put("壁燈", (x, LY, 0), id=f"壁燈{i+1}")

# ───────────── 海報 ─────────────
for n in ("price", "sign1", "sign2"): M["海報-"+n] = {"make": "glb", "file": "posters.glb", "nodes": [n], "materials": {"paper": "紙"}}
for n, w, h in (("poster1", .655, .97), ("poster2", .655, .97), ("small1", .375, .545), ("small2", .335, .44), ("small3", .33, .48)): M["海報-"+n] = {"make": "picture", "image": f"art/{n}.png", "size": [w, h], "detail": 420 if n[0] == "p" else 240}      # 從參考圖攤平的（make/pictures.py）
fr = lambda w, h, t, z: [box(-w/2, -h/2, 0, -w/2+t, h/2, z, round=.008), box(w/2-t, -h/2, 0, w/2, h/2, z, round=.008), box(-w/2, h/2-t, 0, w/2, h/2, z, round=.008), box(-w/2, -h/2, 0, w/2, -h/2+t, z, round=.008), box(-w/2+.01, -h/2+.01, 0, w/2-.01, h/2-.01, .008, material="暗", round=0)]
shape("相框", "深木", fr(.78, 1.095, .062, .045))
for i, (n, x) in enumerate((("poster1", 2.558), ("poster2", 3.472))): put("相框", (x, 1.617, 0)); put("海報-"+n, (x, 1.617, .010), turn=180)
# 片名用 text 積木寫。字的背面貼在紙上（紙厚 3 公釐），正面離紙 4.5 公釐：網頁版的座標只準到 2 公釐，再薄會有一半被紙吃掉
for n, say, col in (("1", "遠方來信", "#8c1f1a"), ("2", "星空旅人", "#d9a53c")): shape("片名"+n, "紙", [{"text": say, "size": .118, "depth": .0045, "gap": .02, "color": col}])
shape("圖釘", "黃銅", [part("ellipsoid", [.007, .007, .004], [0, 0, .002])])
for n, x, y, w, h, t in (("small1", -2.124, 1.568, .375, .545, 1.2), ("small2", -1.812, 1.292, .335, .44, -1.0), ("small3", 1.846, 1.488, .33, .48, .8)):
    z = .006 if n != "small2" else .018; put("海報-"+n, (x, y, z), turn=180, tilt=[0, -t]); 
    for sx in (-1, 1): put("圖釘", (x+sx*(w/2-.02), y+h/2-.02, z+.004))

# ───────────── 售票亭 ─────────────
B0, B1, BF = -3.53, -2.445, 1.53                         # 左、右、前面
W0, W1, WY0, WY1 = -3.375, -2.595, 1.03, 1.83
bt = [box(B0-.025, -.05, .0, B1+.025, .155, BF+.025, round=.012)]
n = 7; w = (B1-B0-.1)/n; bt += [part("box", [w-.007, .80, .03], [B0+.05+w/2, .55, BF-.02], round=.005, repeat={"count": n, "step": [round(w, 5), 0, 0]}, material="木板")]
n2 = 9; w2 = (BF-.1)/n2; bt += [part("box", [.03, .72, w2-.007], [s, .51, .05+w2/2], round=.005, repeat={"count": n2, "step": [0, 0, round(w2, 5)]}, material="木板") for s in (B1-.018, B0+.018)]
bt += [box(x, .1, z, x+.07, 2.2, z+.07, round=.008) for x in (B0, B1-.07) for z in (0.0, BF-.07)]
bt += [box(B0, .945, BF-.07, B1, 1.03, BF-.002), box(W0-.09, WY0, BF-.07, W0, WY1+.05, BF-.004), box(W1, WY0, BF-.07, W1+.09, WY1+.05, BF-.004), box(B0, WY1, BF-.07, B1, 1.90, BF), box(B0-.02, 1.875, BF-.05, B1+.02, 1.925, BF+.03, round=.008), box(B0+.02, 1.92, BF-.05, B1-.02, 2.17, BF-.02, material="木板"), box(B0-.01, 2.15, -.0, B1+.01, 2.21, BF+.01)]
for X in (B1-.05, B0): bt += [box(X, .86, .0, X+.05, .95, BF), box(X, 1.83, 0, X+.05, 1.92, BF), box(X+.012, 1.92, .004, X+.04, 2.17, BF-.004, material="木板"), box(X, .95, .0, X+.05, 1.83, .22), box(X, .95, BF-.26, X+.05, 1.83, BF-.06), box(X+.02, .95, .22, X+.026, 1.83, BF-.26, material="玻璃", round=0)]
for s in ((B1-.012, B1+.018), (B0-.018, B0+.012)): bt += [box(s[0], 1.875, -.0, s[1], 1.925, BF+.03, round=.006)]
bt += [box(B0-.075, 2.215, .0, B1+.075, 2.32, BF+.105, round=.012, material="深木"), box(B0-.055, 2.30, .02, B1+.055, 2.335, BF+.08, material="深木", round=.01)]
sc = -2.985; bt += [part("extrude", [[W0, WY1], [W0, WY0], [sc-.15, WY0], [sc-.14, WY0+.07], [sc-.10, WY0+.11], [sc+.10, WY0+.11], [sc+.14, WY0+.07], [sc+.15, WY0], [W1, WY0], [W1, WY1]], [0, 0, BF-.035], depth=.006, material="玻璃"),
  part("tube", [[sc-.155, WY0, BF-.03], [sc-.15, WY0+.06, BF-.03], [sc-.105, WY0+.115, BF-.03], [sc+.105, WY0+.115, BF-.03], [sc+.15, WY0+.06, BF-.03], [sc+.155, WY0, BF-.03]], r=.009, material="鐵黑", sides=14),
  part("cylinder", [.062, .016], [sc, 1.40, BF-.028], turn=[90, 0, 0], material="灰泥"), part("torus", [.058, .009], [sc, 1.40, BF-.02], turn=[90, 0, 0], material="鐵黑"), *[box(sc-.036+.018*i-.003, 1.36, BF-.022, sc-.036+.018*i+.003, 1.44, BF-.016, material="鐵黑", round=0) for i in range(5)]]
bt += [box(B0+.0, 1.035, BF-.03, B1-.02, 1.07, BF+.255, material="木板", round=.01), box(B0+.03, .985, BF, B1-.05, 1.037, BF+.225, round=.008), *[part("extrude", [[0, 0], [.17, 0], [.17, -.035], [.11, -.06], [.07, -.12], [.05, -.2], [0, -.2]], [x, .987, BF], turn=[0, -90, 0], depth=.035) for x in (B0+.17, B1-.22)]]
bt += [box(-2.80, 1.07, BF+.02, -2.655, 1.10, BF+.13, material="灰泥", round=.01), part("box", [.13, .012, .075], [-2.727, 1.118, BF+.075], turn=[22, 0, 0], material="鐵黑")]      # 收銀的小盒子
bt += [box(B0+.05, .1, .03, B1-.05, .9, BF-.09, material="深木", round=0), box(B0+.05, .9, .02, B1-.05, 2.16, .05, material="深木", round=0), part("ball", .05, [-3.0, 2.03, .75], material="燈罩"), box(B0+.12, .9, .06, B0+.42, 1.42, .3, material="木"), box(-2.86, .9, .1, -2.6, 1.12, .34, material="字紅")]
shape("售票亭", "亭木", bt); put("售票亭", id="售票亭")
def words(name, h, z=.004, arc=0, tol=.6):               # 一行字：中心在原點；arc 是彎成弧形的半徑
    m = pgm(os.path.join(HERE, "glyphs", name)); j, i = np.nonzero(m > .5); k = h/(j.max()-j.min()+1); cx, cy = (i.min()+i.max()+1)/2, (j.min()+j.max()+1)/2; out = []
    for p in glyphs(m, tol):
        q = np.stack([(p[:, 0]+.5-cx)*k, (cy-p[:, 1]-.5)*k], 1)
        if arc: a = q[:, 0]/arc; q = np.stack([(arc+q[:, 1])*np.sin(a), (arc+q[:, 1])*np.cos(a)-arc], 1)
        out.append(part("extrude", q, [0, 0, z/2], depth=z))
    return out
shape("售票亭招牌", "畫布", [part("extrude", [[-.30, -.055], [-.275, -.055], [-.275, -.085], [.275, -.085], [.275, -.055], [.30, -.055], [.30, .055], [.275, .055], [.275, .085], [-.275, .085], [-.275, .055], [-.30, .055]], [0, 0, .008], depth=.016)]); put("海報-sign1", (-2.93, 2.032, BF-.02+.020))
put("售票亭招牌", (-2.93, 2.032, BF-.02))
arc = .52; an = [(-.35+.07*i) for i in range(11)]; ban = [[(arc+.055)*math.sin(a), (arc+.055)*math.cos(a)-arc] for a in an] + [[(arc-.065)*math.sin(a), (arc-.065)*math.cos(a)-arc] for a in an[::-1]]
shape("TICKET", "畫布", [part("extrude", ban, [0, 0, .005], depth=.01), *[box(x-.003, .03, .003, x+.003, .14, .007, material="鐵黑", round=0) for x in (-.09, .09)]])
put("TICKET", (sc, 1.685, BF-.022)); put("海報-sign2", (sc, 1.680, BF-.022+.014))
put("海報-price", (-2.712, 1.18, BF-.026)); put("海報-price", (-2.68, 1.55, BF-.026), scale=[.55, 1.1, 1])

# ───────────── 長椅、欄柱和繩子 ─────────────
BX, BL = 2.235, 1.27                                     # 長椅中心、長度
be = [part("box", [BL, .082, .028], [0, .497+.104*i, -.245-.028*i], turn=[-15, 0, 0], round=.008) for i in range(4)] + [part("box", [BL, .03, .085], [0, .412, -.16+.098*i], round=.008) for i in range(6)]
for s in (1, -1):
    x = s*(BL/2-.10); be += [part("capsule", [[x, 0, .30], [x, .39, .26]], r=.02, material="鐵黑"), part("capsule", [[x, 0, -.30], [x, .39, -.20]], r=.02, material="鐵黑"), part("capsule", [[x, .39, -.21], [x, .87, -.345]], r=.018, material="鐵黑"), part("capsule", [[x, .385, -.21], [x, .385, .33]], r=.018, material="鐵黑"), part("capsule", [[x, .16, .285], [x, .16, -.26]], r=.013, material="鐵黑")]
    be += [part("ellipsoid", [.007, .007, .004], [s*(BL/2-.10), .497+.104*i, -.228-.028*i], material="鐵黑") for i in range(4)]
shape("長椅", "木板", be); BZ0 = .60; put("長椅", (BX, 0, BZ0), id="長椅")
shape("欄柱", "黃銅", [part("lathe", [[0, 0], [.162, 0], [.165, .012], [.155, .026], [.10, .045], [.045, .06], [.038, .075], [.0275, .085], [.0275, .80], [.04, .81], [.045, .83], [.04, .85], [.026, .86], [.022, .885], [0, .885]], sides=40), part("ball", .056, [0, .932, 0], sides=28), part("torus", [.018, .005], [.062, .83, 0], turn=[90, 0, 0], sides=16)])
PA, PB = (1.703, 2.13), (3.036, 2.09)
put("欄柱", (PA[0], 0, PA[1]), id="欄柱1", turn=2); put("欄柱", (PB[0], 0, PB[1]), id="欄柱2", turn=178)
a, b = np.array([PA[0]+.075, .82, PA[1]]), np.array([PB[0]-.075, .82, PB[1]]); N = 118; sag = .345; cen = []
for i in range(N+1): t = i/N; p = a+(b-a)*t; p[1] -= sag*4*t*(1-t); cen.append(p)
cen = np.array(cen); dv = np.gradient(cen, axis=0); dv /= np.linalg.norm(dv, axis=1)[:, None]; side = np.array([0, 0, 1.0]); s1 = np.cross(dv, side); s1 /= np.linalg.norm(s1, axis=1)[:, None]; s2 = np.cross(dv, s1); s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(cen, axis=0), axis=1))]); T = s[-1]
O = np.array([BX, 0, 2.11]); k0, k1 = 8, N-8; rope = []
for q in range(3):
    ph = 2*math.pi*(s/.135+q/3); pt = cen+.0185*(np.cos(ph)[:, None]*s1+np.sin(ph)[:, None]*s2); rope.append(part("tube", pt[k0:k1+1]-O, r=.0205, smooth=False, sides=14))
for i, j in ((1, k0+3), (N-1, k1-3)): rope.append(part("capsule", [cen[i]-O, cen[j]-O], r=.034, material="黃銅"))
shape("繩索", "繩子", rope); put("繩索", O, id="繩索")

# ───────────── 盆栽 ─────────────
def pot(name, mat, r, h): t = r*.82; shape(name, mat, [part("lathe", [[0, 0], [t*.80, 0], [t*.84, .012], [t*1.02, h*.78], [r, h*.79], [r, h*.985], [r*.96, h], [r*.86, h], [r*.84, h*.86], [0, h*.86]], sides=36), part("cylinder", [r*.85, .01], [0, h*.87, 0], material="縫")])
pot("盆大", "陶", .188, .385); pot("盆小", "陶", .162, .29); pot("盆白", "白陶", .165, .32); pot("盆右", "陶", .275, .41)
lv = random.Random(12); LF = []
for i in range(19):                                      # 一片葉子：沿著弧線的管子，橫向放大十幾倍就是扁的葉片
    k = i/18; L = .92-.40*k+lv.uniform(-.04, .04); e = math.radians(88-40*k+lv.uniform(-5, 5)); p = [0, 0]; c = [[0, 0, 0]]
    for j in range(7): e -= math.radians((9+15*k)*(.35+j*.24)); p = [p[0]-math.cos(e)*L/7, p[1]+math.sin(e)*L/7]; c.append([0, p[1], p[0]])
    LF.append(part("tube", c, [0, 0, 0], r=[.0011, .0011, .0016, .0036, .0046, .0043, .0026, .0002], scale=[17, 1, 1], turn=[0, i*137.5+lv.uniform(-12, 12), 0], smooth=True, sides=14, color="#ffffff" if i % 3 else "#d8e8c0"))
shape("闊葉植物", "闊葉", LF)
M["矮花葉"] = {"make": "bush", "height": .17, "width": .36, "stems": 26, "leafSize": .042, "leaf": "花葉", "leafSpacing": .016, "seed": 2}
M["花粉"] = {"make": "herb", "kind": "buttercup", "size": .115, "count": 13, "leaf": "花葉", "petal": "粉花", "seed": 6}; M["花黃"] = {"make": "herb", "kind": "buttercup", "size": .11, "count": 9, "leaf": "花葉", "petal": "黃花", "seed": 9}
M["圓灌木"] = {"make": "bush", "height": .44, "width": .74, "stems": 90, "leafSize": .04, "leafAspect": .7, "leaf": "灌木葉", "leafSpacing": .016, "droop": .05, "seed": 5}
put("盆大", (-2.105, 0, .60)); put("闊葉植物", (-2.105, .33, .60), id="闊葉", turn=35)
put("盆小", (-1.803, 0, 1.0)); put("矮花葉", (-1.803, .245, 1.0), scale=.92); put("花粉", (-1.803, .26, 1.0), scale=2.1); put("盆白", (-1.585, 0, .47)); put("矮花葉", (-1.585, .28, .47), turn=70, scale=1.02); put("花黃", (-1.585, .29, .47), scale=2.2); put("花粉", (-1.585, .30, .47), scale=2.2, turn=40)
put("盆右", (3.27, 0, .65)); put("圓灌木", (3.27, .34, .65), id="圓灌木"); put("圓灌木", (3.25, .30, .66), id="圓灌木", turn=130, scale=1.08)

# ───────────── 縫裡的草、地上的落葉（位置照圖） ─────────────
for i in range(3): M[f"草叢{i+1}"] = {"make": "grass", "height": .13+.02*i, "radius": .05+.012*i, "blades": 44+10*i, "leaf": "草", "seed": 3+i}
gx = lambda px, py: (px/120-3.7, py/120)
for i, (px, py, sc_) in enumerate(((195, 365, 1.0), (693, 358, .9), (192, 552, 1.0), (318, 552, .8), (440, 555, .5), (728, 548, 1.1), (203, 728, 1.5), (222, 732, .8), (690, 728, 1.7), (672, 733, .9), (570, 733, .6), (240, 900, 1.3), (318, 903, .9), (510, 903, .7), (323, 992, .8), (564, 995, .8), (590, 6, .9), (322, 8, .7), (605, 5, .7), (75, 190, .6))):
    x, z = gx(px, py); put(f"草叢{i%3+1}", (x, -.02, z), scale=round(sc_*1.45, 2), turn=i*47)
for i in range(64):
    c = rnd.randint(-9, 7); r = rnd.randint(1, 8); x = c*CX+rnd.uniform(-.02, .02); z = RZ[r]+rnd.uniform(-.02, .02)
    if abs(x) < 3 and z < 9: continue
    put(f"草叢{i%3+1}", (x, -.02, z), scale=rnd.uniform(.5, 1.3), turn=rnd.uniform(0, 360))
maple = [[0, -.045], [.004, -.012], [.026, -.02], [.021, -.006], [.05, .004], [.036, .014], [.04, .03], [.018, .022], [.012, .038], [0, .062]]; maple = maple+[[-x, y] for x, y in maple[-2:0:-1]]
oval = [[0, -.05], [.003, -.028], [.018, -.012], [.022, .008], [.013, .03], [0, .047], [-.013, .03], [-.022, .008], [-.018, -.012], [-.003, -.028]]
for n_, o_, mt in (("楓葉", maple, "落葉橘"), ("葉子橘", oval, "落葉橘"), ("葉子黃", oval, "落葉黃")): shape(n_, mt, [part("extrude", o_, [0, .004, 0], turn=[-78, 0, 0], depth=.0016), part("extrude", o_, [.0, .0045, 0], turn=[-84, 6, 0], depth=.0014)] if False else [part("extrude", o_, [0, .006, 0], turn=[-82, 0, 0], depth=.0016)])
for i, (px, py, m_, s_) in enumerate(((125, 192, "楓葉", 1.7), (160, 243, "楓葉", 1.0), (220, 215, "葉子橘", 1.5), (138, 295, "葉子橘", 1.4), (192, 130, "葉子橘", 1.1), (165, 75, "葉子橘", .9), (270, 100, "葉子橘", .9), (290, 35, "葉子橘", .9), (610, 80, "葉子橘", 1.4), (620, 132, "葉子橘", 1.0), (797, 130, "葉子黃", 1.3), (808, 78, "葉子黃", 1.0), (630, 872, "葉子橘", 1.3), (640, 925, "葉子橘", 1.5), (178, 50, "葉子橘", .9))):
    x, z = gx(px, py); put(m_, (x, .012, z), scale=s_*1.75, turn=(i*83) % 360, tilt=[-9, 6*(i % 3-1)])
for i in range(46):
    x, z = rnd.uniform(-8.5, 7.3), rnd.uniform(-6, 13)
    if z < .3 and not 5.1 < x < 7: continue
    if abs(x) < 3.3 and z < 9: continue
    put(rnd.choice(["楓葉", "葉子橘", "葉子黃"]), (x, .004, z), scale=rnd.uniform(.8, 1.5), turn=rnd.uniform(0, 360))
exec(open(os.path.join(HERE, "around.py")).read())        # 鏡頭背後和側面：巷子、鄰居、馬路、對街
exec(open(os.path.join(HERE, "people.py")).read())        # 三個人
# 後來才加的東西放在清單最後面：沒寫 seed 的，花紋照「第幾件」決定，插在中間的話，後面每一件的花紋都會換掉
for n, x in (("1", 2.558), ("2", 3.472)): put("片名"+n, (x, 1.283, .013), turn=180)

# ───────────── 寫出來 ─────────────
J = lambda v: json.dumps(v, ensure_ascii=False)
def block(name, items, br="{}"): return f' "{name}": {br[0]}\n' + "\n".join("  "+t for t in items) + f"\n {br[1]}"
def rows(d): k = list(d.items()); return [f"{J(a)}: {J(b)}" + ("," if i+1 < len(k) else "") for i, (a, b) in enumerate(k)]
def lst(v): last = max((i for i, q in enumerate(v) if not isinstance(q, str)), default=-1); return [q if isinstance(q, str) else J(q)+("," if i < last else "") for i, q in enumerate(v)]
exec(open(os.path.join(HERE, "shots.py")).read())         # 天空、曝光、燈、鏡頭
head = [f' {J(a)}: {J(b)}' for a, b in HEAD.items()]
out = "// 電影院門口的傍晚。這一份是 make/build.py 產生的：要改就改 make/ 裡的程式再跑一次\n{\n" + ",\n".join(head + [block("materials", rows(MAT)), block("models", rows(M)), block("place", lst(PLACE), "[]"), block("actors", lst(ACT), "[]"), block("lights", lst(LIGHTS), "[]"), block("shots", lst(SHOTS), "[]")]) + "\n}\n"
open(os.path.join(HERE, "../film.json"), "w").write(out); print("film.json", len(out)//1024, "KB；模型", len(M), "擺放", sum(not isinstance(q, str) for q in PLACE))
