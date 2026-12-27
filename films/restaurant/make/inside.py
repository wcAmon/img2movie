# 餐廳裡面：隔著窗看得到的（桌椅、吊燈、牆上的畫）照圖做；櫃台、後牆、天花板是猜的。門會打開，人也走得進來
note("餐廳裡面")
IX0, IX1, IZ0, IZ1, IH = XL+.2, XR-.2, BZ, T, 2.92
inner = [box(IX0, 0, IZ0, IX1, IH+.05, IZ0+.03, round=0), box(IX0, 0, IZ0, IX0+.03, IH+.05, IZ1, round=0), box(IX1-.03, 0, IZ0, IX1, IH+.05, IZ1, round=0)]
for i in (0, 2, 4, 6): inner.append(box(max(xs[i], IX0), 0, IZ1-.03, min(xs[i+1], IX1), IH+.05, IZ1-.001, round=0))
inner += [box(DX0, DH, IZ1-.03, DX1, IH+.05, IZ1-.001, round=0)] + [q for a, b in hole for q in (box(a, WY1-.05, IZ1-.03, b, IH+.05, IZ1-.001, round=0), box(a, 0, IZ1-.03, b, WY0+.08, IZ1-.001, round=0))]
shape("室內的牆", "內牆", inner); put("室內的牆", id="室內的牆")
shape("室內地板", "地板", [box(IX0, -.08, IZ0, IX1, .004, IZ1+.02, round=0)]); put("室內地板", id="室內地板", floor=True)
shape("室內天花板", "天花板", [box(IX0, IH, IZ0, IX1, IH+.06, IZ1, round=0)] + [box(x-.08, IH-.14, IZ0, x+.08, IH+.01, IZ1, material="深木", round=.01) for x in (-3.1, -1.5, .1, 1.7, 3.3)]); put("室內天花板")
trim = [box(IX0+.03, 0, IZ0+.03, IX1-.03, .92, IZ0+.05, round=0), box(IX0+.03, .92, IZ0+.02, IX1-.03, .985, IZ0+.085, round=.01)]
trim += [box(s0, 0, IZ0+.03, s1, .92, IZ1-.03, round=0) for s0, s1 in ((IX0+.03, IX0+.05), (IX1-.05, IX1-.03))] + [box(s0, .92, IZ0+.03, s1, .985, IZ1-.03, round=.01) for s0, s1 in ((IX0+.02, IX0+.085), (IX1-.085, IX1-.02))]
trim += [box(-4.2+.42*i-.012, .02, IZ0+.05, -4.2+.42*i+.012, .92, IZ0+.058, round=0) for i in range(21)]
shape("室內牆裙", "深木", trim); put("室內牆裙")
# 桌、椅、桌上的東西
shape("餐桌", "淺木", [part("box", [.86, .045, .72], [0, .735, 0], round=.012), part("box", [.74, .07, .03], [0, .68, .30], mirror="z", round=.004), part("box", [.03, .07, .60], [.36, .68, 0], mirror="x", round=.004), part("box", [.058, .715, .058], [.38, .357, .31], mirror="xz", round=.008)])
shape("餐椅", "門木", [part("box", [.42, .035, .41], [0, .425, 0], round=.01), part("box", [.036, .42, .036], [.185, .21, -.175], mirror="x", round=.006), part("box", [.036, .93, .036], [.185, .465, .185], mirror="x", round=.006), part("box", [.36, .26, .022], [0, .745, .185], round=.01), part("box", [.36, .04, .024], [0, .905, .185], round=.008), part("box", [.34, .025, .022], [0, .20, .18], round=.004), part("box", [.022, .025, .34], [.185, .22, 0], mirror="x", round=.004), part("box", [.38, .045, .37], [0, .462, -.005], round=.02, material="紅墊")])
shape("桌上的東西", "白瓷", [box(-.02, .757, .10, .10, .87, .16, material="紙", round=.004), box(-.035, .757, .09, .115, .775, .17, material="鐵黑", round=.004), part("extrude", [[-.15, -.10], [.15, -.10], [.15, .10], [-.15, .10]], [.0, .7625, -.17], turn=[-90, 4, 0], depth=.004, material="紙"), part("lathe", [[0, 0], [.020, 0], [.023, .045], [.017, .062], [.017, .07], [0, .072]], [.17, .757, .13], sides=16), part("lathe", [[0, 0], [.020, 0], [.023, .045], [.017, .062], [.017, .07], [0, .072]], [.22, .757, .12], sides=16, material="深木"), part("lathe", [[0, 0], [.026, 0], [.034, .035], [.030, .085], [.016, .11], [.020, .125], [.014, .125], [.012, .1], [0, .1]], [-.18, .757, .14], sides=20), part("capsule", [[-.18, .85, .14], [-.17, .98, .13]], r=.0025, material="綠漆", sides=6), part("ball", .022, [-.168, .985, .13], material="紅墊", sides=12)])
TABLES = [(-2.92, -1.12, 0), (2.92, -1.12, 0), (-2.55, -3.05, 0), (2.62, -3.05, 0)]
for i, (x, z, t) in enumerate(TABLES):
    put("餐桌", (x, .004, z), id=f"餐桌{i+1}"); put("桌上的東西", (x, .004, z), turn=180 if i > 1 else 0)
    for s in (1, -1): put("餐椅", (x+s*.64, .004, z+.02*s), turn=90*s+(6 if s > 0 else -4)) if i < 2 else put("餐椅", (x+.03*s, .004, z+s*.58), turn=0 if s > 0 else 180)
# 吊燈
shape("吊燈", "鐵黑", [part("cylinder", [.005, IH-2.02], [0, (IH-2.02)/2+.17, 0], sides=8), part("lathe", [[.022, .19], [.030, .17], [.045, .15], [.20, .025], [.205, .010], [.198, .010], [.04, .135], [0, .14]], sides=36), part("cylinder", [.055, .015], [0, IH-2.02+.165, 0], sides=20), part("lathe", [[0, .115], [.022, .10], [.040, .055], [.034, .02], [0, .002]], material="吊燈泡", smooth=True, sides=16)])
PEND = [(-2.80, 1.86, -1.05), (2.85, 1.86, -1.05), (0.1, 2.02, -2.6)]
for i, (x, y, z) in enumerate(PEND): put("吊燈", (x, y, z), id=f"吊燈{i+1}")
# 櫃台、酒架、牆上的畫（猜的）
shape("櫃台", "門木", [box(-1.15, 0, -4.35, 1.35, 1.02, -3.95, round=.01), box(-1.22, 1.02, -4.42, 1.42, 1.07, -3.88, material="淺木", round=.012), *[box(-1.10+.41*i, .12, -3.955, -.74+.41*i, .92, -3.935, material="深木", round=.006) for i in range(6)]]); put("櫃台", id="櫃台")
q_ = random.Random(3); btl = []
for j, y in enumerate((1.42, 1.80, 2.18)):
    btl.append(box(-1.2, y-.03, BZ+.03, 1.4, y, BZ+.30, material="淺木", round=.004))
    for i in range(15):
        x = -1.08+.165*i+q_.uniform(-.02, .02); h = q_.uniform(.16, .27)
        if q_.random() < .55: btl.append(part("lathe", [[0, 0], [.034, 0], [.036, h*.6], [.014, h*.78], [.014, h], [0, h]], [x, y, BZ+.16], sides=14, material=("綠漆", "紅墊", "深木")[q_.randrange(3)]))
        else: btl.append(part("lathe", [[0, 0], [.032, .003], [.055, .05], [.062, .075], [.056, .075], [0, .02]], [x, y, BZ+.16], sides=18, material="白瓷"))
btl += [box(-1.24, 1.35, BZ+.02, -1.19, 2.6, BZ+.32), box(1.39, 1.35, BZ+.02, 1.44, 2.6, BZ+.32), box(-1.26, 2.56, BZ+.02, 1.46, 2.62, BZ+.34)]
shape("酒架", "深木", btl); put("酒架", id="酒架")
MAT["畫綠"] = {"from": "paint", "color": "#6f8f6a"}; MAT["畫橘"] = {"from": "paint", "color": "#d58a46"}
def art(name, w, h, sky, hill, sun): shape(name, "深木", [box(-w/2, -h/2, 0, -w/2+.035, h/2, .03, round=.006), box(w/2-.035, -h/2, 0, w/2, h/2, .03, round=.006), box(-w/2, h/2-.035, 0, w/2, h/2, .03, round=.006), box(-w/2, -h/2, 0, w/2, -h/2+.035, .03, round=.006), box(-w/2+.02, -h/2+.02, 0, w/2-.02, h/2-.02, .010, material=sky, round=0), part("extrude", [[-w/2+.035, -h/2+.035], [w/2-.035, -h/2+.035], [w/2-.035, -h*.05], [w*.2, h*.08], [0, -h*.06], [-w*.22, h*.04], [-w/2+.035, -h*.1]], [0, 0, .0115], depth=.005, material=hill), part("cylinder", [h*.10, .004], [w*.18, h*.20, .0125], turn=[90, 0, 0], material=sun, sides=24)])
art("畫一", .46, .56, "畫綠", "綠漆", "畫橘"); art("畫二", .60, .44, "紙", "畫綠", "紅墊")
put("畫一", (2.62, 1.78, BZ+.032)); put("畫二", (-2.75, 1.75, BZ+.032)); put("畫二", (IX1-.032, 1.72, -2.1), turn=-90); put("畫一", (IX0+.032, 1.72, -2.1), turn=90)
