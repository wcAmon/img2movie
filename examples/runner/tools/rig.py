# 骨架、四元數、正向運動學、兩節骨頭的反算（腿、手臂）。座標和引擎一樣：面向 -Z、右邊 +X、Y 向上，公尺
import numpy as np, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../.."))
N = ["Hips","Spine1","Spine2","Chest","Neck1","Neck2","Head","Jaw","LeftEye","RightEye","LeftShoulder","LeftArm","LeftForeArm","LeftHand","LThumb","LMid",
     "RightShoulder","RightArm","RightForeArm","RightHand","RThumb","RMid","LeftLeg","LeftShin","LeftFoot","LeftToeBase","RightLeg","RightShin","RightFoot","RightToeBase"]
I = {n: i for i, n in enumerate(N)}
PAR = [-1,0,1,2,3,4,5,6,6,6,3,10,11,12,13,13,3,16,17,18,19,19,0,22,23,24,0,26,27,28]
# 這個人（1.76 公尺）T 字站姿時每個關節在哪裡：在每根骨頭上掛小球，用 check --at 印出來的
AT = np.array([[0,.9994,0],[0,1.0464,0],[0,1.1124,0],[0,1.1854,.0084],[0,1.4394,.0134],[0,1.5214,-.0106],[0,1.5864,-.0316],[0,1.5864,-.0316],[0,1.66,-.08],[0,1.66,-.08],
     [-.015,1.4204,-.0056],[-.179,1.415,.0134],[-.443,1.415,.0139],[-.7015,1.415,.0144],[-.75,1.40,-.02],[-.80,1.41,.01],
     [.015,1.4204,-.0056],[.179,1.415,.0134],[.443,1.415,.0139],[.7015,1.415,.0144],[.75,1.40,-.02],[.80,1.41,.01],
     [-.0935,.9194,-.0236],[-.0935,.4984,-.0156],[-.0935,.0964,.0174],[-.0935,.0314,-.1186],[.0935,.9194,-.0236],[.0935,.4984,-.0156],[.0935,.0964,.0174],[.0935,.0314,-.1186]])
OFF = np.array([AT[j] - (AT[PAR[j]] if PAR[j] >= 0 else 0) for j in range(30)])
SC = 1.76 / 1.775                                       # 世界的公尺 = 內部座標 × SC
LR = (AT[0][1] / SC - 0.012) / 1.010                    # 腿是標準骨架的幾倍長：片段的骨盆位置會乘上它
TOE_Y = AT[25][1]

def qmul(a, b):
    ax, ay, az, aw = np.moveaxis(np.asarray(a, float), -1, 0); bx, by, bz, bw = np.moveaxis(np.asarray(b, float), -1, 0)
    return np.stack([aw*bx+ax*bw+ay*bz-az*by, aw*by-ax*bz+ay*bw+az*bx, aw*bz+ax*by-ay*bx+az*bw, aw*bw-ax*bx-ay*by-az*bz], -1)
def conj(q): return np.asarray(q, float) * np.array([-1, -1, -1, 1.0])
def norm(v): v = np.asarray(v, float); return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)
def rot(q, v):
    q = np.asarray(q, float); v = np.asarray(v, float); u = q[..., :3]; w = q[..., 3:4]; t = 2 * np.cross(u, v); return v + w * t + np.cross(u, t)
def axis(a, deg): a = norm(a); h = np.radians(deg) / 2; return np.append(a * np.sin(h), np.cos(h))
def qx(d): return axis([1, 0, 0], d)
def qy(d): return axis([0, 1, 0], d)
def qz(d): return axis([0, 0, 1], d)
def euler(d): return qmul(qmul(qy(d[1]), qx(d[0])), qz(d[2]))        # 和手冊 pose 的三個數字同一套：先繞 z、再 x、再 y
def between(a, b):
    a, b = norm(a), norm(b); c = np.cross(a, b); d = float(np.dot(a, b))
    if d < -0.99999: return axis([1, 0, 0], 180)
    return norm(np.append(c, 1 + d))
def nlerp(a, b, u):
    a = np.asarray(a, float); b = np.asarray(b, float); s = np.where(np.sum(a * b, -1, keepdims=True) < 0, -1.0, 1.0); return norm(a + (b * s - a) * u)
def ease(x): x = np.clip(x, 0, 1); return x * x * (3 - 2 * x)

def load(name):
    d = os.path.join(ROOT, "assets/motion", name); P = np.fromfile(d + "/root_positions.f32", np.float32).reshape(-1, 3).astype(float); R = np.fromfile(d + "/local_rotations_xyzw.f32", np.float32).reshape(-1, 30, 4).astype(float)
    return P * [-1, 1, -1] * LR * SC, R * [-1, 1, -1, 1]              # → 這個人的世界公尺、面向 -Z
def save(folder, hip, q, note=""):
    os.makedirs(folder, exist_ok=True); P = hip * [-1, 1, -1] / (LR * SC); P[:, 1] -= 0.012 / LR; R = q.copy()
    for t in range(1, len(R)): R[t] *= np.where(np.sum(R[t] * R[t-1], -1, keepdims=True) < 0, -1, 1)
    (R * [-1, 1, -1, 1]).astype(np.float32).tofile(folder + "/local_rotations_xyzw.f32"); P.astype(np.float32).tofile(folder + "/root_positions.f32")
    if note: open(folder + "/prompt.txt", "w").write(note + "\n")

def fk(hip, q):
    """hip (3,)、q (30,4) → 每個關節的位置、世界旋轉"""
    p = np.zeros((30, 3)); w = np.zeros((30, 4))
    for j in range(30):
        if PAR[j] < 0: p[j] = hip; w[j] = q[j]
        else: g = PAR[j]; p[j] = p[g] + rot(w[g], OFF[j]); w[j] = norm(qmul(w[g], q[j]))
    return p, w
def fks(hip, q):
    r = [fk(hip[t], q[t]) for t in range(len(hip))]; return np.array([a for a, _ in r]), np.array([b for _, b in r])
def yaw(q): f = rot(q, [0, 0, -1.0]); return np.degrees(np.arctan2(-f[..., 0], -f[..., 2]))
def toeuler(q):
    """euler() 的反函數：q = Ry·Rx·Rz → [x, y, z] 度"""
    q = np.asarray(q, float); X = rot(q, np.broadcast_to([1.0, 0, 0], q.shape[:-1] + (3,))); Y = rot(q, np.broadcast_to([0, 1.0, 0], q.shape[:-1] + (3,))); Z = rot(q, np.broadcast_to([0, 0, 1.0], q.shape[:-1] + (3,)))
    return np.degrees(np.stack([np.arcsin(np.clip(-Z[..., 1], -1, 1)), np.arctan2(Z[..., 0], Z[..., 2]), np.arctan2(X[..., 1], Y[..., 1])], -1))
