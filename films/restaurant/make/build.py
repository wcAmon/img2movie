#!/usr/bin/env python3
# 產生 ../film.json。改這一份，再跑一次：python3 make/build.py
# 尺寸都是從參考圖用 cam.py 量的（門面在 z=0，石板廣場往 +Z，鏡頭在 z=13.3）。寫法照 examples/cinema/make/build.py
import json, math, os, random, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cam import *; from img import load, sample; from trace import *
HERE = os.path.dirname(os.path.abspath(__file__)); FILM = os.path.join(HERE, "..")
R = lambda v, n=4: [R(e, n) for e in v] if isinstance(v, (list, tuple, np.ndarray)) else (round(float(v), n) + 0.0 if isinstance(v, (float, np.floating)) else v)
M, MAT, PLACE, ACT, LIGHTS = {}, {}, [], [], []          # models、materials、place、actors、lights
def part(kind, dims, at=None, **k): d = {kind: R(dims)}; d.update({"at": R(at)} if at is not None else {}); d.update({a: R(b) for a, b in k.items()}); return d
def box(x0, y0, z0, x1, y1, z1, **k): return part("box", [abs(x1-x0), abs(y1-y0), abs(z1-z0)], [(x0+x1)/2, (y0+y1)/2, (z0+z1)/2], **k)      # 用兩個角落寫方塊
def shape(name, mat, parts, **k): M[name] = {"make": "shape", "material": mat, **k, "parts": parts}
def put(model, at=(0, 0, 0), **k): PLACE.append({**({"id": k.pop("id")} if "id" in k else {}), "model": model, "at": R(at), **{a: R(b) for a, b in k.items()}})
def note(s): PLACE.append("// " + s)
X = lambda px, z=0.0: on_z(px, 640, z)[0]                # 圖上的 x 像素 → 門面上往右幾公尺
Y = lambda py, z=0.0: on_z(512, py, z)[1]                # 圖上的 y 像素 → 門面上多高

# ───────────── 材質 ─────────────
MAT.update({
 "石板": {"from": "concrete", "color": "#cbb183", "color2": "#846342", "rough": 0.86, "scale": 0.8, "bump": 1.0, "x1": 0.95},
 "縫": {"from": "soil", "color": "#6a563e", "color2": "#43351f"},
 "米牆": {"from": "plaster", "color": "#e6c78a", "color2": "#c08a48", "rough": 0.9, "bump": 0.2, "x1": 0.75, "scale": 0.55},
 "剝落": {"from": "plaster", "color": "#c9a981", "color2": "#a98660", "rough": 0.95, "bump": 0.8},
 "木框": {"from": "wood", "color": "#76492d", "color2": "#2f190d", "rough": 0.62, "bump": 0.6},
 "門木": {"from": "wood", "color": "#663a21", "color2": "#2b150a", "rough": 0.6, "bump": 0.55}, "裙木": {"from": "wood", "color": "#8a5a3e", "color2": "#4a2a19", "rough": 0.65, "bump": 0.55},
 "深木": {"from": "wood", "color": "#432515", "color2": "#231108", "rough": 0.65, "bump": 0.6},
 "招牌木": {"from": "wood", "color": "#a07040", "color2": "#563316", "rough": 0.7, "bump": 0.6},
 "淺木": {"from": "wood", "color": "#b98553", "color2": "#7b5230", "rough": 0.55, "bump": 0.5},
 "暗": {"from": "paint", "color": "#2a1c15", "rough": 0.8},
 "字紅": {"from": "paint", "color": "#5a1216", "color2": "#4a0d12", "rough": 0.9},
 "黃銅": {"from": "gold", "color": "#d9a94c", "color2": "#7a5628", "rough": 0.28},
 "鐵黑": {"from": "iron", "color": "#46413d", "color2": "#2c2825", "rough": 0.5},
 "燈泡": {"from": "light", "color": "#ffd07a", "x1": 20}, "燈泡殼": {"from": "glass", "color": "#ffdca0"},
 "燈心": {"from": "light", "color": "#fff0c0", "x1": 14}, "燈玻璃": {"from": "light", "color": "#ffd27c", "x1": 3.4},
 "吊燈泡": {"from": "light", "color": "#ffd590", "x1": 6},
 "陶": {"from": "plaster", "color": "#844b30", "color2": "#60341d", "rough": 0.85},
 "灌木葉": {"from": "leaf", "color": "#4d7430", "color2": "#8ca349"},
 "藤葉": {"from": "ivy", "color": "#48702f", "color2": "#7c9c48"},
 "草": {"from": "grass", "color": "#7f9c3a", "color2": "#4d6b26"},
 "落葉橘": {"from": "leaf", "color": "#a9541f", "color2": "#c67a32", "trans": 0.3},
 "落葉黃": {"from": "leaf", "color": "#b9853a", "color2": "#cf9f50", "trans": 0.3},
 "黑板": {"from": "paint", "color": "#39413c", "color2": "#2f3632", "rough": 0.85, "x1": 0.4},
 "粉筆": {"from": "paint", "color": "#ece9de", "rough": 1.0},
 "紙": {"from": "paint", "color": "#efe5cc", "color2": "#e2d3b2", "rough": 0.8},
 "玻璃": {"from": "glass", "color": "#dfe6e4"},
 "窗玻璃": {"from": "paint", "color": "#4a5053", "color2": "#363c40", "rough": 0.08},
 "窗簾": {"from": "cloth", "color": "#e9ddc2"}, "紅墊": {"from": "felt", "color": "#8f2f2a"},
 "內牆": {"from": "plaster", "color": "#dcb07c", "color2": "#bd8a57", "x1": 0.4}, "地板": {"from": "planks", "color": "#8d5d38", "color2": "#573620", "rough": 0.45},
 "天花板": {"from": "plaster", "color": "#cdb08a", "color2": "#b89a72"},
 "灰泥": {"from": "plaster", "color": "#ada08b", "color2": "#8e816c"},
 "屋瓦": {"from": "plaster", "color": "#8f4a33", "color2": "#683223", "rough": 0.85, "x1": 0.7},
 "紅磚": {"from": "brick", "color": "#985944", "color2": "#7c4336", "color3": "#b6a893"},
 "淡牆": {"from": "plaster", "color": "#cfc0a0", "color2": "#b39b75"},
 "綠漆": {"from": "wood", "color": "#4d6b52", "color2": "#365040", "rough": 0.5}, "藍漆": {"from": "wood", "color": "#4a6a7c", "color2": "#33505f", "rough": 0.5},
 "遮陽布": {"from": "cloth", "color": "#e8dcc0"}, "綠布": {"from": "cloth", "color": "#5b7d58"}, "紅布": {"from": "cloth", "color": "#a24a38"},
 "柏油": {"from": "asphalt", "color": "#5a5753", "color2": "#474441"}, "樹葉": {"from": "leaf", "color": "#557a2c", "color2": "#8aa03e"},
 "白瓷": {"from": "ceramic", "color": "#e6e0d2"}, "hair": {"spec": 0.5}})

# ───────────── 地面：石板一格 1.02×1.5（再乘 K），排法照圖 ─────────────
CX, RZ = 1.02*K, [z*K for z in (0, 1.55, 3.08, 4.61, 6.10, 7.55, 9.05, 10.55, 12.05, 13.5)]
def outline(w, d, seed):                                 # 一塊石板的外形：四個角磨圓、邊不直
    q = random.Random(seed); P = []; h = [(-w/2, -d/2, 1, 0), (w/2, -d/2, 0, 1), (w/2, d/2, -1, 0), (-w/2, d/2, 0, -1)]
    for i, (x, y, ux, uy) in enumerate(h):
        L = w if ux else d; r0 = q.uniform(.02, .05); vx, vy = -uy, ux
        P += [(x+vx*r0*.95+ux*.004, y+vy*r0*.95+uy*.004), (x+(ux+vx)*r0*.28, y+(uy+vy)*r0*.28), (x+ux*r0*.95+vx*.004, y+uy*r0*.95+vy*.004)]
        n = max(2, int(L/.16)); P += [(x+ux*L*k/n+vx*q.uniform(-.004, .011), y+uy*L*k/n+vy*q.uniform(-.004, .011)) for k in range(1, n)]
    return P
WW, HW, FD, HD = 1.0*K, .495*K, 1.478*K, .735*K
def slab(name, w, d, seed, cuts=(), amp=0.006):
    o = outline(w, d, seed); M[name] = {"make": "sculpt", "material": "石板", "detail": 0.012, "noise": {"amp": amp, "size": 0.22}, "parts": [part("extrude", o, [0, -.02, 0], turn=[-90, 0, 0], depth=.04, round=.013), part("extrude", [(x*(1+.007/w), y*(1+.007/d)) for x, y in o], [0, -.056, 0], turn=[-90, 0, 0], depth=.075, color="#64503a")] + [part("box", [1.0, 0.3, 0.009], [x*K, 0, z*K], turn=[0, a, 0], op="cut", color="#5a4632") for x, z, a in cuts]}
slab("整塊1", WW, FD, 3); slab("整塊2", WW, FD, 9); slab("裂一角", WW, FD, 5, [(0.40, 0.60, 48)]); slab("裂兩角", WW, FD, 7, [(0.42, 0.62, 40), (0.43, -0.60, -52)])
slab("半塊1", HW, FD, 11); slab("半塊2", HW, FD, 13); slab("小塊1", HW, HD, 15); slab("小塊2", HW, HD, 17)
PLAN = {0: "W W L H L W", 1: "W R W W W L", 2: "R A B L L A", 3: "W H L B A H", 4: "L B A R C R", 5: "W R W W L W"}      # 圖上看得到的：第幾排，第 −3 到 2 行
rnd = random.Random(7)
REF = load(os.path.join(FILM, "reference.webp")); LIN = lambda c: np.where(c <= .04045, c/12.92, ((c+.055)/1.055)**2.4); BRIGHT = LIN(np.array([0xea, 0xd1, 0xa7])/255.); SEEN = []
SIZE = {"整": (WW, FD), "裂": (WW, FD), "半": (HW, FD), "小": (HW, HD)}
def tint(m, x, z, s):                                    # 每塊石板的深淺照參考圖上那一塊的顏色
    w, d = SIZE[m[0]]; g = np.linspace(-.42, .42, 14); q = [proj(x+a*w, 0, z+b*d*s) for a in g for b in g]; q = [(u, v) for u, v in q if 2 < u < W-2 and 2 < v < H-2]
    if z > 0 and len(q) > 60:
        c = np.median(LIN(np.stack([sample(REF, np.array(u), np.array(v)) for u, v in q])), 0)/BRIGHT; k = float(np.clip(c.mean(), .50, 1.12)); c = c/c.mean(); SEEN.append([k*float(np.clip(e, .88, 1.14)) for e in c]); return SEEN[-1]
    c = rnd.choice(SEEN) if len(SEEN) > 8 else [.8, .8, .8]; k = rnd.uniform(.94, 1.06); return [k*e for e in c]
def cell(c, z0, z1, kind):
    x, z = (c + .5) * CX, (z0 + z1) / 2; sz = (z1 - z0) / (1.52*K); o = .255*K
    def one(m, dx, dz, t=0, s=1): put(m, (x+dx, 0, z+dz), turn=t, scale=[1.008, 1, round(sz*s*.99, 3)], tint=tint(m, x+dx, z+dz, sz*s))
    if kind == "W": one(rnd.choice(["整塊1", "整塊2"]), 0, 0, rnd.choice([0, 180]))
    if kind in "ABC": one("裂兩角" if kind == "B" else "裂一角", 0, 0, 180 if kind == "C" else 0)
    if kind == "H": one("半塊1", -o, 0, rnd.choice([0, 180])); one("半塊2", o, 0, rnd.choice([0, 180]))
    if kind in "LR":
        s = -1 if kind == "L" else 1; one("小塊1", s*o, -(z1-z0)/4, rnd.choice([0, 180])); one("小塊2", s*o, (z1-z0)/4, rnd.choice([0, 180])); one(rnd.choice(["半塊1", "半塊2"]), -s*o, 0, rnd.choice([0, 180]))
note("廣場的石板：圖上看得到的照圖排，其他的接下去")
for r in range(9):
    for c in range(-10, 10):
        k = PLAN[r].split()[c+3] if r in PLAN and -3 <= c <= 2 else rnd.choice("WWWHLRABW"); cell(c, RZ[r], RZ[r+1], k)

# ───────────── 門面 ─────────────
XL, XR, WH, BZ = -4.55, 4.65, 5.35, -5.6                 # 左右邊、牆高、房子的背面
DX0, DX1, DH = X(395)+.10, X(670)-.09, Y(275)+.045       # 牆上的門洞（被門框蓋住）
LX0, LX1 = X(421), X(645); LW = LX1-LX0                  # 門扇
WC, WHALF = (X(17), X(1017)), .985                       # 兩扇窗的中心、外框的半寬
WY0, WY1 = Y(558), Y(220)                                # 窗框的底和頂
hole = [(c-WHALF+.06, c+WHALF-.06) for c in WC]
xs = [XL, hole[0][0], hole[0][1], DX0, DX1, hole[1][0], hole[1][1], XR]
T = -.24                                                 # 牆的背面
wall = [box(xs[i], -.1, T, xs[i+1], WH, 0, round=0) for i in (0, 2, 4, 6)] + [box(DX0, DH, T, DX1, WH, 0, round=0)]
for a, b in hole: wall += [box(a, WY1-.05, T, b, WH, 0, round=0), box(a, -.1, T, b, WY0+.08, 0, round=0)]
wall += [box(XL, -.1, BZ, XL+.2, WH, T, round=0), box(XR-.2, -.1, BZ, XR, WH, T, round=0), box(XL, -.1, BZ-.2, XR, WH, BZ, round=0)]
shape("餐廳的牆", "米牆", wall); put("餐廳的牆", id="餐廳的牆")
# 牆腳剝落的灰泥：薄薄的一片，照圖上的輪廓
def flat(px, z, d, **k): return part("extrude", [on_z(a, b, z) for a, b in px], [0, 0, z], depth=d, **k)
shape("剝落的牆", "剝落", [flat([(396, 455), (386, 451), (377, 462), (379, 472), (366, 476), (358, 486), (362, 496), (352, 503), (350, 507), (398, 507)], .003, .008),
  flat([(668, 405), (676, 414), (680, 424), (690, 429), (692, 441), (688, 450), (692, 461), (700, 470), (708, 474), (712, 488), (709, 497), (716, 507), (666, 507)], .003, .008)]); put("剝落的牆")
# 橫梁和角柱
shape("橫梁", "木框", [box(XL-.12, Y(37), 0, XR+.12, Y(37)+.34, .10, round=.014), box(XL-.12, Y(37)-.028, 0, XR+.12, Y(37)+.004, .075, material="深木", round=.006), box(XL-.14, Y(37)+.33, 0, XR+.14, Y(37)+.40, .15, material="深木", round=.01),
  *[box(s-.11, -.05, -.02, s+.11, Y(37), .055, round=.012) for s in (XL+.06, XR-.06)]]); put("橫梁", id="橫梁")
# 牆裙：窗和門之間、窗的下面
RAIL = Y(505); wain = []
def planks(a, b, y1):
    n = max(1, int(round((b-a)/.115))); w = (b-a)/n
    return [part("box", [w-.007, y1-.09, .026], [a+w/2, (y1+.09)/2, .012], round=.005, repeat={"count": n, "step": [round(w, 5), 0, 0]}), box(a, -.06, 0, b, .115, .046, round=.008)]
for a, b in ((WC[0]+WHALF, X(395)), (X(670), WC[1]-WHALF)): wain += planks(a, b, RAIL-.04) + [box(a, RAIL-.085, 0, b, RAIL, .05, round=.01), box(a, RAIL-.008, 0, b, RAIL+.016, .072, round=.008)]
for a, b in ((XL+.17, WC[0]-WHALF), (WC[1]+WHALF, XR-.17)): wain += planks(a, b, RAIL-.04) + [box(a, RAIL-.085, 0, b, RAIL, .05, round=.01), box(a, RAIL-.008, 0, b, RAIL+.016, .072, round=.008)]
for c in WC: wain += planks(c-WHALF, c+WHALF, WY0+.01)
shape("牆裙", "裙木", wain); put("牆裙")

# ───────────── 窗 ─────────────
FW = .15                                                 # 外框寬
G0, G1 = Y(528), WY1-FW                                  # 玻璃的底和頂
def window(c):
    a, b = c-WHALF, c+WHALF; p = [box(a, WY0+.1, -.02, a+FW, WY1, .06, round=.012), box(b-FW, WY0+.1, -.02, b, WY1, .06, round=.012), box(a-.005, WY1-FW, -.02, b+.005, WY1+.006, .066, round=.012)]
    p += [box(a-.03, WY0+.055, -.05, b+.03, G0-.0, .10, round=.012), box(a-.005, WY0-.01, -.02, b+.005, WY0+.06, .06, round=.01)]                                        # 窗台
    p += [box(a+FW-.01, G0-.02, -.20, a+FW+.045, G1+.01, -.03, material="門木", round=.008), box(b-FW-.045, G0-.02, -.20, b-FW+.01, G1+.01, -.03, material="門木", round=.008), box(a+FW, G1-.045, -.20, b-FW, G1+.01, -.03, material="門木", round=.008), box(a+FW, G0-.02, -.20, b-FW, G0+.03, -.03, material="門木", round=.008)]
    ym = Y(334); p += [box(c-.047, G0, -.10, c+.047, G1, -.045, material="門木", round=.008), box(a+FW, ym-.038, -.10, b-FW, ym+.038, -.045, material="門木", round=.008)]
    return p
shape("窗框", "木框", window(0)); shape("窗的玻璃", "玻璃", [box(-WHALF+FW+.05, G0+.036, -.080, -.053, Y(334)-.044, -.076, round=0), box(.053, G0+.036, -.080, WHALF-FW-.05, Y(334)-.044, -.076, round=0), box(-WHALF+FW+.05, Y(334)+.044, -.080, -.053, G1-.052, -.076, round=0), box(.053, Y(334)+.044, -.080, WHALF-FW-.05, G1-.052, -.076, round=0)])
for i, c in enumerate(WC): put("窗框", (c, 0, 0), id=f"窗{i+1}"); put("窗的玻璃", (c, 0, 0), id=f"窗玻璃{i+1}")
# 窗簾：一道褶一條管子，上面散開、中間綁起來、下面再垂直垂下
def curtain(s):                                          # s=1：綁在右邊；原點是窗框的內緣
    q = random.Random(4+s); p = []; top, tie, bot = G1+.10, Y(432), G0-.10; n = 9
    for i in range(n):
        u = i/(n-1); x0 = -.015-u*.40; x1 = -.012-u*.115; x2 = -.005-u*.19; z = .022*(-1)**i
        c = [[x0, top, z], [x0*.99, top-.25, z*1.1], [x0*.80, (top+tie)/2+.10, z], [x1*1.25, tie+.13, z*.6], [x1, tie, z*.3], [x1*1.12, tie-.12, z*.6], [x2, tie-.35, z*1.1], [x2, bot, z*1.2]]
        p.append(part("tube", [[a*s, b, d+q.uniform(-.004, .004)] for a, b, d in c], r=[.036, .036, .031, .020, .017, .020, .026, .027], sides=10))
    p += [part("tube", [[.010*s, tie+.035, -.035], [-.07*s, tie, .048], [-.145*s, tie-.02, -.035]], r=.022, scale=[1, 1.5, 1], at=[0, -tie*.5, 0], sides=12)]
    return p
shape("窗簾右", "窗簾", curtain(1)); shape("窗簾左", "窗簾", curtain(-1))
for c in WC: put("窗簾右", (c+WHALF-FW-.02, 0, -.30)); put("窗簾左", (c-WHALF+FW+.02, 0, -.30))
shape("窗簾桿", "黃銅", [part("cylinder", [.011, 1.9], [0, G1+.13, -.30], turn=[0, 0, 90])]); [put("窗簾桿", (c, 0, 0)) for c in WC]

# ───────────── 大門 ─────────────
FX0, FX1, FT = X(395), X(670), Y(248)
door = [box(FX0, -.05, -.10, LX0-.028, FT-.02, .075, round=.014), box(LX1+.024, -.05, -.10, FX1, FT-.02, .075, round=.014), box(FX0-.004, Y(272)+.012, -.10, FX1+.004, FT, .080, round=.014),
        box(LX0-.036, -.05, -.24, LX0-.008, Y(272)+.02, .02, material="深木", round=.004), box(LX1+.006, -.05, -.24, LX1+.032, Y(272)+.02, .02, material="深木", round=.004), box(LX0-.03, Y(272)-.012, -.24, LX1+.03, Y(272)+.02, .02, material="深木", round=.004), box(LX0-.03, -.08, -.26, LX1+.03, .012, .05, material="深木", round=.005)]
shape("門框", "木框", door); put("門框", id="門框")
HX, HZ = LX1, -.055                                      # 鉸鏈：門扇的右邊
lx = lambda px: X(px)-HX                                 # 圖上的 x → 門扇自己的座標
TOP = Y(277); leaf = []
def rail(a, b, c, d, z=.0, **k): leaf.append(box(lx(a), Y(d), -.046, lx(b), Y(c), z, round=.005, **k))
S0, S1, S2, S3 = 421.8, 453, 611, 644.2
rail(S0, S1, 277, 641.5); rail(S2, S3, 277, 641.5); rail(S1, S2, 277, 303); rail(S1, S2, 487, 517); rail(S1, S2, 610, 641.5)
leaf += [box(lx(S1), Y(487), -.034, lx(S2), Y(303), -.016), box(lx(S1), Y(610), -.034, lx(S2), Y(517), -.016)]
for a, b, n, c, d in ((S1+2, 487, 2, 305, 485), (577, S2-2, 2, 305, 485), (487, 577, 4, 405, 485), (S1+2, S2-2, 7, 520, 608)):      # 直的木板條
    w = (lx(b)-lx(a))/n; leaf.append(part("box", [w-.006, Y(c)-Y(d), .012], [lx(a)+w/2, (Y(c)+Y(d))/2, -.011], round=.004, repeat={"count": n, "step": [round(w, 5), 0, 0]}))
for a, b, c, d in ((487, 495, 299, 403), (570, 578, 299, 403), (487, 578, 299, 306), (487, 578, 396, 403)): leaf.append(box(lx(a), Y(d), -.05, lx(b), Y(c), .012, round=.004, material="深木"))      # 小窗的框
leaf += [box(lx(494), Y(397), -.030, lx(571), Y(305), -.004, material="窗玻璃", round=0)]
hx, h0, h1 = lx(438.5), Y(522), Y(452)
leaf += [part("extrude", [[-.022, 0], [.022, 0], [.022, .018], [.037, .03], [.037, h1-h0-.03], [.022, h1-h0-.018], [.022, h1-h0], [-.022, h1-h0], [-.022, h1-h0-.018], [-.037, h1-h0-.03], [-.037, .03], [-.022, .018]], [hx, h0, .004], depth=.008, material="黃銅"),
         part("tube", [[hx, h0+.045, .004], [hx, h0+.055, .050], [hx, (h0+h1)/2, .066], [hx, h1-.055, .050], [hx, h1-.045, .004]], r=[.012, .013, .015, .013, .012], material="黃銅", sides=18)]
leaf += [part("cylinder", [.012, .085], [-.002, y, .008], material="黃銅", sides=14) for y in (.32, 1.05, Y(341))]
nail = (lx(531), Y(404)); leaf += [part("ball", .009, [nail[0], nail[1], .016], material="鐵黑"), *[part("capsule", [[nail[0], nail[1], .016], [lx(p), Y(422), .010]], r=.0022, material="深木", sides=8) for p in (507, 556)]]
leaf += [part("extrude", [[lx(p), Y(q)] for p, q in ((497, 423), (530, 421), (567, 420), (568, 445), (567, 470), (532, 471), (497, 468), (496, 446))], [0, 0, .008], depth=.012, material="紙")]
shape("門扇", "門木", leaf)

# ───────────── 招牌 ─────────────
SZ = .065; SP = [(340, 98), (420, 100), (560, 99), (640, 101), (724, 99), (725, 112), (723, 132), (714, 136), (724, 140), (725, 160), (722, 186), (712, 189), (722, 193), (721, 216), (714, 221), (600, 219), (480, 221), (347, 219), (341, 212), (341, 187), (351, 184), (341, 180), (339, 160), (340, 138), (350, 135), (339, 131)]
shape("招牌", "招牌木", [part("extrude", [on_z(a, b, SZ) for a, b in SP], [0, 0, SZ-.03], depth=.06, round=.008), *[part("lathe", [[0, .012], [.010, .010], [.017, .004], [.018, 0]], [*on_z(a, b, SZ), SZ-.002], turn=[90, 0, 0], material="鐵黑", sides=18) for a, b in ((352.5, 113.5), (354.5, 205.5), (715.5, 113), (709, 205.5))],
  *[part("box", [w, .004, .004], [*on_z(a, b, SZ), SZ], turn=[0, 0, t], material="深木", round=0) for a, b, w, t in ((374, 136, .20, 1), (366, 184, .15, -2), (695, 133, .18, -3), (692, 188, .20, 2))], box(-.8, Y(200), 0, 1.0, Y(120), .03, material="深木", round=0)]); put("招牌", id="招牌")
bx0, by0, bx1, by1 = 432, 108, 632, 212; c = REF[by0:by1, bx0:bx1]; l = np.einsum("ijk,k->ij", c, np.array([.3, .59, .11], np.float32)); red = c[..., 0]-c[..., 1]; m = np.clip((.40-l)/.16, 0, 1); up = 5
yy, xx = np.meshgrid((np.arange(c.shape[0]*up)+.5)/up, (np.arange(c.shape[1]*up)+.5)/up, indexing="ij"); G = glyphs(blur(sample(m[..., None], xx, yy)[..., 0], 1.9), tol=.9, small=70)
letters = [[on_z(bx0+(x+.5)/up, by0+(y+.5)/up, SZ) for x, y in p] for p in G]; LY = Y(160)
shape("招牌字", "字紅", [part("extrude", [[x, y-LY] for x, y in p], depth=.012) for p in letters]); put("招牌字", (0, LY, SZ+.008), id="招牌字")

# ───────────── 燈泡串：電線照圖上的點，圖外面左右對稱接下去 ─────────────
BZ1 = .17; rope = [(-420, 0), (-360, 14), (-270, 40), (-185, 54), (-100, 60), (-40, 57), (0, 53), (60, 62), (147, 63), (230, 55), (316, 42), (400, 27), (486, 8), (530, -5), (575, 8), (661, 27), (747, 42), (832, 54), (917, 61), (1000, 62), (1060, 60), (1140, 52), (1225, 36), (1310, 12), (1360, -4)]
wire = [on_z(a, b, BZ1) for a, b in rope]
shape("電線", "鐵黑", [part("tube", [[x, y, BZ1] for x, y in wire], r=.009, sides=8)] + [part("capsule", [[x, y, BZ1], [x, y+.03, .05]], r=.006, sides=8) for x, y in (wire[0], wire[13], wire[-1])]); put("電線", id="電線")
shape("燈泡", "鐵黑", [part("lathe", [[0, 0], [.020, 0], [.028, -.018], [.030, -.085], [.026, -.092], [0, -.092]], sides=14), part("lathe", [[.018, -.090], [.034, -.108], [.052, -.138], [.056, -.158], [.050, -.182], [.030, -.203], [0, -.212]], smooth=True, material="燈泡殼", sides=20), part("ellipsoid", [.030, .036, .030], [0, -.152, 0], material="燈泡", sides=12)])
bulbs = [-363, -278, -193, -108, -23, 62, 147, 232, 318, 402, 487, 573, 659, 744, 829, 915, 1000, 1085, 1170, 1255, 1330]
wx = np.array([p[0] for p in wire]); wy = np.array([p[1] for p in wire])
for i, b in enumerate(bulbs): x = on_z(b, 50, BZ1)[0]; put("燈泡", (x, float(np.interp(x, wx, wy))+.004, BZ1), id=f"燈泡{i+1}")

# ───────────── 壁燈 ─────────────
LZ = .20; f = lambda n: [[r, y] for r, y in n]
lamp = [box(-.040, .40, 0, .040, .62, .022, material="鐵黑", round=.006), part("tube", [[0, .565, .015], [0, .575, .10], [0, .550, .165], [0, .500, LZ]], r=.011, sides=12), part("tube", [[0, .44, .015], [0, .455, .07], [0, .52, .11]], r=.008, sides=10), part("torus", [.020, .006], [0, .452, LZ], turn=[90, 0, 0], sides=16), part("lathe", [[0, .44], [.016, .435], [.022, .415], [.03, .405]], [0, 0, LZ], sides=16)]
q4 = dict(sides=4, turn=[0, 45, 0]); s2 = math.sqrt(2)
lamp += [part("lathe", [[.03*s2, .41], [.055*s2, .395], [.135*s2, .305], [.148*s2, .296], [.148*s2, .280], [.12*s2, .276], [0, .30]], [0, 0, LZ], **q4), part("lathe", [[.078*s2, .072], [.092*s2, .066], [.092*s2, .050], [.045*s2, .030], [.02*s2, .012], [0, .010]], [0, 0, LZ], **q4), part("lathe", [[0, 0], [.012, .002], [.017, .014], [.010, .028], [0, .03]], [0, -.012, LZ], sides=14)]
lamp += [part("capsule", [[a*.076, .070, LZ+b*.076], [a*.112, .285, LZ+b*.112]], r=.0065, sides=8) for a in (1, -1) for b in (1, -1)]
lamp += [part("lathe", [[.070*s2, .075], [.105*s2, .280]], [0, 0, LZ], material="燈玻璃", **q4), part("lathe", [[0, .10], [.020, .112], [.027, .135], [.018, .175], [.006, .205], [0, .215]], [0, 0, LZ+.088], material="燈心", smooth=True, sides=14)]
shape("壁燈", "鐵黑", lamp)
LAMPS = [(X(325, LZ), Y(311, LZ)+.012), (X(736.5, LZ), Y(311, LZ)+.012)]
for i, (x, y) in enumerate(LAMPS): put("壁燈", (x, y, 0), id=f"壁燈{i+1}")

# ───────────── 盆栽 ─────────────
shape("花盆", "陶", [part("lathe", [[0, 0], [.225, 0], [.238, .015], [.292, .372], [.300, .380], [.338, .384], [.345, .395], [.345, .520], [.336, .530], [.300, .530], [.290, .47], [0, .47]], sides=44), part("cylinder", [.293, .012], [0, .475, 0], material="縫", sides=30), part("lathe", [[0, .47], [.18, .478], [.29, .47]], material="縫", sides=30)])
POTS = [on_y(258, 687), on_y(803, 687)]
shape("灌木的底", "深綠", [part("ellipsoid", [.365, .355, .365], [0, .40, 0], sides=28)]); MAT["深綠"] = {"from": "felt", "color": "#33491f"}
shape("灌木的莖", "深木", [part("capsule", [[a*.05, 0, b*.05], [a*.14, .22, b*.14]], r=.011, sides=8) for a, b in ((1, .3), (-1, .2), (.4, 1), (-.5, .9), (.1, -1), (0, .2))])
for i, (x, z) in enumerate(POTS): z -= .30; put("花盆", (x, 0, z), id=f"花盆{i+1}"); put("灌木的莖", (x, .47, z)); put("灌木的底", (x, .62, z), id=f"灌木底{i+1}"); PLACE.append({"id": f"灌木{i+1}", "model": {"make": "ivy", "on": [f"灌木底{i+1}"], "seed": 11+i, "leafSize": .060, "leafShape": 0, "density": 1.5, "hang": 0, "leaf": "灌木葉", "strands": [{"at": R([x, 1.02, z]), "box": [.45, .45, .45], "count": 260, "length": .55, "toward": [0, .2, 0], "wander": 1.2}]}})

# ───────────── 腳踏墊 ─────────────
MX0, MX1, MZ0, MZ1 = -.412, .540, .055, 1.0
cols = [("#b5532f", 26), ("#d8a03c", 10), ("#c4b46a", 5), ("#7f9358", 5), ("#d9b25a", 9), ("#b5532f", 10), ("#d98a3a", 12), ("#dcb765", 18), ("#c4774a", 22), ("#dcb765", 16), ("#7f9358", 5), ("#d9b25a", 9), ("#b5532f", 12), ("#7f9358", 5), ("#b5532f", 14)]; tot = sum(w for _, w in cols); x = MX0; mat = []
for i, (cc, w) in enumerate(cols): w = w/tot*(MX1-MX0); mat.append(box(x, 0, MZ0, x+w+.0005, .014, MZ1, color=cc, round=0)); x += w
mat += [part("box", [.006, .006, .03], [MX0+.012, .006, MZ1+.012], color="#cdb27a", round=0, repeat={"count": 48, "step": [round((MX1-MX0-.024)/47, 5), 0, 0]}), part("box", [.006, .006, .03], [MX0+.012, .006, MZ0-.012], color="#cdb27a", round=0, repeat={"count": 48, "step": [round((MX1-MX0-.024)/47, 5), 0, 0]})]
MAT["墊子"] = {"from": "cloth", "color": "#ffffff", "rough": 0.95, "bump": 1.0}
shape("腳踏墊", "墊子", mat); put("腳踏墊", (0, .004, 0), id="腳踏墊", turn=.6)

# ───────────── 菜單黑板（人字架） ─────────────
BW, BH, LEAN = .50, .80, 9.0                             # 寬、斜面的長、往後靠幾度
def easel():
    p = [box(-BW/2, 0, -.022, -BW/2+.04, BH, 0, round=.005), box(BW/2-.04, 0, -.022, BW/2, BH, 0, round=.005), box(-BW/2+.03, BH-.042, -.021, BW/2-.03, BH, -.001, round=.005), box(-BW/2+.03, .115, -.021, BW/2-.03, .155, -.001, round=.005)]
    return p + [box(-BW/2+.034, .15, -.016, BW/2-.034, BH-.036, -.008, material="黑板", round=0)]
def lean(p, a, s):                                       # 整片繞著頂端往後靠
    c, d = math.cos(math.radians(a)), math.sin(math.radians(a)); p = dict(p); x, y, z = p["at"]; y -= BH; p["at"] = R([x, BH*c+y*c-z*d*s*0-0*y, -y*d*s+z*c]); p["turn"] = [a*s*-1, 0, 0]; return p
MENU = [("牛肉麵", "120"), ("滷肉飯", "45"), ("蛤蜊湯", "60"), ("燙青菜", "40"), ("紅茶", "30")]
face = easel(); chalk = [{"text": "Menu", "size": .058, "depth": .003, "font": "Bradley Hand|黑體", "at": [0, .70, -.0065], "turn": [0, 180, 0], "material": "粉筆"}, box(-.13, .655, -.0085, .13, .659, -.0055, material="粉筆", round=0)]
for i, (a, b) in enumerate(MENU): y = .600-i*.082; chalk += [{"text": a, "size": .047, "depth": .003, "font": "圓體|黑體", "align": "left", "at": [-.175, y, -.0065], "turn": [0, 180, 0], "material": "粉筆"}, {"text": b, "size": .036, "depth": .003, "font": "Bradley Hand|黑體", "align": "right", "at": [.175, y, -.0065], "turn": [0, 180, 0], "material": "粉筆"}]
def tilt(p):                                             # 黑板的平面座標 (x, y, z 往外) → 人字架前面那一片
    c, d = math.cos(math.radians(LEAN)), math.sin(math.radians(LEAN)); p = dict(p); x, y, z = p["at"]; p["at"] = R([x, y*c+z*d, (BH-y)*d+z*c]); t = p.get("turn", [0, 0, 0]); p["turn"] = [-LEAN if t[1] == 0 else LEAN, t[1], 0]; return p
def board_point(x, y, out=0.0):                          # 黑板上的一點 → 世界座標（給手指用）
    q = tilt({"at": [x, y, out]})["at"]; c, s = math.cos(math.radians(BT)), math.sin(math.radians(BT)); return [BX+q[0]*c+q[2]*s, q[1], BZZ-q[0]*s+q[2]*c]
back = [{**tilt(p)} for p in easel()]
for p in back: p["at"] = [p["at"][0], p["at"][1], round(-p["at"][2]-.004, 4)]; p["turn"] = [LEAN, 0, 0]
shape("菜單黑板", "淺木", [tilt(p) for p in face + chalk] + back + [part("cylinder", [.007, BW+.012], [0, BH*math.cos(math.radians(LEAN))-.012, -.004], turn=[0, 0, 90], material="鐵黑")])
BX, BZZ, BT = .885, .52, -20                             # 黑板的位置、轉幾度（負的＝面向畫面左邊）
put("菜單黑板", (BX, 0, BZZ), turn=BT, id="菜單黑板")

# ───────────── 門上的小菜單、常春藤 ─────────────
shape("門上的字", "暗", [{"text": "MENU", "size": .036, "depth": .003, "gap": .008, "at": [0, .096, 0], "turn": [0, 180, 0], "font": "Chalkboard Bold|黑體"}] + [box(x0, y-.0025, 0, x1, y+.0025, .003, round=0) for i in range(5) for y in (.058-.028*i,) for x0, x1 in ((-.150, -.150+.085+.012*((i*7) % 4)), (.012, .050), (.105, .148))])
note("常春藤：長在橫梁和牆的右上角，垂到窗框前面")
M["常春藤"] = {"make": "ivy", "on": ["餐廳的牆", "橫梁"], "seed": 3, "leafSize": .125, "density": .8, "hang": .5, "leaf": "藤葉", "strands": [
  {"at": R([3.05, 3.55, .10]), "box": [.55, .20, .08], "count": 34, "length": .85, "toward": [-.1, -1, 0], "wander": .55},
  {"at": R([2.55, 3.55, .10]), "box": [.35, .12, .08], "count": 14, "length": .9, "toward": [-1, -.02, 0], "wander": .45},
  {"at": R([2.62, 2.95, .05]), "box": [.12, .10, .05], "count": 3, "length": 1.0, "toward": [-1, -.10, 0], "wander": .22},
  {"at": R([2.72, 2.70, .06]), "box": [.12, .10, .05], "count": 3, "length": 1.0, "toward": [-.02, -1, 0], "wander": .20},
  {"at": R([3.9, 3.7, .10]), "box": [.7, .5, .08], "count": 46, "length": 1.6, "toward": [.1, -1, 0], "wander": .6},
  {"at": R([4.45, 1.6, .06]), "box": [.12, 1.5, .08], "count": 24, "length": 1.3, "toward": [0, 1, 0], "wander": .5}]}
PLACE.append({"id": "常春藤", "model": "常春藤"})

# ───────────── 縫裡的草、落葉（位置照圖） ─────────────
for i in range(3): M[f"草叢{i+1}"] = {"make": "grass", "height": .11+.02*i, "radius": .045+.01*i, "blades": 40+10*i, "leaf": "草", "seed": 3+i}
for i, (px, py, s) in enumerate(((30, 706, 1.0), (150, 777, .9), (103, 868, 1.0), (313, 866, .8), (440, 868, .4), (68, 972, 1.5), (100, 972, .7), (85, 1108, 1.5), (247, 1110, .9), (237, 1194, .9), (236, 1216, .7), (650, 1108, .8), (745, 972, .8), (875, 776, .7), (962, 863, 1.0), (940, 968, 1.0), (972, 985, 1.4), (788, 1200, 1.1), (895, 652, .9), (102, 652, .8), (168, 652, .6), (343, 652, .9))):
    x, z = on_y(px, py); put(f"草叢{i%3+1}", (x, -.02, max(z, .07)), scale=round(s*1.3, 2), turn=i*47)
for i in range(70):
    c = rnd.randint(-10, 9); r = rnd.randint(1, 8); x = c*CX+rnd.uniform(-.02, .02); z = RZ[r]+rnd.uniform(-.02, .02)
    if abs(x) < 2.9 and z < 7: continue
    put(f"草叢{i%3+1}", (x, -.02, z), scale=rnd.uniform(.5, 1.2), turn=rnd.uniform(0, 360))
maple = [[0, -.045], [.004, -.012], [.026, -.02], [.021, -.006], [.05, .004], [.036, .014], [.04, .03], [.018, .022], [.012, .038], [0, .062]]; maple = maple+[[-x, y] for x, y in maple[-2:0:-1]]
oval = [[0, -.05], [.003, -.028], [.018, -.012], [.022, .008], [.013, .03], [0, .047], [-.013, .03], [-.022, .008], [-.018, -.012], [-.003, -.028]]
for n_, o_, mt in (("楓葉", maple, "落葉橘"), ("葉子橘", oval, "落葉橘"), ("葉子黃", oval, "落葉黃")): shape(n_, mt, [part("extrude", o_, [0, .006, 0], turn=[-82, 0, 0], depth=.002)])
for i, (px, py, m_, s_) in enumerate(((896, 1083, "葉子黃", 1.5), (937, 1132, "楓葉", 1.45))): x, z = on_y(px, py); put(m_, (x, .012, z), scale=s_*1.5, turn=(-65, 40)[i], tilt=[-9, 6])
for i in range(44):
    x, z = rnd.uniform(-7.5, 7.5), rnd.uniform(.3, 10.8)
    if abs(x) < 3.2 and z < 7.5: continue
    put(rnd.choice(["楓葉", "葉子橘", "葉子黃"]), (x, .004, z), scale=rnd.uniform(.8, 1.5), turn=rnd.uniform(0, 360))
for f_ in ("inside.py", "around.py", "people.py", "shots.py"):                                   # 餐廳裡面、圖外面、人、光和鏡頭
    if os.path.exists(os.path.join(HERE, f_)): exec(open(os.path.join(HERE, f_)).read())

# ───────────── 寫出來 ─────────────
J = lambda v: json.dumps(v, ensure_ascii=False)
def block(name, items, br="{}"): return f' "{name}": {br[0]}\n' + "\n".join("  "+t for t in items) + f"\n {br[1]}"
def rows(d): k = list(d.items()); return [f"{J(a)}: {J(b)}" + ("," if i+1 < len(k) else "") for i, (a, b) in enumerate(k)]
def lst(v): last = max((i for i, q in enumerate(v) if not isinstance(q, str)), default=-1); return [q if isinstance(q, str) else J(q)+("," if i < last else "") for i, q in enumerate(v)]
out = "// 餐廳門口的傍晚。這一份是 make/build.py 產生的：要改就改 make/ 裡的程式再跑一次\n{\n" + ",\n".join([f' {J(a)}: {J(b)}' for a, b in HEAD.items()] + [block("materials", rows(MAT)), block("models", rows(M)), block("place", lst(PLACE), "[]"), block("actors", lst(ACT), "[]"), block("lights", lst(LIGHTS), "[]"), block("shots", lst(SHOTS), "[]")]) + "\n}\n"
NAME = sys.argv[1] if len(sys.argv) > 1 else "film.json"      # 想先試試看：python3 make/build.py _試.json，不動正在打包的那一份
open(os.path.join(FILM, NAME), "w").write(out); print(NAME, len(out)//1024, "KB；模型", len(M), "擺放", sum(not isinstance(q, str) for q in PLACE), "材質", len(MAT))
