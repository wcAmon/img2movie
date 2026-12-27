# 把平面的圖變成一片片單色的輪廓（給 shape 的 extrude 用）：招牌的字、海報
import numpy as np, collections
def blur(a, s):
    if s <= 0: return a
    r = max(1, int(3*s)); k = np.exp(-np.arange(-r, r+1)**2/(2*s*s)); k /= k.sum()
    p = np.pad(a, [(r,r),(r,r)]+[(0,0)]*(a.ndim-2), 'edge')
    p = sum(k[i]*p[i:p.shape[0]-2*r+i] for i in range(2*r+1)); return sum(k[i]*p[:, i:p.shape[1]-2*r+i] for i in range(2*r+1))
def loops(m, lv=.5):                                     # marching squares：回傳封閉折線（格子座標 x, y）
    m = np.pad(m, 1); a = m > lv; h, w = m.shape
    c = a[:-1,:-1]*1 + a[:-1,1:]*2 + a[1:,1:]*4 + a[1:,:-1]*8
    nxt = {}
    def X(j,i): t=(lv-m[j,i])/(m[j,i+1]-m[j,i]); return (i+t-1, j-1.0)
    def Y(j,i): t=(lv-m[j,i])/(m[j+1,i]-m[j,i]); return (i-1.0, j+t-1)
    P = {}
    for j,i in zip(*np.nonzero((c>0)&(c<15))):
        k = c[j,i]; T=('x',j,i); B=('x',j+1,i); L=('y',j,i); R=('y',j,i+1)
        S = {1:[(L,T)],2:[(T,R)],3:[(L,R)],4:[(R,B)],5:[(L,T),(R,B)],6:[(T,B)],7:[(L,B)],8:[(B,L)],9:[(B,T)],10:[(T,R),(B,L)],11:[(B,R)],12:[(R,L)],13:[(R,T)],14:[(T,L)]}[k]
        for p,q in S: nxt[p]=q
    out = []
    while nxt:
        s,q = nxt.popitem(); lp=[s]
        while q != s: lp.append(q); q = nxt.pop(q)
        out.append(np.array([X(j,i) if k=='x' else Y(j,i) for k,j,i in lp]))
    return out                                           # 外圈和洞的方向相反
def area(p): x,y=p[:,0],p[:,1]; return .5*float(np.sum(x*np.roll(y,-1)-np.roll(x,-1)*y))
def rdp(p, e):                                           # 封閉折線化簡
    if len(p) < 4: return p
    i = int(np.argmax(((p-p[0])**2).sum(1)))
    def go(q):
        if len(q) < 3: return q[:1]
        d = q[-1]-q[0]; n = np.hypot(*d)+1e-9; t = np.abs((q[:,0]-q[0,0])*d[1]-(q[:,1]-q[0,1])*d[0])/n; k = int(np.argmax(t))
        return q[:1] if t[k] < e else np.vstack([go(q[:k+1]), go(q[k:])])
    return np.vstack([go(p[:i+1]), go(np.vstack([p[i:], p[:1]]))])
def comps(a):                                            # 相連的區塊（上下左右）
    h,w = a.shape; lab = -np.ones((h,w),int); n = 0; f = a.ravel(); L = lab.ravel()
    for s in range(h*w):
        if L[s] >= 0: continue
        v = f[s]; L[s] = n; st = [s]
        while st:
            q = st.pop(); y,x = divmod(q,w)
            for r,ok in ((q-1,x>0),(q+1,x<w-1),(q-w,y>0),(q+w,y<h-1)):
                if ok and L[r] < 0 and f[r] == v: L[r] = n; st.append(r)
        n += 1
    return lab, n
def glyphs(m, tol=.4, lv=.5, small=4):                   # 有洞的形狀：在洞的中間橫切，變成幾塊沒有洞的
    lab,n = comps(m > lv); out = []
    for k in range(n):
        z = lab == k; j,i = np.nonzero(z)
        if not (m[j[0],i[0]] > lv) or len(j) < small: continue
        g = z.copy();                                    # 往外多留一格，邊緣才準
        for a,b in ((0,1),(0,-1),(1,1),(1,-1)): g |= np.roll(z,b,a)
        mm = np.where(g, m, 0); L = loops(mm, lv)
        s0 = np.sign(area(max(L, key=lambda p: abs(area(p))))); H = [p for p in L if np.sign(area(p)) != s0 and abs(area(p)) > 1.5]
        cuts = []
        for a,b in sorted((p[:,1].min(), p[:,1].max()) for p in H)[::1]:
            if not any(a+.3 < c < b-.3 for c in cuts): cuts.append(None); cuts[-1] = int(round((a+b)/2))
        ys = [-1]+sorted(set(cuts))+[m.shape[0]]
        for a,b in zip(ys, ys[1:]):
            q = mm.copy(); q[:max(a,0)] = 0; q[b+1:] = 0
            for p in loops(q, lv):
                if np.sign(area(p)) != s0 or abs(area(p)) < small: continue
                p[:,1] = np.clip(p[:,1], a if a >= 0 else -9, b); p = rdp(p, tol)
                if len(p) >= 3: out.append(p)
    return out
def fill(p, shape):                                      # 輪廓裡面的格子（奇偶規則）
    H,W = shape; out = np.zeros(shape, bool); x0,y0 = p[:,0],p[:,1]; x1,y1 = np.roll(x0,-1),np.roll(y0,-1)
    for y in range(max(0,int(y0.min())), min(H-1,int(y0.max())+1)+1):
        c = (y0 <= y) != (y1 <= y)
        if c.any():
            xs = np.sort(x0[c]+(y-y0[c])/(y1[c]-y0[c])*(x1[c]-x0[c])); out[y] = np.searchsorted(xs, np.arange(W), side='right') % 2 == 1
    return out
def levels(P, shape):                                    # 一疊色塊各在第幾層：包在裡面的要比外面高，碰到邊的不能同一層；層數愈少愈好
    M = [fill(p, shape) for p in P]; L = []
    for i,m in enumerate(M):
        n = max(1, m.sum()); low = 0; no = set()
        for j in range(i):
            ov = (m & M[j]).sum()
            if ov: no.add(L[j]); low = max(low, L[j]) if ov > .5*n else low
        l = low+1
        while l in no: l += 1
        L.append(l)
    return L
def poster(im, k=9, up=4, tol=.9, most=60, small=60, seed=1, soft=.6):    # 一張圖 → [(層, 顏色, 輪廓)]；座標 0–1
    h,w,_ = im.shape; g = blur(im, soft); X = g.reshape(-1,3); r = np.random.RandomState(seed); C = X[r.choice(len(X), k, False)]
    for _ in range(25):
        d = ((X[:,None]-C[None])**2).sum(2); a = d.argmin(1); C = np.array([X[a==i].mean(0) if (a==i).any() else X[r.randint(len(X))] for i in range(k)])
    ind = np.stack([(a.reshape(h,w)==i)*1.0 for i in range(k)], 2)
    yy,xx = np.meshgrid((np.arange(h*up)+.5)/up-.5, (np.arange(w*up)+.5)/up-.5, indexing='ij'); xx=np.clip(xx,0,w-1.001); yy=np.clip(yy,0,h-1.001); i=xx.astype(int); j=yy.astype(int); u=(xx-i)[...,None]; v=(yy-j)[...,None]
    hi = (ind[j,i]*(1-u)+ind[j,i+1]*u)*(1-v)+(ind[j+1,i]*(1-u)+ind[j+1,i+1]*u)*v; hi = blur(hi, up*.45); lab = hi.argmax(2)
    L,n = comps(lab); sz = np.bincount(L.ravel(), minlength=n); order = [q for q in np.argsort(-sz) if sz[q] >= small][:most]
    lev = np.zeros(lab.shape, int); out = []
    big = g.repeat(up,0).repeat(up,1)
    for q in order:
        z = L == q; m = blur(z*1.0, 1.0); P = loops(m, .40)
        if not P: continue
        p = max(P, key=lambda e: abs(area(e))); y0,y1 = int(max(0,p[:,1].min())), int(min(lab.shape[0]-1, p[:,1].max())+1); x0,x1 = int(max(0,p[:,0].min())), int(min(lab.shape[1]-1,p[:,0].max())+1)
        col = np.median(big[z], 0); s = rdp(p, tol)
        if len(s) >= 3: out.append((col, s))
    return [(l, c, np.clip(q/np.array([w*up, h*up]), 0, 1)) for l,(c,q) in zip(levels([q for _,q in out], lab.shape), out)]
def pgm(path):
    b = open(path,'rb').read(); _,wh,_,d = b.split(b'\n',3); w,h = map(int, wh.split()); return np.frombuffer(d[:w*h],np.uint8).reshape(h,w)/255.0
