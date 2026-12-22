"""Generate a local review page from the two motion traces and Unreal captures."""
from pathlib import Path
from html import escape
import csv, json, re

project = Path(__file__).resolve().parents[2]
root = project / "Saved"
page = ['''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Dead Iron · Graphics integration</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;max-width:1190px;padding:4vw;background:#111616;color:#e9e7df;font:16px/1.55 system-ui}
h1,h2{line-height:1.15;letter-spacing:-.035em}h1{font-size:clamp(34px,5vw,64px);margin:16px 0}
h2{font-size:28px;margin:44px 0 14px}h3{margin:1em 0 .4em}small,nav{color:#e1b476;letter-spacing:.1em;text-transform:uppercase}
a{color:#91d9d4}p{max-width:84ch;color:#c4ccca}strong{color:#ffc17a}
table{white-space:nowrap;width:100%;font-variant-numeric:tabular-nums;border-collapse:collapse}th,td{text-align:right;padding:9px;border-bottom:1px solid #344143}
th{color:#a2b2b2;font-size:13px}th:first-child,td:first-child{text-align:left}
.scroll{overflow:auto}.pair{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,380px),1fr));gap:14px}
img{display:block;width:100%;height:auto;background:#242e30}figure{margin:0}figcaption{margin:5px 0;color:#bccac5}
button,select{background:#202a2c;padding:10px;font-size:16px;color:#fff;border:1px solid #536463}
article{border-top:1px solid #384546;padding-bottom:16px}article[hidden]{display:none}
</style><body><small>Dead Iron &nbsp; / &nbsp; Local graphics integration &nbsp; / &nbsp; 22 December 2026</small>
<h1>Epic at 4K</h1>
<p><strong>60 rendered FPS was not sustained.</strong> The 16.67 ms budget applies to every frame.
The tests ran offscreen in Unreal 5.8 Development on the RTX 4090. Frame generation was requested.
These timings measure rendered frames and cannot establish displayed FPS or input latency.</p>
<nav><a href="#fleet">Fleet</a> &nbsp; <a href="#shed">Shed lighting</a></nav>
<p>DLSS Quality with Ray Reconstruction, hardware Lumen, 200% draw distance, 90% brightness,
75% sharpness and 0.25× bloom. Dynamic resolution, camera shake, bob and motion blur were off.
The red wall material matches main byte for byte. The daylight adjustment blends out at night.</p>''']
runs = [('Fleet4K','Tarbert Ranger · initial'),('FleetScout4K','Lochaber Scout · intermediate')]
if (root/'FinalEpic/measurements.json').exists():
    runs.insert(0, ('FinalEpic','Tarbert Ranger · final build'))
for run, label in runs:
    folder=root/run
    metrics=json.loads((folder/'measurements.json').read_text())
    log=(folder/'run.log').read_text(errors='replace')
    metres=re.search(r'play: (\d+) m along the route in all',log)
    samples=list(csv.reader((folder/'system.csv').read_text().splitlines()))
    shared=sum(int(row[-1])>1 for row in samples)
    page.append(f'<h2>{label}</h2><div class="scroll"><table><tr><th>Test</th><th>FPS</th><th>Slowest 1% FPS</th><th>Over budget</th><th>Worst ms</th><th>GPU ms</th><th>Game ms</th><th>Render ms</th></tr>')
    for key,title in [('shed','Rapid turns'),('drive','Dry drive'),('rain','Day storm'),('night','Night storm')]:
        m=metrics[key]
        page.append(f'<tr><td><a href="{run}/Stress_{key}.csv">{title}</a></td>'+''.join(f'<td>{m[k]:.1f}'+('%' if k=='miss_pct' else '')+'</td>' for k in ('fps','low','miss_pct','worst','gpu','game','render'))+'</tr>')
    page.append(f'</table></div><p>{metres[1] if metres else "Unknown"} m of route progress. Camera rotation averaged {metrics["shed"]["degrees_sec"]:.0f}°/s. Another Unreal process was present in {shared} of {len(samples)} samples. <a href="{run}/run.log">Log</a> · <a href="{run}/measurements.json">Measurements</a></p>')
page.append('''<p>Each run covered 70 seconds of rapid turns, 100 seconds of dry driving and two 60-second storms. The first three seconds of each phase were excluded. The slowest 1% column uses the mean duration of that group. CPU and GPU times overlap. Initial dry route progress was 219.97 m for the Ranger and 299.96 m for the Scout. Both fell short of 300 m. Only the final run includes the daylight adjustment, rope flags and motorcycle refresh. The Scout and final Ranger runs included a change to wait for the list of fitted parts before loading upgrades. Contract spawns and run order also changed, so these tests cannot isolate its effect.</p>
<h2 id="fleet">Fleet inspection</h2><p>In-engine captures at 1920 × 1080. Open a picture for the original. These stills use the game's healthy vehicle setup. Damage depends on condition in play.</p>
<p>The earlier lighting switch compares the same cameras before and after daylight tuning. Each capture is a separate run. Timing and vehicle condition can vary slightly.</p><p>Five motorcycle models also received the shared finishes. The gallery covers the trucks and trailers.</p>
<p id="version">Showing the final daylight settings.</p>
<button id="exposure" hidden type="button">Show earlier lighting</button>
<label>Vehicle <select onchange="document.querySelectorAll('article').forEach(a=>a.hidden=this.value!==''&&a.id!==this.value)"><option value="">All vehicles</option>''')
kinds=sorted(json.loads((project/'Data/Vehicles/index.json').read_text())['kinds'])
names={k:escape(json.loads((project/f'Data/Vehicles/{k}/vehicle.json').read_text())['name'].split(':')[0]) for k in kinds}
page.extend(f'<option value="{k}">{names[k]}</option>' for k in kinds)
page.append('</select></label>')
def photo(path,title):
    if (root/path).exists():
        page.append(f'<figure><a href="{path}"><img loading="lazy" src="{path}" alt="{title}"></a><figcaption>{title}</figcaption></figure>')
for k in kinds:
    page.append(f'<article id="{k}"><h3>{names[k]}</h3><div class="pair">')
    photo(f'FleetCheck/{k}_game.png',names[k])
    photo(f'FleetCheck/{k}-cab_game.png','Driver’s eye')
    page.append('</div></article>')
page.append('''<h2 id="shed">Shed lighting</h2><p>960 × 540 diagnostic views. Path tracing uses 128 samples per pixel and eight bounces. Exposure, sky and fog can differ between renderers. Use these pairs to inspect indirect colour and shadow detail.</p>''')
for k in ('shed-from-yard','shed-inside-out'):
    page.append('<div class="pair">')
    photo(f'ShedCheck/{k}_game.png','Real-time Lumen')
    photo(f'ShedCheck/{k}_path.png','Path-traced reference')
    page.append('</div>')
if (root/'BeforeDay/FleetCheck').exists():
    page.append('''<script>
const change=document.getElementById("exposure")
change.hidden=false
let earlier=false
change.onclick=()=>{
 earlier=!earlier
 for(const a of document.querySelectorAll("figure a")){
  const src=a.getAttribute("href").replace(/^BeforeDay[/]/,"")
  if(src.includes("/sixty_game.png")) continue
  a.setAttribute("href",(earlier?"BeforeDay/":"")+src)
  a.querySelector("img").src=a.getAttribute("href")
 }
 change.textContent=earlier?"Show final lighting":"Show earlier lighting"
 document.getElementById("version").textContent=earlier?"Showing the earlier lighting. The Sixty keeps its final, wider framing.":"Showing the final daylight settings."
}
</script>''')
(root/'GraphicsReview.html').write_text('\n'.join(page)+'</body></html>',encoding='utf-8')
