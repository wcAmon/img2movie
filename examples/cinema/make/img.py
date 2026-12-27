# 讀圖、存圖（只用 numpy 和 ffmpeg）
import subprocess, numpy as np
def load(path, vf=None):
    p = subprocess.run(['ffprobe','-v','error','-show_entries','stream=width,height','-of','csv=p=0',path],capture_output=True,text=True).stdout.strip().split(',')
    w, h = int(p[0]), int(p[1]); c = ['ffmpeg','-v','error','-i',path] + (['-vf',vf] if vf else []) + ['-f','rawvideo','-pix_fmt','rgb24','-']
    b = subprocess.run(c,capture_output=True).stdout
    if vf: return np.frombuffer(b,np.uint8)
    return np.frombuffer(b,np.uint8).reshape(h,w,3).astype(np.float32)/255
def save(path, a):
    a = (np.clip(a,0,1)*255+.5).astype(np.uint8); h,w = a.shape[:2]
    subprocess.run(['ffmpeg','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s',f'{w}x{h}','-i','-',path],input=a.tobytes())
def sample(im, x, y):                                   # 雙線性取樣（像素中心）
    h,w = im.shape[:2]; x = np.clip(x-.5,0,w-1.001); y = np.clip(y-.5,0,h-1.001); i=x.astype(int); j=y.astype(int); a=(x-i)[...,None]; b=(y-j)[...,None]
    return (im[j,i]*(1-a)+im[j,i+1]*a)*(1-b)+(im[j+1,i]*(1-a)+im[j+1,i+1]*a)*b
