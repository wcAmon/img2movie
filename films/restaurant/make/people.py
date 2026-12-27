# 一家四口（三代）：爺爺、爸爸、媽媽、妹妹。都是虛構的臉（預設臉混合）：爸爸摻一點爺爺、妹妹摻一點媽媽，看得出是一家人
note("人用的東西")
shape("爺爺的眼鏡", "眼鏡框", [part("torus", [.0225, .0012], [.0318, -.003, -.063], turn=[90, 0, 0], scale=[1, 1, .84], mirror="x", sides=32), part("capsule", [[-.0095, .002, -.0645], [.0095, .002, -.0645]], r=.0011, sides=8), part("capsule", [[.0540, .003, -.062], [.0738, .004, -.050]], r=.0011, sides=8, mirror="x"), part("capsule", [[.0738, .004, -.050], [.0765, .001, .030]], r=.0011, sides=8, mirror="x")]); MAT["眼鏡框"] = {"from": "steel", "color": "#8d7a52", "x1": -1, "rough": .3}
shape("看不見的點", "暗", [part("ball", .004)])
def ghost(id_, **k): ACT.append({"id": id_, "make": "prop", "model": "看不見的點", "camera": False, "shadow": False, "bounce": False, **k})
PLACING = json.load(open(os.path.join(HERE, "../motion/placing.json")))      # make/motion.py 算好的：每個人那一整段動作，第一格放在哪裡、朝哪裡
def local(name, v): a = math.radians(PLACING[name]["turn"]); return R([v[0]*math.cos(a)-v[2]*math.sin(a), v[1], -(v[0]*math.sin(a)+v[2]*math.cos(a))], 3)      # 世界的方向 → hands.offset 用的 [右, 上, 前]（相對於角色一開始的朝向）
def moves(name): return {**PLACING[name], "motion": f"motion/{name}"}
# 門：鉸鏈在右邊，往裡面開
T_DOOR = 7.9                                             # 影片第幾秒開始推門
T_ARR = T_DOOR-2.5                                       # 推門的片段從這裡開始（片段第 2.5 秒推）
ACT.append({"id": "門", "make": "prop", "model": "門扇", "at": R([HX, 0, HZ]), "parts": [{"id": "把手", "model": "看不見的點", "at": R([hx, 1.04, .064])}, {"model": "門上的字", "at": R([lx(532), Y(445)-.012, .0145])}],
  "keys": [{"t": T_DOOR, "turn": 0}, {"t": T_DOOR+.75, "turn": -24, "flow": True}, {"t": T_DOOR+1.5, "turn": -56, "flow": True}, {"t": T_DOOR+2.25, "turn": -80}, {"t": 13.0, "turn": -81}]})
ACT.append({"id": "妹妹", "name": "妹妹", "make": "human", "seed": 11, "body": {"age": 8, "sex": "female"}, "height": 1.27, "face": {"from": {"girl-1": .78, "woman-1": .22}}, **moves("girl"),
  "hairStyle": "bob", "fringe": 1, "hairLength": .24, "hairColor": "#1d1410",
  "wear": [{"kind": "tshirt", "color": "#c9473a", "color2": "#f0e6d4", "stripe": .032, "sleeve": "elbow", "fit": "regular"}, {"kind": "jeans", "color": "#46628a"}, {"kind": "sneakers", "color": "#f1ede2"}],
  "gaze": [{"t": 0, "at": "黑板點"}, {"t": 5.9, "at": "黑板點"}, {"t": 6.55, "at": "媽媽.head", "over": .5}, {"t": 7.4, "at": "媽媽.head"}, {"t": 8.8, "at": "門.把手", "over": .6}, {"t": 10.4, "at": "爺爺.head", "over": .6}],
  "expression": [{"t": 0, "smile": .45}, {"t": 3.6, "smile": .25, "surprise": .3}, {"t": 4.9, "surprise": .1, "smile": .5}, {"t": 5.2, "talk": .6, "smile": .5}, {"t": 6.0, "talk": .3}, {"t": 6.5, "talk": .9, "smile": .6}, {"t": 7.0, "talk": 0, "smile": .9}, {"t": 11, "smile": .6}],
  "hands": {"right": {"near": "黑板點", "follow": 1, "grip": "point", "weight": [[3.5, 0], [4.1, 1], [5.8, 1], [6.5, 0]]}}})
p1, p2, p3 = (board_point(-.10, y, .085) for y in (.655, .600, .545))      # 手指順著菜單一行一行往下滑
ghost("黑板點", keys=[{"t": 0, "at": p1}, {"t": 4.7, "at": p1}, {"t": 5.05, "at": p2}, {"t": 5.3, "at": p2}, {"t": 5.6, "at": p3}, {"t": 13, "at": p3}])
ACT.append({"id": "爸爸", "name": "爸爸", "make": "human", "seed": 4, "body": {"age": 42, "sex": "male", "weight": .25}, "height": 1.75, "face": {"from": {"man-1": .74, "oldman-1": .26}}, **moves("dad"),
  "hairStyle": "short", "hairLength": .070, "hairVolume": 1.15, "hairPart": .035, "hairColor": "#1c1512",
  "wear": [{"kind": "tshirt", "color": "#e8e4da", "sleeve": "none", "fit": "slim"}, {"kind": "trousers", "color": "#8b7a5e", "material": "cotton", "belt": True, "beltColor": "#3d2a1c"}, {"kind": "shirt", "color": "#5f86a6", "sleeve": "elbow", "open": True, "fit": "regular", "buttons": 0}, {"kind": "shoes", "color": "#5a3a26"}],
  "gaze": [{"t": 0, "at": "妹妹.head"}, {"t": 4.2, "at": "門.把手", "over": .7}, {"t": 6.2, "world": [0.15, 1.25, 0.0], "over": .6}, {"t": 7.7, "at": "門.把手", "over": .5}, {"t": 11.0, "at": "爺爺.head", "over": .7}],
  "expression": [{"t": 0, "smile": .3}, {"t": 5.6, "smile": .15}, {"t": 9.8, "smile": .4}, {"t": 10.4, "talk": .55}, {"t": 11.4, "talk": 0, "smile": .8}],
  "hands": {"right": {"near": "門.把手", "follow": 1, "grip": "fist", "weight": [[5.4, 0], [6.2, 1], [13, 1]]}, "left": {"at": [-.30, 1.12, .40], "grip": "open", "weight": [[9.9, 0], [10.6, 1], [11.9, 1], [12.7, 0]]}}})
ACT.append({"id": "媽媽", "name": "媽媽", "make": "human", "seed": 6, "body": {"age": 38, "sex": "female", "weight": .05}, "height": 1.62, "face": {"from": {"woman-1": .84, "oldwoman-1": .16}}, **moves("mom"),
  "hairStyle": "ponytail", "hairLength": .24, "hairWave": .006, "hairWaveLength": .12, "hairVolume": 1.1, "hairPart": .03, "hairline": -.4, "hairColor": "#2a1b14",
  "wear": [{"kind": "dress", "color": "#4c7a74", "sleeve": "short", "length": "calf", "flare": .20, "material": "cotton"}, {"kind": "jacket", "color": "#ece2cc", "material": "knit", "length": .74, "fit": "regular"}, {"kind": "shoes", "color": "#7a4a34"}],
  "gaze": [{"t": 0, "at": "妹妹.head"}, {"t": 5.4, "at": "黑板點", "over": .5}, {"t": 6.5, "at": "妹妹.head", "over": .5}, {"t": 8.4, "at": "門.把手", "over": .6}, {"t": 10.6, "at": "妹妹.head", "over": .6}, {"t": 12, "at": "爺爺.head", "over": .8}],
  "expression": [{"t": 0, "smile": .35}, {"t": 5.0, "smile": .5}, {"t": 6.5, "smile": .95}, {"t": 7.4, "smile": .8}, {"t": 8.4, "smile": .5}],
  "hands": {"left": {"near": "妹妹.Chest", "offset": local("mom", [-.05, .12, .125]), "follow": 1, "grip": "relaxed", "weight": [[5.2, 0], [6.0, 1], [7.4, 1], [8.1, 0]]}}})
ACT.append({"id": "爺爺", "name": "爺爺", "make": "human", "seed": 9, "body": {"age": 74, "sex": "male", "weight": .1}, "height": 1.66, "face": {"from": "oldman-1"}, **moves("grandpa"),
  "hairStyle": "short", "hairLength": .042, "hairVolume": .95, "hairPart": .03, "hairline": .5, "hairColor": "#b7b4ae",
  "wear": [{"kind": "shirt", "color": "#e9e2d0", "check": .028, "color2": "#b9a888"}, {"kind": "trousers", "color": "#5b5148", "material": "wool"}, {"kind": "vest", "color": "#6f6a42", "material": "knit", "open": False, "fit": "regular", "buttons": 5, "buttonColor": "#3c3421"}, {"kind": "shoes", "color": "#3f2a1d"}],
  "parts": [{"model": "爺爺的眼鏡", "on": "head"}],
  "gaze": [{"t": 0, "at": "妹妹.head"}, {"t": 8.4, "at": "妹妹.head"}, {"t": 9.2, "at": "門.把手", "over": .7}, {"t": 10.6, "at": "爸爸.head", "over": .7}, {"t": 12.0, "world": [-0.9, 1.45, -4.2], "over": .8}],
  "expression": [{"t": 0, "smile": .2}, {"t": 4.8, "smile": .45}, {"t": 6.4, "smile": .8}, {"t": 8, "smile": .4}, {"t": 10.6, "smile": .5}, {"t": 11.0, "talk": .5}, {"t": 11.6, "talk": 0, "smile": .6}, {"t": 12.4, "smile": .64}]})
