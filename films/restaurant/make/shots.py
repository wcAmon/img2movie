HEAD = {"title": "餐廳門口", "size": [1288, 1608], "fps": 24, "duration": 13,
  "reference": {"image": "reference.webp", "time": 0},
  "render": {"spp": 64, "slices": 6, "shutter": 0.4},
  "explore": {"area": [-6.6, -5.27, 6.6, 10.6]},      # -5.27：走路的格子每 12.5 公分一格，這樣門口那一排才不會剛好穿過招牌字的筆畫（一條直線上超過 24 層就當成走不到）
  "sky": {"azimuth": 219, "elevation": 43, "sunPower": 0.9, "sunTint": [1.0, 0.81, 0.53], "sunSize": 1.6, "skyPower": 3.3, "skyTint": [1.06, 1.0, 0.95], "haze": 1.5, "clouds": 0.35},
  "fog": {"density": 0.0015, "height": 30, "maxDist": 120, "color": [0.95, 0.85, 0.70], "forward": 0.2},
  "grade": {"exposure": 1.12, "contrast": 1.26, "saturation": 0.95, "warmth": 0.01, "bloom": 0.035, "vignette": 0.2, "grain": 0.01},
  "wind": {"dir": [1, 0, -0.4], "strength": 0.5, "gust": 0.5, "speed": 2.0}}
LIGHTS += [{"at": R([x, y+.15, LZ+.13]), "color": "#ffbd6a", "power": 3, "radius": .05} for x, y in LAMPS]
LIGHTS += [{"at": R([x, y-.06, z]), "color": "#ffd8ac", "power": 48, "radius": .06} for x, y, z in PEND[:2]] + [{"at": R([PEND[2][0], PEND[2][1]-.06, PEND[2][2]]), "color": "#ffd8ac", "power": 22, "radius": .09}]
LIGHTS += [{"at": R([c, 2.0, -.75]), "color": "#ffe2c0", "power": 9, "radius": .10} for c in WC]      # 照亮窗簾和窗邊的桌子
CUT = [0, 4.4, 7.2, 9.9, 13]
def shot(name, i, keys, **k): return {"name": name, "from": CUT[i], "to": CUT[i+1], **k, "keys": [{"t": R(CUT[i]+a*(CUT[i+1]-CUT[i])), "at": R(p), "look": R(l), "fov": f, **e} for a, p, l, f, e in keys]}
d = [LOOK[i]-CAM[i] for i in range(3)]; push = [CAM[i]+d[i]*.10 for i in range(3)]
SHOTS = [
  shot("和圖一樣的機位", 0, [(0, CAM, LOOK, FOV, {}), (.35, CAM, LOOK, FOV, {}), (1, push, LOOK, FOV, {})], ease=1),
  shot("妹妹看菜單", 1, [(0, [1.30, 1.30, .07], [.70, 1.05, .98], 62, {"focus": "妹妹.head"}), (1, [1.22, 1.28, .10], [.74, 1.10, .98], 58, {"focus": "妹妹.head"})], ease=.6, fstop=5.6),
  shot("爸爸推門", 2, [(0, [.42, 1.42, 1.78], [-.44, 1.12, .10], 42, {"focus": "爸爸.head"}), (.45, [.42, 1.42, 1.78], [-.36, 1.12, -.10], 42, {"focus": "爸爸.head"}), (1, [.42, 1.42, 1.72], [-.14, 1.12, -.80], 42, {"focus": "爸爸.head"})], ease=.6, fstop=5.6),
  shot("請爺爺先進", 3, [(0, [-.62, 1.52, -3.9], [-.05, 1.36, -.6], 34, {"focus": "爺爺.head"}), (.55, [-.74, 1.50, -3.98], [-.10, 1.40, -1.0], 29, {"focus": "爺爺.head"}), (1, [-.80, 1.50, -4.0], [-.165, 1.455, -1.58], 21.5, {"focus": "爺爺.head"})], ease=.6, fstop=3.5)]
