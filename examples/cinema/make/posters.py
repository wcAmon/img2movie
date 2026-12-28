# 售票亭的價目表和兩塊小招牌的字：有顏色的平面，寫成 posters.glb，每塊一個節點，原點在中心，正面朝 +Z（牆上的海報在 pictures.py）
import sys, json, struct, os; import numpy as np
from trace import *
HERE = os.path.dirname(os.path.abspath(__file__)); TMP = os.path.join(HERE, 'glyphs')
STEP = 0.0045                                            # 每一層疊高多少（公尺）。網頁版的座標只準到 2 公釐：兩層各差一點點，疊高不到 4 公釐就會有一半被下面那層吃掉
def earcut(p):                                           # 沒有洞的多邊形切成三角形
    n = len(p); ix = list(range(n)); 
    if area(p) < 0: ix.reverse()
    out = []; guard = 0
    cr = lambda a,b,c: (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    while len(ix) > 3 and guard < 20000:
        m = len(ix); best = None
        for k in range(m):
            guard += 1; i,j,l = ix[k-1],ix[k],ix[(k+1)%m]; a,b,c = p[i],p[j],p[l]
            if cr(a,b,c) <= 1e-12: continue
            if any(q not in (i,j,l) and cr(a,b,p[q])>=0 and cr(b,c,p[q])>=0 and cr(c,a,p[q])>=0 for q in ix): continue
            best = k; break
        if best is None: best = min(range(m), key=lambda k: abs(cr(p[ix[k-1]],p[ix[k]],p[ix[(k+1)%m]])))
        else: out.append((ix[best-1],ix[best],ix[(best+1)%m]))
        ix.pop(best)
    if len(ix) == 3: out.append(tuple(ix))
    return out
lin = lambda c: np.where(np.asarray(c)<=.04045, np.asarray(c)/12.92, ((np.asarray(c)+.055)/1.055)**2.4)
class Sheet:
    def __init__(s, w, h): s.w,s.h=w,h; s.v=[]; s.c=[]; s.t=[]; s.top=0
    def poly(s, p, col, lv):                             # p：0–1，左上角是 (0,0)
        p = np.asarray(p,float); q = np.stack([(p[:,0]-.5)*s.w, (.5-p[:,1])*s.h], 1); b = len(s.v); s.v += [(x,y,lv*STEP) for x,y in q]; s.c += [tuple(lin(col))]*len(q); s.t += [(b+i,b+j,b+k) for i,j,k in earcut(q)]; s.top=max(s.top,lv)
    def rect(s, x0,y0,x1,y1, col, lv): s.poly([(x0,y0),(x1,y0),(x1,y1),(x0,y1)], col, lv)
    def text(s, name, box, col, lv, tol=.5, arc=0):             # 字：高度撐滿 box，左右置中
        m = pgm(os.path.join(TMP,name)); j,i = np.nonzero(m>.5); a = np.array([i.min(),j.min()]); b = np.array([i.max()+1,j.max()+1]); x0,y0,x1,y1 = box
        k = min((y1-y0)*s.h/(b[1]-a[1]), (x1-x0)*s.w/(b[0]-a[0])); cx,cy = (x0+x1)/2,(y0+y1)/2
        for p in glyphs(m, tol):
            q = (p+.5-(a+b)/2)*k
            if arc: t = q[:,0]/arc; q = np.stack([(arc-q[:,1])*np.sin(t), arc-(arc-q[:,1])*np.cos(t)],1)          # 彎成弧形
            s.poly(np.stack([cx+q[:,0]/s.w, cy+q[:,1]/s.h],1), col, lv)
def glb(path, sheets):
    J = {"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[]}],"nodes":[],"meshes":[],"materials":[{"name":"paper","pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1],"metallicFactor":0,"roughnessFactor":.7}}],"accessors":[],"bufferViews":[],"buffers":[]}; B = bytearray()
    def acc(a, ty, ct, tgt, mm=False):
        while len(B)%4: B.append(0)
        J["bufferViews"].append({"buffer":0,"byteOffset":len(B),"byteLength":a.nbytes,"target":tgt}); B.extend(a.tobytes()); d={"bufferView":len(J["bufferViews"])-1,"componentType":ct,"count":len(a),"type":ty}
        if mm: d["min"]=a.min(0).tolist(); d["max"]=a.max(0).tolist()
        J["accessors"].append(d); return len(J["accessors"])-1
    for n,s in sheets.items():
        v=np.array(s.v,np.float32); c=np.array(s.c,np.float32); t=np.array(s.t,np.uint32).reshape(-1,1); no=np.tile(np.array([0,0,1],np.float32),(len(v),1))
        J["meshes"].append({"name":n,"primitives":[{"attributes":{"POSITION":acc(v,"VEC3",5126,34962,True),"NORMAL":acc(no,"VEC3",5126,34962),"COLOR_0":acc(c,"VEC3",5126,34962)},"indices":acc(t.ravel(),"SCALAR",5125,34963),"material":0}]}); J["nodes"].append({"name":n,"mesh":len(J["meshes"])-1}); J["scenes"][0]["nodes"].append(len(J["nodes"])-1); print(' ',n,len(v),'點',len(t)//3,'三角形',s.top,'層')
    while len(B)%4: B.append(0)
    J["buffers"].append({"byteLength":len(B)}); j=json.dumps(J,ensure_ascii=False).encode(); j+=b' '*(-len(j)%4)
    open(path,'wb').write(struct.pack('<III',0x46546C67,2,12+8+len(j)+8+len(B))+struct.pack('<II',len(j),0x4E4F534A)+j+struct.pack('<II',len(B),0x004E4942)+bytes(B))
def main(out):
    S = {}
    p = S["price"] = Sheet(.16,.23); p.rect(0,0,1,1,(.95,.92,.84),0)
    for i in range(5): p.rect(.14+i*.15,.10,.25+i*.15,.17,(.72,.25,.2),1)
    for i,b in enumerate((.86,.7,.8,.62,.84,.74)): p.rect(.14,.28+i*.105,b,.31+i*.105,(.28,.25,.24),1)
    p = S["sign1"] = Sheet(.60,.105); p.text('s1.pgm',(0,0,1,1),(.40,.085,.125),0)                    # 招牌上的小字：沒有厚度的平面，立體的筆畫打包時會少掉直的
    p = S["sign2"] = Sheet(.40,.062); p.text('s2.pgm',(0,0,1,1),(.40,.085,.125),0,arc=.52)
    glb(out,S)
if __name__=='__main__': main(sys.argv[1] if len(sys.argv)>1 else os.path.join(HERE,'../posters.glb'))
