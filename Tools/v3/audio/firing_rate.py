import sys,numpy as np
from scipy.io import wavfile
f=sys.argv[1]; win=float(sys.argv[2])
sr,x=wavfile.read(f); x=x.astype(float)
if x.ndim>1: x=x.mean(1)
x/=32768
seg=int(sr*win); N=sr*8; fr=np.fft.rfftfreq(N,1/sr); out=[]
for s in range(0,len(x)-seg,seg//2):
    w=x[s:s+seg]*np.hanning(seg); X=np.abs(np.fft.rfft(w,n=N))
    best=None
    for c in np.arange(20,160,0.25):
        idx=(np.arange(1,7)*c/fr[1]).astype(int); sc=np.mean(np.log(X[idx]+1e-9))-np.mean(np.log(X[(np.arange(1,7)*c/fr[1]+c/2/fr[1]).astype(int)]+1e-9))
        if best is None or sc>best[0]: best=(sc,c)
    rms=20*np.log10(np.sqrt(np.mean(x[s:s+seg]**2))+1e-9)
    out.append(f"{s/sr:.1f}:{best[1]:.0f}({best[0]:.1f}){rms:.0f}")
print(' '.join(out))
