#!/usr/bin/env python3
"""把 GNM（Google，Apache 2.0）整理成 img2movie 自己的人物底模：assets/human/base.bin。

只有要換底模的時候才需要跑；引擎執行時只讀 base.bin，不碰 GNM。需要 numpy、scipy。

    python3 tools/human/make_base.py GNM資料夾 [--out assets/human/base.bin]

GNM資料夾裡要有 gnm_body.npz、gnm_openxr_head.npz（Hugging Face 的 google/gnm-v4），
以及 68 個臉部特徵點 head68.txt（GNM 版本庫的 ibug 對照表，每列三組「頂點 權重」）。

取出來的東西：網格、「尺寸怎麼影響形狀」（壓成幾十個方向）、68 個表情、關節權重，
再加上這裡自己算的：量尺寸用的圈和點、眼皮和嘴唇的線、把手編輯的影響範圍。
座標換成引擎的：公尺、Y 向上、面向 −Z、右手在 +X。左右完全對稱，所以只存一半。
"""
import argparse, json, os, struct, sys, zlib
from collections import Counter, deque

import numpy as np
import scipy.sparse as sp
import scipy.sparse.linalg as sl

ap = argparse.ArgumentParser()
ap.add_argument("gnm"); ap.add_argument("--out", default="assets/human/base.bin")
ap.add_argument("--dump", help="把引擎外檢查用的完整資料另存成 .npz")
A = ap.parse_args()
np.set_printoptions(suppress=True, linewidth=200)

# ── 讀 GNM，換成引擎座標（繞 Y 轉 180 度），並做成左右對稱 ──────────────────────────
b = np.load(os.path.join(A.gnm, "gnm_body.npz")); o = np.load(os.path.join(A.gnm, "gnm_openxr_head.npz"))
ROT = np.array([-1.0, 1.0, -1.0]); FX = np.array([-1.0, 1.0, 1.0])               # FX：左右鏡射
mir = b["mirror_indices"].astype(int); N = len(mir)
sym = lambda D: 0.5 * (D + D[..., mir, :] * FX)                                   # 向量場的對稱部分
T0 = b["template_vertex_positions"].astype(np.float64) * ROT; T = sym(T0); QUADS = b["quads"].astype(int)
JN = [str(x) for x in b["joint_names"]]; JI = {n: k for k, n in enumerate(JN)}; PAR = b["joint_parent_indices"].astype(int)
jm = np.array([JI[n.replace("left_", "R_").replace("right_", "left_").replace("R_", "right_")] for n in JN])
jsym = lambda D: 0.5 * (D + D[..., jm, :] * FX)
J = jsym(b["template_joint_positions"].astype(np.float64) * ROT)
GN = [str(x) for x in b["vertex_group_names"]]; GR = b["vertex_groups"]; grp = lambda n: GR[GN.index(n)]; on = lambda n: grp(n) > 0.5
ID = [str(x) for x in b["identity_names"]]; pick = lambda p: [k for k, n in enumerate(ID) if n.startswith(p)]
VI = b["vertex_identity_basis"].astype(np.float64) * ROT; JB = b["joint_identity_basis"].astype(np.float64) * ROT; SK = b["skeletal_pca_mapping"].astype(np.float64)
s_, b_, h_, f_ = pick("skel"), pick("body"), pick("hand"), pick("face")
BV = sym(np.concatenate([np.einsum("ab,bvk->avk", SK, VI[s_]), VI[b_], VI[h_]])); BJ = jsym(np.concatenate([np.einsum("ab,bvk->avk", SK, JB[s_]), JB[b_], JB[h_]]))
FVfull = VI[f_]; FV = sym(FVfull); FJ = jsym(JB[f_]); nB, nF = len(BV), len(FV)
head = np.where(on("head"))[0]; hpos = -np.ones(N, int); hpos[head] = np.arange(len(head)); skin = on("skin"); W64 = b["skinning_weights"]; own = W64.argmax(0)
TRI = np.concatenate([QUADS[:, [0, 1, 2]], QUADS[:, [0, 2, 3]]])

# ── 頭部模型（表情用）和身體模型的頂點順序不同：眼睛牙齒同序，皮膚沿著面一圈圈對過去 ──────────
def match_head():
    HN = [str(x) for x in o["vertex_group_names"]]; HG = o["vertex_groups"]; q = hpos[QUADS]; q = q[(q >= 0).all(1)]; h = o["quads"].astype(int)
    t = b["template_vertex_positions"][head].astype(np.float64); x = o["template_vertex_positions"].astype(np.float64); same = np.zeros(len(head), bool)
    for n in ("left_eye", "right_eye", "upper_teeth_and_gums", "lower_teeth_and_gums", "tongue"):
        a, c = on(n)[head], HG[HN.index(n)] > 0.5; assert (a == c).all(); same |= a
    P, X = t[same], x[same]; pc, xc = P.mean(0), X.mean(0); U, S, Vt = np.linalg.svd((X - xc).T @ (P - pc)); R = (U @ Vt).T; s = S.sum() / ((X - xc) ** 2).sum(); y = s * (x - xc) @ R.T + pc
    E = lambda q: {(int(f[k]), int(f[(k + 1) % 4])): (i, k) for i, f in enumerate(q) for k in range(4)}
    Eb, Eh = E(q), E(h); sk = np.where(~same)[0]; tip = int(sk[np.argmax(t[sk][:, 2])]); near = sk[np.argsort(np.linalg.norm(y[sk] - t[tip], axis=1))[:3]]; first = next(e for e in Eb if e[0] == tip)
    for w in near:
        for e2 in [e for e in Eh if e[0] == w]:
            M, ok, dq, seen = {}, True, deque([(first, e2)]), set()
            while dq and ok:
                a, c = dq.popleft()
                if a in seen: continue
                if (a in Eb) != (c in Eh): ok = False; break
                if a not in Eb: continue
                (i, k), (j, l) = Eb[a], Eh[c]
                for r in range(4):
                    u, v = int(q[i][(k + r) % 4]), int(h[j][(l + r) % 4])
                    if M.setdefault(u, v) != v: ok = False; break
                    seen.add((u, int(q[i][(k + r + 1) % 4])))
                if ok:
                    for r in range(4):
                        g = (int(q[i][(k + r + 1) % 4]), int(q[i][(k + r) % 4]))
                        if g not in seen: dq.append((g, (int(h[j][(l + r + 1) % 4]), int(h[j][(l + r) % 4]))))
            if ok and len(M) > 5000:
                p = np.arange(len(head)); p[list(M)] = list(M.values()); assert len(set(p)) == len(p)
                return p, R, s
    sys.exit("頭部模型和身體模型對不起來")
PM, HR, HS = match_head(); inv = np.empty(len(PM), int); inv[PM] = np.arange(len(PM))

# 68 個特徵點 → 身體的頂點編號；左右取對稱（把鏡射那一點的權重合進來太囉嗦，直接在量的時候左右平均）
lm = np.loadtxt(os.path.join(A.gnm, "head68.txt")); LV = head[inv[lm[:, [0, 2, 4]].astype(int)]]; LW = lm[:, [1, 3, 5]]
LM = lambda V, i: np.einsum("k,...kd->...d", LW[i], V[..., LV[i], :])
LMIR = [16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 26, 25, 24, 23, 22, 21, 20, 19, 18, 17, 27, 28, 29, 30, 35, 34, 33, 32, 31, 45, 44, 43, 42, 47, 46, 39, 38, 37, 36, 41, 40, 54, 53, 52, 51, 50, 49, 48, 59, 58, 57, 56, 55, 64, 63, 62, 61, 60, 67, 66, 65]
print("特徵點左右差（公釐）", round(1000 * max(np.abs(LM(T, i) - LM(T, LMIR[i]) * FX).max() for i in range(68)), 2))

# ── 具名的點：每一點是三個頂點的加權平均 ─────────────────────────────────────
PT = {}
def pt(n, v, w=None): PT[n] = (np.resize(np.atleast_1d(v), 3).astype(int), np.array([1.0, 0, 0]) if w is None else np.asarray(w, float))
def near(p, m, V=T): c = np.where(m)[0]; return int(c[np.argmin(((V[c] - p) ** 2).sum(1))])
P_ = lambda V, n: np.einsum("k,...kd->...d", PT[n][1], V[..., PT[n][0], :])
# iBUG 的 0–16 從畫面左邊（人的右邊）數到右邊；引擎裡人的右邊是 +X
for n, i in {"nose.bridge": 27, "nose.tip": 30, "nose.base": 33, "chin": 8, "lip.upper": 51, "lip.lower": 57, "lip.middle": 62}.items(): pt(n, LV[i], LW[i])
for n, (r, l) in {"jaw": (4, 12), "temple": (0, 16), "cheek": (2, 14), "brow": (19, 24), "brow.in": (21, 22), "brow.out": (17, 26), "eye.in": (39, 42), "eye.out": (36, 45), "mouth": (48, 54), "nostril": (31, 35),
                  "lid.up1": (37, 44), "lid.up2": (38, 43), "lid.low1": (41, 46), "lid.low2": (40, 47)}.items(): pt(n + ".R", LV[r], LW[r]); pt(n + ".L", LV[l], LW[l])
ext = on("skin_exterior"); mid = np.abs(T[:, 0]) < 1e-4; both = lambda n, p, m: (pt(n + ".R", near(p, m)), pt(n + ".L", near(np.array(p) * FX, m)))
isB = lambda *n: ext & np.isin(own, [JI[x] for x in n]); torso = isB("hips", "spine_1", "spine_2", "spine_3"); y = lambda n: J[JI[n]][1]; hh = lambda f, a, c: y(a) + (y(c) - y(a)) * f
pt("crown", int(np.argmax(np.where(mid & ext, T[:, 1], -9)))); pt("sole", int(np.argmin(T[:, 1]))); pt("forehead", near(LM(T, 27) + [0, 0.045, 0.004], mid & ext)); pt("head.back", int(np.argmax(np.where(mid & on("head") & ext, T[:, 2], -9))))
pt("throat", near(np.array([0, hh(0.45, "neck", "head"), -9e-2]), mid & ext)); pt("nape", near(np.array([0, hh(0.5, "neck", "head"), 9e-2]), mid & ext)); pt("collar", near(np.array([0, y("neck") - 0.03, -0.09]), mid & ext))
pt("chest", near(np.array([0, hh(0.15, "spine_3", "neck"), -0.12]), mid & ext)); pt("belly", near(np.array([0, hh(0.3, "spine_1", "spine_2"), -0.12]), mid & ext)); pt("back", near(np.array([0, hh(0.1, "spine_3", "neck"), 0.12]), mid & ext)); pt("loin", near(np.array([0, hh(0.3, "spine_1", "spine_2"), 0.12]), mid & ext))
cr = np.where(mid & ext & (T[:, 1] < y("hips")))[0]; pt("crotch", int(cr[np.argmin(T[cr, 1])]))
sh = np.array(J[JI["right_arm"]]); m = isB("right_shoulder", "right_arm"); c = np.where(m)[0]; d = T[c] - sh; u = np.array([0.55, 0.83, 0]); pt("shoulder.R", int(c[np.argmax(d @ u - 0.3 * np.abs(d[:, 2]))])); pt("shoulder.L", mir[PT["shoulder.R"][0][0]])
both("breast", (0.092, hh(-0.02, "spine_3", "neck"), -0.16), torso); both("under", (0.092, hh(-0.32, "spine_3", "neck"), -0.16), torso)
for n, (a, c2) in {"elbow": ("right_elbow", 0.05), "knee": ("right_knee", -0.06)}.items(): p = J[JI[a]] + [0, 0, c2]; both(n, p, isB("right_arm", "right_elbow", "right_leg", "right_knee", "left_arm", "left_elbow", "left_leg", "left_knee"))
c = np.where(on("ears") & (T[:, 0] > 0) & ext)[0]; pt("ear.R", int(c[np.argmax(T[c, 1])])); pt("lobe.R", int(c[np.argmin(T[c, 1])]))
hd = np.where(on("right_hand") & ext)[0]; tip = J[JI["right_hand_middle_4"]]; pt("finger.R", int(hd[np.argmin(((T[hd] - tip) ** 2).sum(1))])); ft = isB("right_foot", "right_toe_base"); c = np.where(ft)[0]; pt("heel.R", int(c[np.argmax(T[c, 2])])); pt("toe.R", int(c[np.argmin(T[c, 2])]))
for n in ("ear", "lobe", "finger", "heel", "toe"): pt(n + ".L", mir[PT[n + ".R"][0][0]])
wr = J[JI["right_hand"]]; d = J[JI["right_hand_middle_1"]] - wr; d /= np.linalg.norm(d); q = T[hd] - wr; c = hd[np.abs(q @ d - 0.075) < 0.012]; ax = np.linalg.svd(T[c] - T[c].mean(0))[2][0]; k = (T[c] - T[c].mean(0)) @ ax; pt("palm.a.R", int(c[np.argmax(k)])); pt("palm.b.R", int(c[np.argmin(k)])); pt("palm.a.L", mir[PT["palm.a.R"][0][0]]); pt("palm.b.L", mir[PT["palm.b.R"][0][0]])

# ── 量圍度的圈：平面切過網格，存「哪條邊、切在哪裡」，換體型以後還是同一圈皮膚 ───────────────────
def girth(mask, p, n):
    n = np.asarray(n, float) / np.linalg.norm(n); t = TRI[mask[TRI].all(1)]; d = (T - p) @ n; s = d[t] > 0; k = s.sum(1); nx = {}
    for f in t[(k == 1) | (k == 2)]:
        e = [tuple(sorted((int(f[i]), int(f[(i + 1) % 3])))) for i in range(3) if (d[f[i]] > 0) != (d[f[(i + 1) % 3]] > 0)]
        nx.setdefault(e[0], []).append(e[1]); nx.setdefault(e[1], []).append(e[0])
    best, seen = [], set()
    for st in nx:
        if st in seen: continue
        c = [st]; seen.add(st)
        while True:
            r = [x for x in nx[c[-1]] if x not in seen]
            if not r: break
            seen.add(r[0]); c.append(r[0])
        if len(c) > len(best): best = c
    a = np.array(best); assert best[0] in nx[best[-1]], "圈沒有接起來"
    return a[:, 0], a[:, 1], d[a[:, 0]] / (d[a[:, 0]] - d[a[:, 1]])
legs = isB("right_leg", "right_knee"); arms = isB("right_shoulder", "right_arm", "right_elbow", "right_hand"); sho = isB("right_shoulder", "left_shoulder"); Y = [0, 1, 0]
nkm = isB("neck", "head", "spine_3"); pel = torso | isB("left_leg", "right_leg"); at = lambda a, c, f: J[JI[a]] * (1 - f) + J[JI[c]] * f; dr = lambda a, c: J[JI[c]] - J[JI[a]]
LOOP = {"waist": (pel, [0, hh(0.55, "spine_1", "spine_2"), 0], Y, None), "hips": (pel, [0, y("hips") - 0.045, 0], Y, None), "chest": (torso | sho, [0, hh(0.24, "spine_3", "neck"), 0], Y, None), "ribs": (torso | sho, [0, hh(-0.20, "spine_3", "neck"), 0], Y, None),
        "neck": (nkm, at("neck", "head", 0.55), dr("neck", "head"), ("neck", "head")), "thigh": (legs, at("right_leg", "right_knee", 0.28), dr("right_leg", "right_knee"), ("right_leg", "right_knee")), "calf": (legs, at("right_knee", "right_foot", 0.30), dr("right_knee", "right_foot"), ("right_knee", "right_foot")),
        "ankle": (legs | ft, at("right_knee", "right_foot", 0.90), dr("right_knee", "right_foot"), ("right_knee", "right_foot")), "upperArm": (arms, at("right_arm", "right_elbow", 0.55), dr("right_arm", "right_elbow"), ("right_arm", "right_elbow")), "foreArm": (arms, at("right_elbow", "right_hand", 0.22), dr("right_elbow", "right_hand"), ("right_elbow", "right_hand")),
        "wrist": (arms, at("right_elbow", "right_hand", 0.94), dr("right_elbow", "right_hand"), ("right_elbow", "right_hand"))}
LOOP = {n: (girth(m, np.array(p), a), ax) for n, (m, p, a, ax) in LOOP.items()}
def hull(q):                                                                       # 二維凸包：皮尺拉緊的樣子
    k = np.lexsort((q[:, 1], q[:, 0])); s = q[k]
    def half(r):
        h = []
        for i in r:
            while len(h) > 1 and (s[h[-1]][0] - s[h[-2]][0]) * (s[i][1] - s[h[-2]][1]) - (s[h[-1]][1] - s[h[-2]][1]) * (s[i][0] - s[h[-2]][0]) <= 0: h.pop()
            h.append(i)
        return h[:-1]
    return k[half(range(len(s))) + half(range(len(s) - 1, -1, -1))]
def around(V, Jt, n):
    (a, c, t), ax = LOOP[n]; p = V[a] * (1 - t[:, None]) + V[c] * t[:, None]; x = np.array(Y, float) if ax is None else Jt[JI[ax[1]]] - Jt[JI[ax[0]]]; x = x / np.linalg.norm(x)
    u = np.cross(x, [0, 0, 1.0]); u /= np.linalg.norm(u); w = np.cross(x, u); q = np.stack([p @ u, p @ w], 1); q = q[hull(q)]; return np.linalg.norm(np.roll(q, -1, 0) - q, axis=1).sum()

# ── 尺寸表。kind：around 圍度、up 站直時離地高、bones 骨頭長、span 兩點距離（左右平均）。chestOut：胸部比下緣往前突出多少 ───
DIRS = {"thigh": np.array([0, -1, 0.0186]), "shin": np.array([0, -1, 0.0826])}; DIRS = {k: v / np.linalg.norm(v) for k, v in DIRS.items()}
MEAS = {"height": ("up", "crown"), "legs": ("up", "crotch"), "arms": ("bones", ["right_arm", "right_elbow", "right_hand"]), "shoulders": ("span", [("shoulder.R", "shoulder.L")], "x"), "neckLength": ("bones", ["neck", "head"]),
        "chest": ("around",), "ribs": ("around",), "waist": ("around",), "hips": ("around",), "chestOut": ("span", [("breast.R", "under.R")], "-z"), "neck": ("around",), "thigh": ("around",), "calf": ("around",), "ankle": ("around",), "upperArm": ("around",), "foreArm": ("around",), "wrist": ("around",),
        "hand": ("span", [("wrist.R", "finger.R")], ""), "palm": ("span", [("palm.a.R", "palm.b.R")], ""), "foot": ("span", [("heel.R", "toe.R")], ""), "head": ("span", [("crown", "chin")], "y")}
FACE = {"width": ([("temple.R", "temple.L")], "x"), "jaw": ([("jaw.R", "jaw.L")], "x"), "length": ([("nose.bridge", "chin")], "y"), "eyeGap": ([("eye.in.R", "eye.in.L")], "x"), "eyeWidth": ([("eye.out.R", "eye.in.R"), ("eye.in.L", "eye.out.L")], "x"),
        "eyeOpen": ([(f"lid.up{k}.{s}", f"lid.low{k}.{s}") for k in (1, 2) for s in "RL"], "y"), "noseWidth": ([("nostril.R", "nostril.L")], "x"), "noseLength": ([("nose.bridge", "nose.base")], "y"), "noseHeight": ([("nose.base", "nose.tip")], "z"),
        "mouth": ([("mouth.R", "mouth.L")], "x"), "lips": ([("lip.upper", "lip.lower")], "y"), "brow": ([("brow.R", "lid.up1.R"), ("brow.L", "lid.up1.L")], "y"), "chin": ([("nose.base", "chin")], "z"), "cheeks": ([("cheek.R", "cheek.L")], "x")}
AX = {"x": 0, "y": 1, "z": 2, "-z": 2}                                             # -z：前者比後者往前多少
def span(V, Jt, pairs, ax):
    g = lambda n: Jt[JI["right_hand"]] if n == "wrist.R" else P_(V, n)
    if not ax: return float(np.mean([np.linalg.norm(g(p) - g(q)) for p, q in pairs]))
    d = np.array([g(p)[AX[ax]] - g(q)[AX[ax]] for p, q in pairs]); return float(np.mean(np.abs(d) if ax == "x" else -d if ax == "-z" else d))
seg = lambda Jt, a, c: np.linalg.norm(Jt[JI[c]] - Jt[JI[a]])
def leg(V, Jt):                                                                    # 腿站直以後，任何高度＝原本的 y ＋ 這個數
    return seg(Jt, "right_leg", "right_knee") * -DIRS["thigh"][1] + seg(Jt, "right_knee", "right_foot") * -DIRS["shin"][1] + Jt[JI["right_foot"]][1] - P_(V, "sole")[1] - Jt[JI["right_leg"]][1]
def measure(V, Jt, n):
    k = MEAS[n]
    if k[0] == "around": return around(V, Jt, n)
    if k[0] == "up": return P_(V, k[1])[1] + leg(V, Jt)
    if k[0] == "bones": return sum(seg(Jt, a, c) for a, c in zip(k[1], k[1][1:]))
    return span(V, Jt, k[1], k[2])
fmeasure = lambda V, n: span(V, None, *FACE[n])
# 標準身體用的：關節要落在 kimodo（SOMA30）的 T 字骨架上
JM = {"_thigh": lambda V, Jt: seg(Jt, "right_leg", "right_knee"), "_shin": lambda V, Jt: seg(Jt, "right_knee", "right_foot"), "_upper": lambda V, Jt: seg(Jt, "right_arm", "right_elbow"), "_fore": lambda V, Jt: seg(Jt, "right_elbow", "right_hand"), "_hipx": lambda V, Jt: Jt[JI["right_leg"]][0], "_armx": lambda V, Jt: Jt[JI["right_arm"]][0],
      "_hipy": lambda V, Jt: Jt[JI["right_leg"]][1] + leg(V, Jt), "_army": lambda V, Jt: Jt[JI["right_arm"]][1] + leg(V, Jt), "_necky": lambda V, Jt: Jt[JI["neck"]][1] + leg(V, Jt), "_heady": lambda V, Jt: Jt[JI["head"]][1] + leg(V, Jt), "_foot": lambda V, Jt: seg(Jt, "right_foot", "right_toe_base")}
used = np.unique(np.concatenate([np.concatenate([g[0], g[1]]) for g, _ in LOOP.values()] + [v for v, _ in PT.values()])); upos = -np.ones(N, int); upos[used] = np.arange(len(used))
def shape(z, D=None, DJ=None): return T + np.tensordot(z, BV if D is None else D, 1), J + np.tensordot(z, BJ if DJ is None else DJ, 1)
def val(V, Jt, k): return JM[k](V, Jt) if k in JM else measure(V, Jt, k)
def jac(z, keys, h=0.3):
    V, Jt = shape(z); f = np.array([val(V, Jt, k) for k in keys]); M = np.zeros((len(keys), nB)); Vt = V.copy()
    for a in range(nB): Vt[used] = V[used] + h * BV[a][used]; M[:, a] = [(val(Vt, Jt + h * BJ[a], k) - g) / h for k, g in zip(keys, f)]
    return f, M
def solve(want, z0=None, it=5, w=1e6):                                             # 離 z0 最近、又符合尺寸的形狀
    keys = list(want); t = np.array([want[k] for k in keys]); z0 = np.zeros(nB) if z0 is None else z0; z = z0.copy()
    for _ in range(it): f, M = jac(z, keys); z = z0 + np.linalg.solve(np.eye(nB) + w * M.T @ M, w * M.T @ (t - f + M @ (z - z0)))
    return z, M
cm = lambda **k: {n: v / 100 for n, v in k.items()}
STD = dict(height=1.775, _thigh=0.4323, _shin=0.4230, _upper=0.2874, _fore=0.2713, _hipx=0.1004, _armx=0.1654, _hipy=0.9257, _army=1.4392, _necky=1.475, _heady=1.6083, _foot=0.1417, **cm(waist=68, hips=93, chest=86, neck=32.5, thigh=55, calf=35.5, upperArm=26.5))
zS, _ = solve(STD); VS, JS = shape(zS); print("標準身體和目標差（公釐）", {k: round(1000 * (val(VS, JS, k) - v), 1) for k, v in STD.items()})
WOMAN = cm(height=165, shoulders=34.5, chest=87, ribs=75, chestOut=2.2, waist=69, hips=94, neck=31.5, thigh=55, calf=35, upperArm=26, wrist=14.8, legs=76.5); MAN = cm(height=178, shoulders=40.5, chest=99, ribs=91, waist=82, hips=96.5, neck=38, thigh=56, calf=37.5, upperArm=31.5, wrist=17.2, legs=83)
zW, _ = solve(WOMAN); zM, _ = solve(MAN); HEAVY = {**MAN, **cm(waist=112, hips=112, chest=116, ribs=112, neck=42, thigh=66, calf=42, upperArm=37)}; zH, _ = solve(HEAVY)
for n, z in (("模板", 0 * zS), ("女", zW), ("男", zM), ("胖", zH)): V, Jt = shape(z); print(n, "係數長度", round(float(np.linalg.norm(z)), 1), {k: round(100 * measure(V, Jt, k), 1) for k in MEAS})

# ── 把幾百個係數壓成幾十個方向：每個尺寸會用到的方向、標準身體和男女底子、再加幾個最大的天然差異 ───────────
def basis(rows, M, extra, tol):                                                    # rows：一定要包含的方向；M：每個係數造成的形狀（看哪些差異最大）
    u, s, vt = np.linalg.svd(rows / np.linalg.norm(rows, axis=1, keepdims=True), full_matrices=False); q = vt[s > tol * s[0]]; G = M.reshape(len(M), -1); G = G @ G.T; P = np.eye(len(M)) - q.T @ q
    e, v = np.linalg.eigh(P @ G @ P); k = np.argsort(-e)[:extra]; q = np.concatenate([q, v[:, k].T]); return np.linalg.qr(q.T)[0].T
allk = list(MEAS); rows = np.concatenate([jac(z, allk)[1] for z in (0 * zS, zW, zM, zH)] + [jac(zS, list(STD))[1], zS[None], zW[None], zM[None]]); sub = np.where(ext)[0][::7]
QB = basis(rows, BV[:, sub], 8, 3e-2); DB, DBJ = sym(np.tensordot(QB, BV, 1)), jsym(np.tensordot(QB, BJ, 1)); cS, cW, cM = QB @ zS, QB @ zW, QB @ zM
Fjac = lambda V: np.array([[(fmeasure(V + 0.3 * d, k) - fmeasure(V, k)) / 0.3 for d in FV] for k in FACE]); V0 = T
def fsolve(want, V, w=1e6): keys = list(want); M = np.array([[(fmeasure(V + d, k) - fmeasure(V, k)) for d in FV] for k in keys]); r = np.array([want[k] - fmeasure(V, k) for k in keys]); return np.linalg.solve(np.eye(nF) + w * M.T @ M, w * M.T @ r)
fW = fsolve(cm(width=13.7, jaw=9.7, lips=1.85, noseWidth=3.15, eyeOpen=1.04, length=11.2, noseLength=4.9), shape(zW)[0]); fM = fsolve(cm(width=15.0, jaw=12.3, lips=1.3, noseWidth=3.8, noseLength=5.75, length=12.1, eyeOpen=0.84, brow=1.55), shape(zM)[0]); fS = fsolve(cm(width=14.2, jaw=10.8, lips=1.6, length=11.6), VS)
vis = head[on("hockey_mask")[head]]; QF = basis(np.concatenate([Fjac(V0), fW[None], fM[None], fS[None]]), FV[:, vis], 18, 1e-2); DF, DFJ = sym(np.tensordot(QF, FV, 1)), jsym(np.tensordot(QF, FJ, 1)); gS, gW, gM = QF @ fS, QF @ fW, QF @ fM
anti = 0.5 * (FVfull - FVfull[:, mir] * FX); G = anti[:, vis].reshape(nF, -1); e, v = np.linalg.eigh(G @ G.T); DA = np.concatenate([(0.5 * (T0 - T0[mir] * FX) * on("head")[:, None])[None], np.tensordot(v[:, np.argsort(-e)[:5]].T, anti, 1)])
print("方向數：身體", len(QB), "臉", len(QF), "左右不對稱", len(DA))

# ── 關節：前 30 個照 kimodo 的 SOMA30，再來每手 15 節手指。軀幹的轉軸高度照 SOMA30，跟著底模的關節內插 ──────────
SOMA = ["Hips", "Spine1", "Spine2", "Chest", "Neck1", "Neck2", "Head", "Jaw", "EyeL", "EyeR", "ShoulderL", "ArmL", "ForeArmL", "HandL", "ThumbEndL", "MiddleEndL", "ShoulderR", "ArmR", "ForeArmR", "HandR", "ThumbEndR", "MiddleEndR", "LegL", "ShinL", "FootL", "ToeL", "LegR", "ShinR", "FootR", "ToeR"]
TRUNK = {"Hips": (1.0100, 0.0000), "Spine1": (1.0600, 0.0005), "Spine2": (1.1313, 0.0008), "Chest": (1.2068, 0.0090), "Neck1": (1.4699, 0.0145), "Neck2": (1.5470, -0.0085), "Head": (1.6083, -0.0280), "Jaw": (1.6130, -0.0480)}      # 標準身體、腳底為 0 的（高, 前後）
FING = [f"{f}{k}" for f in ("thumb", "index", "middle", "ring", "pinky") for k in (1, 2, 3)]; BONES = SOMA + [f"{f}{s}" for s in "LR" for f in FING]
side = {"L": "left", "R": "right"}; GMAP = {}
for s, w in side.items():
    GMAP |= {f"Eye{s}": f"{w}_eye", f"Shoulder{s}": f"{w}_shoulder", f"Arm{s}": f"{w}_arm", f"ForeArm{s}": f"{w}_elbow", f"Hand{s}": f"{w}_hand", f"ThumbEnd{s}": f"{w}_hand_thumb_4", f"MiddleEnd{s}": f"{w}_hand_middle_4", f"Leg{s}": f"{w}_leg", f"Shin{s}": f"{w}_knee", f"Foot{s}": f"{w}_foot", f"Toe{s}": f"{w}_toe_base"}
    GMAP |= {f"{f}{k}{s}": f"{w}_hand_{f}_{k}" for f in ("thumb", "index", "middle", "ring", "pinky") for k in (1, 2, 3)}
C = np.zeros((len(BONES), 64)); off = np.zeros((len(BONES), 3)); ch = ["hips", "spine_1", "spine_2", "spine_3", "neck", "head"]; lgS = leg(VS, JS); hy = np.array([JS[JI[n]][1] + lgS for n in ch])
for k, n in enumerate(BONES):
    if n in GMAP: C[k, JI[GMAP[n]]] = 1; continue
    h, z = TRUNK[n]; i = int(np.clip(np.searchsorted(hy, h) - 1, 0, 4)); u = np.clip((h - hy[i]) / (hy[i + 1] - hy[i]), 0, 1); C[k, JI[ch[i]]] = 1 - u; C[k, JI[ch[i + 1]]] = u; off[k] = np.array([0, h - lgS, z]) - C[k] @ JS
PJ, PJB, PJF = C @ J + off, np.einsum("kj,djx->dkx", C, DBJ), np.einsum("kj,djx->dkx", C, DFJ)

# ── 權重：88 根（64 個關節＋24 根扭轉）換成我們的 84 根；脖子分給 Neck1、Neck2。每點留最大的 4 個 ──────────────
RN = [str(x) for x in b["deformation_rig/joint_names"]]; RW = b["deformation_rig/skinning_weights"].astype(np.float64); TW = [f"{n}{s}" for s in "LR" for n in ("Arm", "ForeArm")] + [f"{n}{s}" for s in "LR" for n in ("Leg", "Shin")]
back = {v: k for k, v in GMAP.items()} | {"hips": "Hips", "spine_1": "Spine1", "spine_2": "Spine2", "spine_3": "Chest", "head": "Head"}; W = np.zeros((84, N)); nb = lambda n: BONES.index(n)
for k, n in enumerate(RN):
    if k < 64:
        if n == "neck": u = np.clip((T[:, 1] + lgS - 1.49) / 0.075, 0, 1); u = u * u * (3 - 2 * u); W[4] += RW[k] * (1 - u); W[5] += RW[k] * u
        elif RW[k].max() > 0: W[nb(back[n])] += RW[k]
    else: j, i = n.rsplit("_twist_", 1); W[60 + 3 * TW.index(back[j]) + int(i) - 1] += RW[k]
W = 0.5 * (W + W[[*[nb(n[:-1] + {"L": "R", "R": "L"}[n[-1]]) if n[-1] in "LR" else nb(n) for n in BONES], *[60 + 3 * TW.index(TW[k // 3][:-1] + {"L": "R", "R": "L"}[TW[k // 3][-1]]) + k % 3 for k in range(24)]]][:, mir])
idx = np.argsort(-W, 0)[:4].T; w4 = np.take_along_axis(W.T, idx, 1); print("每點留 4 根骨頭，丟掉的權重最大", round(float((1 - w4.sum(1)).max()), 4)); w4 /= w4.sum(1, keepdims=True); wq = np.round(w4 * 65535).astype(int); wq[:, 0] += 65535 - wq.sum(1)

# ── 表情：左右成對的只存左邊 ────────────────────────────────────────────────
EN = [str(x) for x in o["expression_names"]]; EB = HS * (o["expression_basis"].astype(np.float64)[:, PM] @ HR.T) * ROT; EX = []
def full(D): r = np.zeros((N, 3)); r[head] = D; return r
other = lambda n: {"_l": n[:-2] + "_r", "lb": n[:-2] + "rb", "lt": n[:-2] + "rt"}.get(n[-2:]) if n[-2:] in ("_l", "lb", "lt") else (n[:-4] + "right" if n.endswith("left") else None)
turn = lambda n: n and (n.replace("look_left", "look_right") if "look_left" in n else n.replace("look_right", "look_left"))      # 照鏡子的時候「左眼往左看」變成「右眼往右看」
for n in EN:
    if n[-2:] in ("_r", "rb", "rt") or n.endswith("right"): continue
    D = full(EB[EN.index(n)]); r = turn(other(n)); D = 0.5 * (D + full(EB[EN.index(r)])[mir] * FX) if r else sym(D); i = np.where(np.abs(D).max(1) > 2e-5)[0]; EX.append((n, r, i, D[i]))
print("表情", len(EN), "個，存", len(EX), "組；頂點數合計", sum(len(e[2]) for e in EX))
# GNM 的平均臉是掃描時瞇著眼的：從正面看，上眼皮只在瞳孔上方 2.1–2.5 公釐，睜開眼的人是 4 左右。平均臉先把上眼皮抬起來，尺寸表和表情都從這裡開始算
_, _, i, D = next(e for e in EX if e[0] == "upper_lid_raiser_l"); D0 = np.zeros((N, 3)); D0[i] = D; T = T + 0.45 * (D0 + D0[mir] * FX)

# ── 線：眼皮的邊（眼頭 → 眼尾）、嘴唇的內外框 ─────────────────────────────────────
def border(a, c):
    ins = a[QUADS].all(1); out = c[QUADS].any(1) & ~ins; E = {tuple(sorted((int(f[k]), int(f[(k + 1) % 4])))) for f in QUADS[ins] for k in range(4)}; nx = {}
    for f in QUADS[out]:
        for k in range(4):
            t = tuple(sorted((int(f[k]), int(f[(k + 1) % 4]))))
            if t in E: nx.setdefault(t[0], set()).add(t[1]); nx.setdefault(t[1], set()).add(t[0])
    L, seen = [], set()
    for s in nx:
        if s in seen: continue
        c = [s]; seen.add(s)
        while True:
            r = [x for x in sorted(nx[c[-1]]) if x not in seen]
            if not r: break
            seen.add(r[0]); c.append(r[0])
        L.append(c)
    return L
def split(L, a, c):                                                                # 一圈 → 上、下兩條（都從 a 走到 c）
    i = L.index(a); L = L[i:] + L[:i]; k = L.index(c); u, d = L[: k + 1], [L[0]] + L[:k - 1:-1]; return (u, d) if T[u, 1].mean() > T[d, 1].mean() else (d, u)
LINE = {}
for L in border(ext, on("eye_sockets")):
    if T[L, 0].mean() < 0: continue
    a, c = min(L, key=lambda v: T[v, 0]), max(L, key=lambda v: T[v, 0]); LINE["lidUp.R"], LINE["lidLow.R"] = split(L, a, c)
for n in ("lidUp", "lidLow"): LINE[n + ".L"] = [int(mir[v]) for v in LINE[n + ".R"]]
nb = {}                                                                            # 睫毛長在眼皮的外緣，不是貼著眼球的內緣：從內緣往外走幾圈，上眼皮第 5 圈、下眼皮第 3 圈剛好是轉角
for f in QUADS[ext[QUADS].all(1)]:
    for k in range(4): nb.setdefault(int(f[k]), set()).add(int(f[(k + 1) % 4])); nb.setdefault(int(f[(k + 1) % 4]), set()).add(int(f[k]))
ring = {v: 0 for n in ("lidUp.R", "lidLow.R") for v in LINE[n]}; edge = list(ring)
for d in range(1, 6):
    edge = sorted({w for v in edge for w in nb[v] if w not in ring}); ring.update((w, d) for w in edge)
def outward(v, k):
    for d in range(1, k + 1): v = min((w for w in nb[v] if ring.get(w) == d), key=lambda w: np.linalg.norm(T[w] - T[v]))
    return v
LINE["lashUp.R"] = [outward(v, 5) for v in LINE["lidUp.R"]]; LINE["lashLow.R"] = [outward(v, 3) for v in LINE["lidLow.R"]]
for n in ("lashUp", "lashLow"): LINE[n + ".L"] = [int(mir[v]) for v in LINE[n + ".R"]]
lip = on("upper_lip") | on("lower_lip"); Lo = sorted(border(lip, ~lip & skin), key=lambda L: -np.ptp(T[L, 1]))
for n, L in (("lipOut", Lo[0]), ("lipIn", Lo[1])): LINE[n + "Up"], LINE[n + "Low"] = split(L, min(L, key=lambda v: T[v, 0]), max(L, key=lambda v: T[v, 0]))
print("線", {k: len(v) for k, v in LINE.items()})

# ── 把手：每一塊（眼睛、鼻子…）放大或移動時，旁邊怎麼順過去。解一次雙調和，存成四個場：平移、以及 x、y、z 三軸的縮放 ──────
hs = head[skin[head]]; p2 = -np.ones(N, int); p2[hs] = np.arange(len(hs)); Vh = VS + np.tensordot(gS, DF, 1); f = TRI[(p2[TRI] >= 0).all(1)]; t = p2[f]; n = len(hs); X = Vh[hs]; I, K, WW = [], [], []
for a in range(3):
    i, j, k = t[:, a], t[:, (a + 1) % 3], t[:, (a + 2) % 3]; e1, e2 = X[i] - X[k], X[j] - X[k]; c = np.clip((e1 * e2).sum(1) / np.maximum(np.linalg.norm(np.cross(e1, e2), axis=1), 1e-12), 0.02, 20) * 0.5; I += [i, j]; K += [j, i]; WW += [c, c]
Aw = sp.coo_matrix((np.concatenate(WW), (np.concatenate(I), np.concatenate(K))), shape=(n, n)).tocsr(); L = sp.diags(np.asarray(Aw.sum(1)).ravel()) - Aw; ar = np.zeros(n); fa = np.linalg.norm(np.cross(X[t[:, 1]] - X[t[:, 0]], X[t[:, 2]] - X[t[:, 0]]), axis=1) / 6
for a in range(3): np.add.at(ar, t[:, a], fa)
BI = (L @ sp.diags(1 / np.maximum(ar, 1e-9)) @ L).tocsr(); L_ = lambda n: P_(Vh, n); ball = lambda c, r: np.where(np.linalg.norm(X - c, axis=1) < r)[0]; earm = on("ears")[hs]; eyc = {s: Vh[on(w + "_eye")].mean(0) for s, w in side.items()}
hard, soft, CEN = {}, {}, {}
for s, g in (("R", 1.0), ("L", -1.0)):
    hard["eye." + s] = ball(eyc[s] - [0, 0, 0.004], 0.0195); CEN["eye." + s] = eyc[s]; hard["jaw." + s] = ball(L_("jaw." + s), 0.008); CEN["jaw." + s] = np.array([0, L_("jaw." + s)[1], L_("jaw." + s)[2]])
    soft["brow." + s] = ball(L_("brow." + s), 0.007); CEN["brow." + s] = L_("brow." + s); q = L_("cheek." + s) + [-g * 0.018, 0, -0.045]; q = X[np.argmin(((X - q) ** 2).sum(1))]; soft["cheek." + s] = ball(q, 0.009); CEN["cheek." + s] = q
    e = np.where(earm & (X[:, 0] * g > 0))[0]; soft["ear." + s] = e; CEN["ear." + s] = np.array([X[e, 0].min() if g > 0 else X[e, 0].max(), X[e, 1].min() * 0.7 + X[e, 1].max() * 0.3, X[e, 2].min()])
c = (L_("nose.tip") + L_("nose.base")) / 2; hard["nose"] = ball(c, 0.0125); CEN["nose"] = L_("nose.base"); c = (L_("lip.upper") + L_("lip.lower")) / 2; CEN["mouth"] = c; hard["mouth"] = np.where((np.abs(X[:, 0]) < 0.030) & (np.abs(X[:, 1] - c[1]) < 0.013) & (X[:, 2] < c[2] + 0.045))[0]
hard["chin"] = ball(L_("chin") + [0, 0.004, 0], 0.008); CEN["chin"] = L_("chin"); hard["skull"] = np.where(~earm & (X[:, 1] > L_("nose.bridge")[1] + 0.050))[0]; CEN["skull"] = np.array([0, L_("nose.bridge")[1], eyc["R"][2] + 0.09]); fixed = np.where(X[:, 1] < L_("chin")[1] - 0.045)[0]
def fields(regs, want):
    con = np.zeros(n, bool); con[fixed] = True
    for i in regs.values(): con[i] = True
    fr, cn = np.where(~con)[0], np.where(con)[0]; lu = sl.splu(BI[fr][:, fr].tocsc()); K2 = BI[fr][:, cn]; R = {}
    for r in want:
        B = np.zeros((n, 4)); i = regs[r]; B[i, 0] = 1; B[i, 1:] = X[i] - CEN[r]; B[fr] = lu.solve(-(K2 @ B[cn])); R[r] = B
    return R
keep = [r for r in {**hard, **soft} if not r.endswith(".L")]; FLD = fields(hard, [r for r in keep if r in hard]) | fields({**hard, **soft}, [r for r in keep if r in soft]); HF = np.zeros((len(keep), 4, len(head)))
for a, r in enumerate(keep):
    HF[a][:, hpos[hs]] = FLD[r].T; i = on("right_eye") if r == "eye.R" else (on("teeth") | on("gums") | on("tongue") | on("upper_teeth_and_gums") | on("lower_teeth_and_gums")) if r == "mouth" else np.zeros(N, bool); i = i[head]; HF[a][0, i] = 1; HF[a][1:, i] = (Vh[head][i] - CEN[r]).T
print("把手", keep)

# ── 每個頂點是什麼東西、上色用的範圍 ─────────────────────────────────────────
MATN = ["skin", "socket", "sock", "teeth", "gums", "tongue", "eyeWhite", "iris", "pupil", "cornea"]; mat = np.zeros(N, np.uint8)
for n_, g in (("socket", "eye_sockets"), ("sock", "mouth_sock"), ("gums", "gums"), ("teeth", "teeth"), ("tongue", "tongue"), ("eyeWhite", "scleras"), ("iris", "irises"), ("pupil", "pupils"), ("cornea", "eye_exteriors")): mat[on(g)] = MATN.index(n_)
MASK = {"lipUp": "upper_lip", "lipLow": "lower_lip", "lipUpArea": "upper_lip_region", "lipLowArea": "lower_lip_region", "ears": "ears", "nose": "nose_region", "orbit.R": "right_orbital_region", "orbit.L": "left_orbital_region", "face": "hockey_mask", "handR": "right_hand", "handL": "left_hand"}
MK = np.stack([np.clip(0.5 * (grp(g) + grp(g.replace("left", "@").replace("right", "left").replace("@", "right"))[mir]), 0, 1) for g in MASK.values()])
# 手指彎曲的軸（靜止時的方向）：繞著它轉正的角度＝往掌心彎
OR = b["bone_aligned_template_joint_orientations"].astype(np.float64); hand = {}
for s, w in side.items():
    wr, m1, i1, p1 = (J[JI[f"{w}_hand{x}"]] for x in ("", "_middle_1", "_index_1", "_pinky_1")); nrm = np.cross(i1 - wr, p1 - wr); nrm /= np.linalg.norm(nrm); c = np.where(on(w + "_hand") & ext)[0]; palm = nrm if nrm[1] < 0 else -nrm; hand[s] = palm      # 模板的手掌朝下
FLEX = np.zeros((60, 3))
for k, n_ in enumerate(BONES[30:], 30):
    s = n_[-1]; g = JI[GMAP[n_]]; nx = J[JI[JN[g][:-1] + str(int(JN[g][-1]) + 1)]] - J[g]; nx /= np.linalg.norm(nx); a = np.cross(nx, hand[s]); FLEX[k] = a / np.linalg.norm(a)
print("右手掌心方向", hand["R"].round(3), "食指第一節的彎曲軸", FLEX[BONES.index("index1R")].round(3), "底模自己的軸", (OR[JI["right_hand_index_1"]] * ROT[:, None]).round(2).tolist())

# ── 寫檔 ─────────────────────────────────────────────────────────────
half = np.where(np.arange(N) <= mir)[0]; hhalf = half[on("head")[half]]; blob, arr = bytearray(), {}
def put(name, a):
    a = np.ascontiguousarray(a); ty = {"float32": "f32", "int16": "i16", "int8": "i8", "uint16": "u16", "uint8": "u8", "uint32": "u32"}[a.dtype.name]
    while len(blob) % 16: blob.append(0)
    arr[name] = {"at": len(blob), "type": ty, "shape": list(a.shape)}; blob.extend(a.tobytes())
def quant(name, D, ty):                                                            # 每一列（每個方向）各有自己的比例
    m = {"i16": 32767, "i8": 127}[ty]; s = np.abs(D).reshape(len(D), -1).max(1) / m; s = np.maximum(s, 1e-12); put(name, np.round(D / s.reshape(-1, *[1] * (D.ndim - 1))).astype(np.int16 if ty == "i16" else np.int8)); put(name + ".s", s.astype(np.float32))
F32 = np.float32
put("mirror", mir.astype(np.uint16)); put("half", half.astype(np.uint16)); put("headHalf", hhalf.astype(np.uint16)); put("head", head.astype(np.uint16)); put("quads", QUADS.astype(np.uint16)); put("mean", T.astype(F32)); put("joint", PJ.astype(F32))
quant("body", DB[:, half], "i16"); put("bodyJoint", PJB.astype(F32)); quant("face", DF[:, hhalf], "i16"); put("faceJoint", PJF.astype(F32)); quant("asym", DA[:, hhalf], "i8")
for n_, c in (("std", (cS, gS)), ("woman", (cW, gW)), ("man", (cM, gM))): put(n_, np.concatenate(c).astype(F32))
put("skinJ", idx.astype(np.uint8)); put("skinW", wq.astype(np.uint16)); put("mat", mat); put("mask", np.round(MK[:, head] * 255).astype(np.uint8)); put("flex", FLEX.astype(F32))
exo = np.cumsum([0] + [len(e[2]) for e in EX]); put("exOff", exo.astype(np.uint32)); put("exV", np.concatenate([e[2] for e in EX]).astype(np.uint16)); sx = np.array([np.abs(e[3]).max() / 32767 for e in EX]); put("exS", sx.astype(F32)); put("exD", np.concatenate([np.round(e[3] / s) for e, s in zip(EX, sx)]).astype(np.int16))
put("ptV", np.stack([v for v, _ in PT.values()]).astype(np.uint16)); put("ptW", np.stack([w for _, w in PT.values()]).astype(F32)); lo = np.cumsum([0] + [len(g[0]) for g, _ in LOOP.values()]); put("loopV", np.concatenate([np.stack([g[0], g[1]], 1) for g, _ in LOOP.values()]).astype(np.uint16)); put("loopT", np.concatenate([g[2] for g, _ in LOOP.values()]).astype(F32))
li = np.cumsum([0] + [len(v) for v in LINE.values()]); put("lineV", np.concatenate(list(LINE.values())).astype(np.uint16)); quant("handle", HF.reshape(-1, len(head)), "i16")
gb = {v: k for k, v in GMAP.items()} | {"neck": "Neck1", "head": "Head"}
meas = [{"name": k, "kind": v[0], **({"point": v[1]} if v[0] == "up" else {"bones": [gb[x] for x in v[1]]} if v[0] == "bones" else {"loop": [int(lo[list(LOOP).index(k)]), int(lo[list(LOOP).index(k) + 1])], "axis": [gb[x] for x in LOOP[k][1]] if LOOP[k][1] else []} if v[0] == "around" else {"pairs": v[1], "axis": v[2]})} for k, v in MEAS.items()]
hdr = {"about": "img2movie 的人物底模。由 GNM v4 整理而來（Copyright Google LLC，Apache License 2.0），經過修改：座標、左右對稱、係數壓縮、骨架換成 SOMA30；出處和修改說明見 NOTICE.md。產生的程式：tools/human/make_base.py",
       "bones": BONES, "twist": TW, "points": list(PT), "measures": meas, "face": [{"name": k, "pairs": v[0], "axis": v[1]} for k, v in FACE.items()], "expressions": [{"name": e[0], **({"mirror": e[1]} if e[1] else {})} for e in EX], "lines": {k: [int(li[i]), int(li[i + 1])] for i, k in enumerate(LINE)}, "materials": MATN, "masks": list(MASK), "handles": [{"name": r, "center": [round(float(x), 5) for x in CEN[r]]} for r in keep], "arrays": arr}
h = json.dumps(hdr, ensure_ascii=False, separators=(",", ":")).encode(); h += b" " * (-len(h) % 16); os.makedirs(os.path.dirname(A.out) or ".", exist_ok=True)
body = h + bytes(blob); open(A.out, "wb").write(struct.pack("<4sIII", b"I2MB", 2, len(h), zlib.crc32(body)) + body); print("→", A.out, round((16 + len(h) + len(blob)) / 1e6, 2), "MB", {k: round(np.prod(v["shape"]) * int(v["type"][1:]) / 8e6, 2) for k, v in arr.items() if np.prod(v["shape"]) * int(v["type"][1:]) / 8e6 > 0.05})
if A.dump: np.savez(A.dump, T=T, J=J, BV=BV.astype(F32), BJ=BJ, FV=FV.astype(F32), FJ=FJ, QB=QB, QF=QF, zS=zS, zW=zW, zM=zM, zH=zH, fS=fS, fW=fW, fM=fM, W=W, W64=W64, PJ=PJ, X=Vh, HF=HF, head=head, quads=QUADS, **{"ex_" + e[0]: full(np.zeros((len(head), 3))) for e in EX[:0]})
