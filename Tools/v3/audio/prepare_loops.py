import sys,os,numpy as np,json
from scipy.io import wavfile
src=sys.argv[1]; out=sys.argv[2]
SR=48000
def load(n):
    sr,x=wavfile.read(n if os.path.isabs(n) else os.path.join(src,n)); x=x.astype(float)/32768
    if x.ndim>1: x=x.mean(1)
    assert sr==SR; return x
def loop(x,a,b,xf=0.06):
    s=x[int(a*SR):int(b*SR)].copy()
    # pick end point near b whose following samples best match the start (cross-correlation over 30 ms)
    L=len(s); m=int(0.03*SR); head=s[:m]; best=None
    for e in range(L-int(0.15*SR), L-m):
        c=np.dot(s[e:e+m],head)/(np.linalg.norm(s[e:e+m])*np.linalg.norm(head)+1e-9)
        if best is None or c>best[0]: best=(c,e)
    e=best[1]; n=int(xf*SR)
    body=s[:e].copy()
    # wrap crossfade: blend the tail (before e) into the head so the loop seam is continuous
    t=np.linspace(0,1,n); fade_in=np.sin(t*np.pi/2); fade_out=np.cos(t*np.pi/2)
    body[:n]=body[:n]*fade_in+s[e:e+n]*fade_out if e+n<=L else body[:n]
    body=body[:e]
    rms=np.sqrt(np.mean(body**2)); body*=10**(-20/20)/rms  # -20 dBFS RMS, headroom kept
    return body,best[0]
anchors=[("idle","Close-mic_recording__#1-1796656628571.wav",2.0,12.0,780,"high: 39 Hz firing steady over 15 s"),
         ("mid","Authentic_close-mic__#3-1796656576832.wav",8.0,11.0,1230,"good: 61-62 Hz firing steady 8-11 s"),
         ("high",sys.argv[3],5.0,14.0,1640,"good: new ElevenLabs take, 82 Hz firing steady 5-14 s")]
meta=[]
L={}
for name,f,a,b,rpm,conf in anchors:
    y,c=loop(load(f),a,b); L[name]=(y,rpm)
    wavfile.write(os.path.join(out,f"v3_engine_{name}_{rpm}rpm.wav"),SR,(np.clip(y,-1,1)*32767).astype(np.int16))
    meta.append({"loop":name,"source":f,"from_s":a,"to_s":b,"anchor_rpm":rpm,"confidence":conf,"seam_match":round(float(c),3),"seconds":round(len(y)/SR,2)})
json.dump(meta,open(os.path.join(out,"loops.json"),"w"),indent=1)
# Offline preview of the planned MetaSound bed: equal-power crossfade between adjacent anchors, each loop
# played at rate rpm/anchor (as a Wave Player's pitch does), rpm smoothed 100 ms.
def render(curve,secs):
    n=int(secs*SR); t=np.arange(n)/SR; rpm=np.interp(t,curve[0],curve[1])
    a=np.exp(-1/(0.1*SR)); 
    sm=np.empty(n); v=rpm[0]
    for i in range(n): v=a*v+(1-a)*rpm[i]; sm[i]=v
    names=["idle","mid","high"]; rp=[L[k][1] for k in names]; out=np.zeros(n)
    for k,nm in enumerate(names):
        y,anc=L[nm]
        rng=np.random.default_rng(7+k)
        wob=np.interp(t,np.arange(0,secs+1,0.7),rng.normal(0,1,len(np.arange(0,secs+1,0.7))))
        wander=1+0.004*wob*np.clip((sm-1300)/600,0,1)
        rate=sm/anc*wander; pos=np.cumsum(rate)
        def head(off):
            idx=(pos+off)%len(y); i0=idx.astype(int); fr=idx-i0
            return y[i0]*(1-fr)+y[(i0+1)%len(y)]*fr
        mix=0.5+0.5*np.sin(np.interp(t,np.arange(0,secs+3,2.3),rng.uniform(-1.4,1.4,len(np.arange(0,secs+3,2.3)))))
        s=head(0)*np.cos(mix*np.pi/2)+head(len(y)*0.5)*np.sin(mix*np.pi/2)
        g=np.zeros(n)
        if k>0:
            lo=rp[k-1]; tt=np.clip((sm-lo)/(anc-lo),0,1); g+=np.where(sm<anc,np.sin(tt*np.pi/2),0)
        if k<len(names)-1:
            hi=rp[k+1]; tt=np.clip((sm-anc)/(hi-anc),0,1); g+=np.where(sm>=anc,np.cos(tt*np.pi/2),0)
        else: g+=np.where(sm>=anc,1,0)
        if k==0: g=np.where(sm<anc,1,g)
        out+=s*g
    return np.clip(out,-1,1)
sweep=render(([0,3,9,12,15,17,20],[560,560,2400,2400,1200,560,560]),20)
wavfile.write(os.path.join(out,"preview_rev_sweep_560_2400.wav"),SR,(sweep*32767).astype(np.int16))
hold=render(([0,2,4,19,21,23],[560,560,2400,2400,560,560]),23)
wavfile.write(os.path.join(out,"preview_held_full_revs.wav"),SR,(hold*32767).astype(np.int16))
blip=render(([0,2,2.6,4,5,5.6,7,8],[560,560,1800,700,560,1500,600,560]),8)
wavfile.write(os.path.join(out,"preview_throttle_blips.wav"),SR,(blip*32767).astype(np.int16))
print(json.dumps(meta,indent=1))
