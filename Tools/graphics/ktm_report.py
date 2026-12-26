from pathlib import Path
import numpy as np
import re

root = Path(__file__).resolve().parents[2]/"Saved"
final = sorted(root.glob("KTM_Quality_*/BikeRide.csv"))[-1].parent.name
runs = [('KTMBase','Original Quality','#fa9576'), (final,'Updated Quality','#80e6bf'), ('KTMBalanced','Balanced','#8fbdff'), ('KTMPerf','Performance','#efd173')]
rows, lines, labels = [],[],[]
stats=[]
for folder,label,col in runs:
    d=np.loadtxt(root/folder/'BikeRide.csv',delimiter=',')
    log=(root/folder/'run.log').read_text(errors='replace')
    assert d[-1,0]>=70 and re.search(r'KTM t 70\..*first 0',log)
    assert 'r.ViewDistanceScale = "2"' in log
    a=d[d[:,0]>=5]
    ms=a[:,1]
    pos=14 if d.shape[1]==17 else 7
    distance=np.linalg.norm(np.diff(a[:,pos:pos+2],axis=0),axis=1).sum()/100
    fps=1000/ms.mean()
    slow=1000/np.sort(ms)[-max(1,len(ms)//100):].mean()
    end=1000/a[a[:,0]>=65,1].mean()
    vals=[fps,end,slow,ms.max(),a[:,3].mean(),a[:,5].mean(),distance]
    stats.append([label,*vals,int(sum(ms>100))])
    cells=''.join(f'<td>{x:.1f}</td>' for x in vals)
    rows.append(f'<tr><td><a style="color:{col}" href="{folder}/BikeRide.csv">{label}</a></td>{cells}<td>{sum(ms>100)}</td></tr>')
    points=[]
    for i in range(13):
        z=a[(a[:,0]>=5+i*5)&(a[:,0]<(10+i*5 if i<12 else 71))]
        v=1000/z[:,1].mean()
        x,y=64+i*70,285-v*4
        points.append(f'{x},{y:.2f}')
        labels.append(f'<circle cx="{x}" cy="{y:.2f}" r="5" fill="{col}"><title>{label} · {5+i*5}–{10+i*5}s · {v:.1f} FPS</title></circle>')
    lines.append(f'<polyline fill="none" stroke="{col}" stroke-width="3" points="{" ".join(points)}"/>')
grid=''.join(f'<path d="M48 {285-v*4}H925" stroke="#425052"/><text x="10" y="{290-v*4}">{v}</text>' for v in (0,15,30,45,60))
ticks=''.join(f'<text x="{51+i*70}" y="312">{10+5*i}s</text>' for i in range(13))
html=f"""<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Dead Iron · KTM ride</title><style>
body{{background:#101618;color:#e5edeb;max-width:1090px;margin:4vh auto;padding:0 3vw;font:16px/1.55 system-ui}}
h1{{font-size:clamp(30px,5vw,58px);line-height:1.12;margin:.3em 0;letter-spacing:-.04em}}
small,strong{{color:#80e6bf}}p{{max-width:88ch;color:#c4cfce}}a{{color:#8fbdff}}div{{overflow:auto}}
table{{width:100%;border-collapse:collapse;white-space:nowrap;font-variant-numeric:tabular-nums}}
th,td{{padding:9px 6px;text-align:right;border-bottom:1px solid #364245}}th{{font-size:13px;color:#adbcb9}}td:first-child,th:first-child{{text-align:left}}
svg{{width:100%;background:#162024;border-radius:10px}}text{{fill:#c7d3d3;font-size:14px}}
</style><body><small>DEAD IRON &nbsp; / &nbsp; 22 DECEMBER 2026 &nbsp; / &nbsp; GRAPHICS INTEGRATION</small>
<h1>40 mph on the KTM</h1>
<p>4K Epic · RTX 4090 · third person · fair weather · 11 am · draw distance 200% · hardware Lumen and DLSS Ray Reconstruction</p>
<p>The last five seconds improved from <b>{stats[0][2]:.1f}</b> to <strong>{stats[1][2]:.1f} rendered FPS</strong> on Quality. The game now keeps existing plant layers, calculates ground placement on workers and reuses empty components. No mode held every frame under 16.67 ms.</p>
<h2>Rendered FPS by five-second interval</h2>
<svg viewBox="0 0 950 335" role="img" aria-label="Rendered frames per second during each five-second interval">{grid}{ticks}{''.join(lines)}{''.join(labels)}</svg>
<div><table><tr><th>Mode · raw CSV</th><th>FPS</th><th>Last 5s</th><th>Slowest 1%</th><th>Worst ms</th><th>Game ms</th><th>GPU ms</th><th>Metres</th><th>Over 100 ms</th></tr>{''.join(rows)}</table></div>
<p>All rides started on the same Estate road. The first five seconds of acceleration are excluded. The bike covered less ground before the fix, so the final intervals show different locations. Slowest 1% uses the mean duration of the slowest frames. Game thread and GPU times overlap.</p>
<p>These are offscreen Unreal 5.8 Development runs from the integration branch based on build 45. Frame generation was requested. Displayed FPS and latency require a screen measurement. Balanced and Performance reduce input resolution. The trial stays on Quality. The updated Quality run includes the terrain material usage fix.</p>
<p>Use <strong>Dead Iron - Full Game Graphics Trial</strong> on the desktop. The older Scout lighting shortcuts and the packaged 0.22.0 release do not include this patch.</p>
</body></html>"""
(root/'KTM.html').write_text(html,encoding='utf8')
for row in stats:
    print(row[0],*[round(float(x),2) for x in row[1:]])
