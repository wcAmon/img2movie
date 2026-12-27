# 誰、什麼時候、站在哪裡、面向哪裡（motion.py 會執行這個檔；people.py 也讀這裡的時間）
T_DOOR = 7.9                                             # 影片第幾秒開始推門
GIRL, MOM, PA, DAD = (.59, .80), (1.00, 1.14), (-.05, 2.05), (-.60, .44)
def record(name, r): PLACE[name] = r[0]; TRACK[name] = r[1:]
TRACK = {}
# 妹妹：跑進來、煞住、靠到黑板前面彎腰看；7.4 秒轉身看門，跟在爺爺後面進去
S = LEGS["girl"]; stop = (.40, 1.12); w = place("walk", 5.67, 8, -60, 8, stop, S); s0 = w(5.67)[0] * S; r = place("run", 3.0, 4.6, -60, 4.6, (s0[0], s0[2]), S)
def girl_in(t):
    if t < 1.3: return r(3.3 + t)
    A, B = r(3.3 + t), w(min(8, 5.67 + t - 1.3)); k = ramp(t, 1.3, 1.65); return (A[0] * (1 - k) + B[0] * k, mix(A[1], B[1], k)) if k < 1 else B
a = Act("girl", girl_in, fr(2.85)); a.go(fr(2.9), *GIRL, -22, first="R", dur=12); a.go(fr(5.95), .57, .84, -64, first="R", dur=11); a.go(fr(7.3), .56, .88, -12, first="L", dur=11); a.go(fr(8.4), .56, .90, 34, first="L", dur=12)
a.out(fr(10.7), "walk", 0, 37, .56, .90, speed=.92, dur=13)
def upper(n, q):
    k = ramp(n, 103, 124) * (1 - ramp(n, 174, 194)); j = .5 + .5 * np.sin(n / 9.0)
    for b, x in (("Spine1", 7), ("Spine2", 5), ("Chest", 8)): bend(q, b, -x * k, 0, 0)
    bend(q, "Neck1", 9 * k, 0, 0); bend(q, "Chest", 0, 0, 1.6 * (j - .5) * k)
a.extra = upper; record("girl", a.save("跑進來、停在黑板前面彎腰看，再跟著進門"))
# 媽媽：跟在妹妹後面走過來，彎一點腰、手搭在妹妹肩上看黑板；再轉身看門，最後往門走
a = Act("mom", simple("walk", 2.5, -40, MOM, LEGS["mom"]), fr(4.9)); a.go(fr(4.95), *MOM, 22, first="L", dur=14); a.go(fr(7.6), .98, 1.16, 52, first="L", dur=14); a.out(fr(11.6), "stroll", 0, 48, .98, 1.16)
def upper(n, q):
    k = ramp(n, 158, 180) * (1 - ramp(n, 210, 234))
    for b, x in (("Spine1", 4), ("Spine2", 3), ("Chest", 4)): bend(q, b, -x * k, 0, 0)
a.extra = upper; record("mom", a.save("走到黑板前面，陪妹妹看菜單，再往門走"))
# 爺爺：慢慢走過來停下，看妹妹點菜；門開了，轉身走進去
S = LEGS["grandpa"]; a = Act("grandpa", simple("stroll", 3.0, -52, PA, S, .88), fr(5.0)); a.go(fr(5.1), *PA, -28, first="L", dur=16); a.out(fr(8.75), "stroll", .3, 3.5, *PA, speed=.85, dur=16)
def upper(n, q): bend(q, "Spine2", -3, 0, 0); bend(q, "Chest", -4, 0, 0); bend(q, "Neck1", 3, 0, 0)
a.extra = upper; record("grandpa", a.save("慢慢走過來，看著妹妹，再走進門"))
# 爸爸：走到門前，抓住門把，推門、跟著門走進去，轉身背對著門扶著
T0 = fr(T_DOOR); S = LEGS["dad"]; a = Act("dad", simple("walk", 3.0, -40, (-.72, .52), S), fr(4.35))
B = [(-.60, .44, -18), (-.50, .02, -16), (-.27, -.36, -12), (-.04, -.62, 12), (.20, -.74, 52), (.37, -.76, 96)]
st = lambda i, s: stance(*B[i], s, S)
a.go(fr(4.4), *B[0], first="L", dur=14)
for m in [("L", 3, 19, 1, 4), ("R", 20, 37, 2, -4), ("L", 38, 54, 3, 6), ("R", 56, 72, 4, -8), ("L", 74, 88, 5, 8), ("R", 90, 104, 5, -8)]: a.step(m[0], T0 + m[1], T0 + m[2], st(m[3], m[0]), B[m[3]][2] + m[4])
a.pose(T0 - 2, *B[0])
for n, x, z, h in [(14, -.56, .22, -19), (29, -.42, -.14, -18), (46, -.19, -.45, -6), (64, .06, -.67, 26), (82, .27, -.76, 72), (104, .37, -.76, 96)]: a.pose(T0 + n, x, z, h)
def upper(n, q):
    push = ramp(n, T0 - 8, T0 + 8) * (1 - ramp(n, T0 + 50, T0 + 80)); hold = ramp(n, T0 + 70, T0 + 104); bow = ramp(n, T0 + 100, T0 + 118) * (1 - ramp(n, T0 + 150, T0 + 176))
    for j, k in (("Spine1", .4), ("Spine2", .3), ("Chest", .3)): bend(q, j, -9 * push * k - 8 * bow * k, 0, 0)
    bend(q, "Chest", 0, -6 * push + 5 * hold, 0)
a.extra = upper; record("dad", a.save("走到門前，推門走進去，轉身扶著門請長輩先進"))
