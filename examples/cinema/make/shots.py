HEAD = {"title": "電影院", "size": [1288, 1608], "fps": 24, "duration": 12,
  "reference": {"image": "reference.jpg", "time": 0},
  "render": {"spp": 64, "slices": 6, "shutter": 0.4},
  "explore": {"area": [-8.3, -8.4, 7.3, 13.0]},
  "sky": {"azimuth": 219, "elevation": 43, "sunPower": 0.9, "sunTint": [1.0, 0.81, 0.53], "sunSize": 1.6, "skyPower": 3.3, "skyTint": [1.06, 1.0, 0.95], "haze": 1.5, "clouds": 0.35},
  "fog": {"density": 0.0015, "height": 30, "maxDist": 120, "color": [0.95, 0.85, 0.70], "forward": 0.2},
  "grade": {"exposure": 1.12, "contrast": 1.26, "saturation": 0.95, "warmth": 0.01, "bloom": 0.035, "vignette": 0.2, "grain": 0.01},
  "wind": {"dir": [1, 0, -0.4], "strength": 0.5, "gust": 0.5, "speed": 2.0}}
LIGHTS = [{"at": [x, LY+.03, .185], "color": "#ffad5c", "power": 1.5, "radius": .06} for x in (-1.872, 1.872)] + [
  {"at": [0, 2.45, -2.2], "color": "#ffc487", "power": 22, "radius": .11}, {"at": [-3.0, 1.98, .75], "color": "#ffcf98", "power": 1.6, "radius": .05}]
SHOTS = [
  {"name": "參考圖那一刻", "from": 0, "to": 5.2, "ease": 1, "keys": [{"t": 0, "at": R(CAM), "look": R(LOOK), "fov": FOV}, {"t": 0.6, "at": R(CAM), "look": R(LOOK)}, {"t": 5.2, "at": [.10, 3.66, 14.75], "look": [.05, 1.50, 5.0]}]},
  {"name": "長椅上看手錶", "from": 5.2, "to": 8.6, "ease": 0.6, "fstop": 2.8, "keys": [{"t": 5.2, "at": [3.10, 1.40, 4.55], "look": [2.26, .97, .60], "focus": "等人的人.head", "fov": 27}, {"t": 8.6, "at": [2.78, 1.38, 4.25], "look": [2.30, 1.0, .60], "focus": "等人的人.head", "fov": 27}]},
  {"name": "走到門前", "from": 8.6, "to": 12, "ease": 0.6, "keys": [{"t": 8.6, "at": [-1.55, 1.50, 6.60], "look": [-.55, 1.62, 0], "fov": 46}, {"t": 12, "at": [-1.05, 1.62, 6.05], "look": [-.38, 2.12, 0], "fov": 46}]}]
