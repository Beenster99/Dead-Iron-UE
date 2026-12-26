from pathlib import Path
import sys,numpy as np,json
root=Path(__file__).resolve().parents[2]
for name in sys.argv[1:]:
 p=root/'Saved'/name
 samples=np.loadtxt(p/'system.csv',delimiter=',',usecols=(1,2,3),ndmin=2)
 print(name,'GPU samples',len(samples),'peak MiB',samples[:,1].max(),'shared samples',sum(samples[:,2]>1))
 results={}
 for v in ['shed','drive','rain','night']:
  f=p/('Stress_'+v+'.csv')

  if not f.exists():continue
  d=np.loadtxt(f,delimiter=',',ndmin=2)
  ms=d[:,1];t=d[:,0];vel=abs(d[:,7])
  yaw=np.abs((np.diff(d[:,5])+180)%360-180)
  distance=np.linalg.norm(np.diff(d[:,2:4],axis=0),axis=1)/100
  metrics=dict(frames=len(t),seconds=ms.sum()/1000,fps=1000/ms.mean(),low=1000/np.mean(np.sort(ms)[-max(1,len(ms)//100):]),p99=np.percentile(ms,99),worst=ms.max(),over=int(sum(ms>1000/60)),miss_pct=100*np.mean(ms>1000/60),over33=int(sum(ms>1000/30)),over100=int(sum(ms>100)),travel=np.sum(vel*ms/1000),moving=np.sum(ms[vel>.5])/1000,route=d[-1,8]-d[0,8],yawTotal=yaw.sum(),degrees_sec=yaw.sum()*1000/ms.sum(),game=d[:,9].mean(),render=d[:,10].mean(),gpu=d[:,11].mean())
  results[v]={k:round(float(x),2) for k,x in metrics.items()}
  print(v,results[v])
  print('worst frames (time,ms,game,render,gpu)',d[np.argsort(-ms)[:4]][:,[0,1,9,10,11]].round(1).tolist())
 (p/'measurements.json').write_text(json.dumps(results,indent=2))
