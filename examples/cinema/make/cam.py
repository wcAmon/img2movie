# 參考圖的像素（1024×1280）和世界座標（公尺）互換。鏡頭就是第一個鏡頭
import math
W, H = 1024, 1280
FOV = 30.0
CAM = (0.0, 4.07, 16.23)
PITCH = math.radians(13.87)          # 低頭幾度
F = H / 2 / math.tan(math.radians(FOV / 2))
FWD = (0.0, -math.sin(PITCH), -math.cos(PITCH))
UP = (0.0, math.cos(PITCH), -math.sin(PITCH))
def ray(x, y):
    a, b = (x - W / 2) / F, (H / 2 - y) / F
    return (a, FWD[1] + b * UP[1], FWD[2] + b * UP[2])
def on_z(x, y, z=0.0):               # 像素 → 平行於門面的平面 z 上的 (X, Y)
    d = ray(x, y); t = (z - CAM[2]) / d[2]
    return (CAM[0] + d[0] * t, CAM[1] + d[1] * t)
def on_y(x, y, Y=0.0):               # 像素 → 水平面 y 上的 (X, Z)
    d = ray(x, y); t = (Y - CAM[1]) / d[1]
    return (CAM[0] + d[0] * t, CAM[2] + d[2] * t)
def proj(X, Y, Z):                   # 世界 → 像素
    v = (X - CAM[0], Y - CAM[1], Z - CAM[2])
    d = v[1] * FWD[1] + v[2] * FWD[2]; u = v[1] * UP[1] + v[2] * UP[2]
    return (W / 2 + F * v[0] / d, H / 2 - F * u / d)
LOOK = (0.0, CAM[1] - 10 * math.tan(PITCH), CAM[2] - 10)
