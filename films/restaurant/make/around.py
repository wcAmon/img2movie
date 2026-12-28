# 參考圖拍不到的地方：屋頂、二樓、左右鄰居、馬路、對街。都是猜的，做得簡單（寫法照 examples/cinema/make/around.py）
note("圖外面的地方：二樓、屋頂、左右鄰居、馬路、對街（猜的）")
PZ = RZ[-1]                                              # 石板廣場到這裡（11.07）
shape("路基", "縫", [box(-10*CX-.1, -.3, -.1, 10*CX+.1, -.022, PZ, round=0)]); put("路基")
shape("馬路", "柏油", [box(-40, -.4, PZ-.1, 40, -.13, PZ+6.6, round=0)]); put("馬路")
MAT["遠地"] = {"from": "concrete", "color": "#a89572", "color2": "#8a7656", "rough": .9}
shape("外側人行道", "遠地", [box(-34, -.3, -.5, -10*CX-.02, -.004, PZ, round=0), box(10*CX+.02, -.3, -.5, 34, -.004, PZ, round=0), box(-34, -.3, PZ+6.5, 34, -.004, PZ+9.6, round=0)]); put("外側人行道", floor=True)
shape("路緣石", "灰泥", [part("box", [.98, .3, .2], [0, -.14, 0], round=0)]); put("路緣石", (-33.5, 0, PZ+.08), repeat={"count": 68, "step": [1, 0, 0]}); put("路緣石", (-33.5, 0, PZ+6.42), repeat={"count": 68, "step": [1, 0, 0]})
shape("分向線", "淡牆", [part("box", [1.6, .012, .1], [0, -.128, 0], round=0)]); put("分向線", (-28, 0, PZ+3.2), repeat={"count": 15, "step": [4, 0, 0]})
PLACE.append({"id": "踩的面", "model": {"make": "shape", "parts": [box(-10*CX, -.02, -.15, 10*CX, 0, PZ+.02, round=0)]}, "at": [0, .002, 0], "floor": True, "camera": False, "shadow": False, "bounce": False})
def win(x, y, w, h, z, s=1, trim="木框"):                # 簡單的窗：s=1 朝 +Z，−1 朝 −Z
    q = lambda a, b: sorted((z+s*a, z+s*b)); b_ = lambda x0, y0, a, x1, y1, b, **k: box(x0, y0, q(a, b)[0], x1, y1, q(a, b)[1], round=0, **k)
    return [b_(x-w/2-.07, y, -.02, x-w/2, y+h, .05, material=trim), b_(x+w/2, y, -.02, x+w/2+.07, y+h, .05, material=trim), b_(x-w/2-.07, y+h, -.02, x+w/2+.07, y+h+.09, .05, material=trim), b_(x-w/2-.12, y-.09, -.02, x+w/2+.12, y, .11, material=trim),
            b_(x-.018, y+.01, .0, x+.018, y+h-.01, .034, material=trim), b_(x-w/2+.01, y+h*.55, .0, x+w/2-.01, y+h*.55+.035, .034, material=trim), b_(x-w/2, y+.008, .002, x+w/2, y+h-.008, .014, material="窗玻璃")]
def awning(x0, x1, y, z, out, s=1, n=9, cloth="綠布"):
    w = (x1-x0)/n; m_ = lambda i: cloth if i % 2 == 0 else "遮陽布"
    return [part("box", [w, .012, out*1.12], [x0+w*(i+.5), y-.16, z+s*out/2], turn=[s*26, 0, 0], material=m_(i), round=0) for i in range(n)] + [box(x0+w*i, y-.16-out*.27-.14, z+s*(out-.005), x0+w*(i+1), y-.16-out*.27+.015, z+s*(out+.007), material=m_(i), round=0) for i in range(n)]
# 餐廳的二樓和屋頂
up_ = []
for x in (-2.75, 0.12, 2.81):
    up_ += win(x, 4.12, .92, .86, 0) + [box(x+s*.72-.19, 4.05, 0, x+s*.72+.19, 5.02, .045, material="綠漆", round=.006) for s in (1, -1)]
    up_ += [box(x-.58, 3.86, .02, x+.58, 4.02, .22, material="陶", round=.012)]
shape("二樓的窗", "木框", up_); put("二樓的窗")
M["窗台的花"] = {"make": "bush", "height": .24, "width": .42, "stems": 24, "leafSize": .035, "leaf": "灌木葉", "leafSpacing": .016, "seed": 4}
MAT["紅花"] = {"from": "petal", "color": "#d9564a", "color2": "#e88a6a"}; M["紅花叢"] = {"make": "herb", "kind": "buttercup", "size": .16, "count": 14, "leaf": "灌木葉", "petal": "紅花", "seed": 3}
for x in (-2.75, 0.12, 2.81):
    for d in (-.34, 0, .34): put("窗台的花", (x+d, 3.98, .12), turn=x*50+d*300); put("紅花叢", (x+d*.9, 4.0, .13), scale=1.4, turn=d*200)
ridge, eave, zr = 6.95, WH-.10, (BZ-.2)/2; sl = math.degrees(math.atan2(ridge-eave, .62-zr)); L_ = math.hypot(ridge-eave, .62-zr); roof = []; N_ = 13
for s in (1, -1):
    for i in range(N_):
        u = (i+.5)/N_; z = zr+s*(.62-zr)*(1-u) if s > 0 else zr-(.62-zr)*(1-u); y = eave+(ridge-eave)*u
        roof.append(part("box", [XR-XL+.9, .05, L_/N_*1.18], [(XL+XR)/2, y+.03, z], turn=[s*(sl-3.5), 0, 0], round=0))
roof += [part("cylinder", [.10, XR-XL+.94], [(XL+XR)/2, ridge+.06, zr], turn=[0, 0, 90], sides=16)]
roof += [part("extrude", [[.0, WH-.05], [-(BZ-.2)*-1, WH-.05], [zr, ridge-.05]], [x, 0, 0], turn=[0, -90, 0], depth=.22, material="米牆") for x in (XL+.12, XR-.12)]
roof += [box(XL-.42, eave-.12, .52, XR+.42, eave+.06, .60, material="深木", round=0), *[box(XL+.2+.735*i-.04, eave+.02, 0, XL+.2+.735*i+.04, eave+.10, .55, material="深木", round=0) for i in range(13)]]
shape("屋頂", "屋瓦", roof); put("屋頂", id="屋頂")
shape("煙囪", "紅磚", [box(2.2, 6.0, -3.4, 2.8, 7.7, -2.8, round=0), box(2.14, 7.65, -3.46, 2.86, 7.78, -2.74, material="灰泥", round=0)]); put("煙囪")
# 左邊的雜貨店、右邊的磚樓：緊貼著
def neighbor(name, wall, x0, x1, h, trim, cloth, z=.04):
    n = max(2, int((x1-x0)/2.4)); w = (x1-x0)/n; p = [box(x0, -.1, BZ-1, x1, h, z-.02, round=0), box(x0-.05, h-.02, BZ-1.05, x1+.05, h+.2, z+.12, material="灰泥", round=0), box(x0, 2.98, z-.03, x1, 3.12, z+.05, material="灰泥", round=0), box(x0+.12, 0, z-.03, x1-.12, .48, z+.03, material=trim, round=0), box(x0+.12, 2.42, z-.03, x1-.12, 2.62, z+.05, material=trim, round=0)]
    for i in range(n): p += win(x0+w*(i+.5), 3.65, .95, 1.25, z-.02, 1, trim)
    d = n//2
    for i in range(n):
        a, b = x0+w*i+.12, x0+w*(i+1)-.12
        if i == d: c = (a+b)/2; p += [box(c-.5, .02, z-.02, c+.5, 2.42, z+.02, material=trim, round=0), box(c-.36, 1.0, z+.01, c+.36, 2.2, z+.032, material="窗玻璃", round=0), part("ball", .03, [c+.42, 1.0, z+.05], material="黃銅", sides=14)]
        else: p += [box(a, .49, z-.02, b, 2.41, z+.012, material="窗玻璃", round=0), box((a+b)/2-.03, .49, z-.02, (a+b)/2+.03, 2.42, z+.03, material=trim, round=0)]
    p += [box(max(x-.1, x0+.004), 0, z-.03, min(x+.1, x1-.004), 2.6, z+.05, material=trim, round=0) for x in (x0+w*i for i in range(n+1))]      # 柱子：兩扇窗中間是一整根，不留縫；最旁邊的往裡 4 公釐，才不會和牆的側面在同一個平面
    shape(name, wall, p + awning(x0+.2, x1-.2, 2.98, z, 1.0, 1, int((x1-x0)/.52), cloth))
neighbor("左店", "淡牆", -12.0, XL-.06, 5.6, "藍漆", "藍布" if False else "綠布"); put("左店", id="左店")
neighbor("右樓", "紅磚", XR+.06, 12.4, 6.1, "綠漆", "紅布"); put("右樓", id="右樓")
# 對街的店面：三種，換位置
def house(name, wall, w, h, trim, sign, cloth):
    p = [box(-w/2, -.2, 0, w/2, h, 5, round=0), box(-w/2-.08, h-.02, -.18, w/2+.08, h+.2, 5.05, material="灰泥", round=0), box(-w/2, 3.0, -.07, w/2, 3.14, .02, material="灰泥", round=0), box(-w/2+.3, 0, -.05, w/2-.3, 2.75, .01, material=trim, round=0), box(-w/2+.5, .55, -.065, -.7, 2.35, -.04, material="窗玻璃", round=0), box(.75, .55, -.065, w/2-.5, 2.35, -.04, material="窗玻璃", round=0), box(-.5, .06, -.075, .55, 2.3, -.04, material=sign, round=0), box(-.35, 1.0, -.09, .4, 2.15, -.07, material="窗玻璃", round=0)]
    for i in range(3): p += win(-w/2+w*(i+.5)/3, 3.7, .95, 1.35, 0, -1, trim)
    if h > 6.8: p += [q for i in range(3) for q in win(-w/2+w*(i+.5)/3, 5.45, .95, 1.0, 0, -1, trim)]
    shape(name, wall, p + awning(-w/2+.4, w/2-.4, 3.12, 0, .95, -1, 13, cloth))
house("街屋一", "淡牆", 7.6, 7.2, "深木", "綠漆", "綠布"); house("街屋二", "灰泥", 6.6, 5.9, "藍漆", "深木", "紅布"); house("街屋三", "紅磚", 7.0, 6.9, "綠漆", "深木", "綠布")
HZ_ = PZ+9.6
for m_, x in (("街屋二", -24.6), ("街屋三", -17.6), ("街屋一", -10.2), ("街屋二", -3.0), ("街屋三", 3.9), ("街屋一", 11.3), ("街屋二", 18.5), ("街屋三", 25.4)): put(m_, (x, 0, HZ_))
for m_, x in (("街屋三", -15.6), ("街屋一", -23.0), ("街屋二", -30.2), ("街屋二", 15.8), ("街屋一", 23.0), ("街屋三", 30.4)): put(m_, (x, 0, -.1), turn=180)
for m_, z in (("街屋二", 3.2), ("街屋一", 10.4), ("街屋三", 17.8), ("街屋二", 24.7)): put(m_, (-33.0, 0, z), turn=-90); put(m_, (33.0, 0, z), turn=90)
# 路燈、樹、花台
shape("路燈", "鐵黑", [part("lathe", [[0, 0], [.16, 0], [.15, .08], [.09, .14], [.075, .5], [.045, .56], [.04, 3.0], [.055, 3.03], [.04, 3.06], [0, 3.06]], sides=20), part("lathe", [[0, 3.06], [.1, 3.08], [.115, 3.12], [.1, 3.14]], sides=8), part("lathe", [[.10, 3.13], [.16, 3.48], [0, 3.48]], sides=6, material="燈玻璃"), part("lathe", [[0, 3.47], [.21, 3.48], [.19, 3.53], [.06, 3.64], [.03, 3.72], [0, 3.74]], sides=6)])
put("路燈", (-5.6, 0, PZ-.75), id="路燈1"); put("路燈", (5.6, 0, PZ-.75), id="路燈2")
M["行道樹"] = {"make": "tree", "height": 5.4, "spread": 2.0, "firstBranch": 2.2, "leafSize": .10, "leaf": "樹葉", "seed": 3}
shape("樹穴", "灰泥", [box(-.62, -.05, -.62, -.52, .06, .62, round=0), box(.52, -.05, -.62, .62, .06, .62, round=0), box(-.62, -.05, -.62, .62, .06, -.52, round=0), box(-.62, -.05, .52, .62, .06, .62, round=0), box(-.55, -.05, -.55, .55, .025, .55, material="縫", round=0)])
for i, (x, z) in enumerate(((-7.4, 9.6), (7.4, 9.7), (-14.5, 9.6), (14.5, 9.6), (-6.5, PZ+8.4), (7.2, PZ+8.4))): put("行道樹", (x, 0, z), turn=i*97, id=f"樹{i+1}"); put("樹穴", (x, 0, z))
shape("花台", "紅磚", [box(-.32, -.1, -1.6, .32, .42, 1.6, round=0), box(-.37, .40, -1.65, .37, .48, 1.65, material="灰泥", round=0), box(-.26, .47, -1.55, .26, .485, 1.55, material="縫", round=0)])
M["矮籬"] = {"make": "bush", "height": .48, "width": .75, "stems": 30, "leafSize": .05, "leaf": "灌木葉", "leafSpacing": .024, "seed": 8}
for x in (-7.35, 7.35):
    for z in (3.2, 6.6): put("花台", (x, 0, z), id="花台"); [put("矮籬", (x, .46, z-1.2+.8*k), turn=k*77+z*31) for k in range(4)]
