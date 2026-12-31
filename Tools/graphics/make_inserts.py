"""Scout fitting inserts, millimetres in the part's glTF frame. Keep all existing vertex streams intact."""
from pathlib import Path
import math,struct,json
from math import sin,cos,tau,sqrt
root=Path(__file__).resolve().parents[2]
out=root/'Saved'/'ScoutInserts'
out.mkdir(exist_ok=True)
parts=root/'Data/Vehicles/scout/parts'
def sub(a,b):return [x-y for x,y in zip(a,b)]
def cross(a,b):return [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]
def face(tag,*points):
 a,b,c=points[:3]
 v=cross(sub(b,a),sub(c,a))
 length=sqrt(sum(x*x for x in v))
 assert length>1e-8
 norm=tuple(x/length for x in v)
 axes=sorted(range(3),key=lambda k:abs(norm[k]))[:2]
 verts,inds=extra.setdefault(tag,([],[]))
 start=len(verts)
 for p in points:
  xyz=tuple(x/1000 for x in p)
  verts.append((xyz,norm,tuple(xyz[k] for k in axes)))
 for i in range(1,len(points)-1):inds.extend((start,start+i,start+i+1))
def orient(x,y,z,side):
 if side==5:return (-x,y,-z)
 if side==3:return (-x,.98058*y+.196116*z,.196116*y-.98058*z)
 if side==4:return (-x,.71*y+.7042*z,.7042*y-.71*z)
 if side==2:return (x,z,-y)
 return (side*z,y,-side*x) if side else (x,y,z)
def ring(tag,centre,r0,r1,depth,side=0,n=20,bevel=.4):
 # Turned front lip with distinct highlight bevel and inner wall.
 b=min(bevel,depth*.45,(r1-r0)*.4)
 profile=[(r1,0),(r1,depth-b),(r1-b,depth),(r0+b,depth),(r0,depth-b),(r0,0)]
 def p(r,z,i):
  a=tau*i/n
  return tuple(t+u for t,u in zip(centre,orient(r*cos(a),r*sin(a),z,side)))
 for i in range(n):
  for (r,z),(s,w) in zip(profile,profile[1:]):
   face(tag,p(r,z,i),p(r,z,i+1),p(s,w,i+1),p(s,w,i))
def block(tag,centre,x,y,z,side=0,a=0):
 def p(i,j,k):
  u,v=i*x/2,j*y/2
  return tuple(t+r for t,r in zip(centre,orient(u*cos(a)-v*sin(a),u*sin(a)+v*cos(a),k*z/2,side)))
 P=[p(i,j,k) for k in (-1,1) for j in (-1,1) for i in (-1,1)]
 for ix in ((4,5,7,6),(0,2,3,1),(0,1,5,4),(2,6,7,3),(1,3,7,5),(0,4,6,2)):
  face(tag,*(P[i] for i in ix))
def screw(tag,dark,x,y,z,s=1):
 ring(tag,(x,y,z),.35*s,4.5*s,2.0*s,n=10)
 block(dark,(x,y,z+2*s),5.6*s,1.1*s,.42*s,a=.43)
# Cabin hardware. Separate primitives use their parent's non-paintable tags.
def welt(tag,c,axis,length,r):
 u=(axis+1)%3;v=(axis+2)%3
 def pt(i,d):
  p=list(c);p[axis]+=d*length/2;p[u]+=r*cos(i*tau/8);p[v]+=r*sin(i*tau/8);return p
 for i in range(8):
  face(tag,pt(i,-1),pt(i+1,-1),pt(i+1,1),pt(i,1))
 for i in range(1,7):
  face(tag,pt(0,-1),pt(i+1,-1),pt(i,-1));face(tag,pt(0,1),pt(i,1),pt(i+1,1))
def cabin(name):
 if name=='screenFrame':
  # Inside glazing beads and fastener caps stay within the existing frame.
  for s in (-1,1):
   for y in (-445,-35):welt('rubber',(372.5*s,y,-22),0,683,2.75)
   for x in (29,716):welt('rubber',(x*s,-240,-22),1,406,2.75)
   for y in (-60,-237,-414):
    ring('rubber',(747*s,y,-43),.45,6.4,4.0,5,n=12,bevel=1.5)
   for x in (88,658):
    block('rubber',(x*s,-14,-43),33,15,3,5)
    for dx in (-10,10):
     ring('rubber',(x*s+dx,-14,-44),.4,4.3,2.8,5,n=10)
  welt('rubber',(0,-239,-40),1,413,3.6)
  for y in (-55,-238,-421):
   for x in (-14,14):ring('rubber',(x,y,-39),.45,5.1,3.7,5,n=10)
 if name.startswith('door'):
  s=1 if name.endswith('L') else -1
  # Edge binding, press studs and the door pull's ribbed grip.
  for z in (-810,-58):welt('rubber',(-81*s,950,z),1,438,3.8)
  for y in (731,1169):welt('rubber',(-81*s,y,-434),2,752,3.8)
  for z in (-794,-74,-434):
   for y in (740,1160):
    ring('raw_steel',(-80.7*s,y,z),4.3,8.3,2.5,-s,10)
    block('rubber',(-82.55*s,y,z),6.2,1.4,.6,-s,.46)
  for z in (-561,-313):
   block('rubber',(-82*s,1100,z),42,50,4,-s)
   for y in (1084,1116):
    ring('raw_steel',(-83.5*s,y,z),.6,5.7,2.5,-s,10)
    block('rubber',(-86*s,y,z),6,1.3,.5,-s,.3)
  block('rubber',(-116*s,1100,-437),174,22,22,-s)
  for j in range(-8,9):welt('rubber',(-126.7*s,1100,-437+9*j),1,20,1.7)
  # Shallow document pocket with a folded hem, dividers and retaining tabs.
  block('canvas',(-101*s,852,-422),444,156,4,-s)
  for z in (-642,-202,-330):
   block('canvas',(-91*s,852,z),6,156,22,-s)
   welt('rubber',(-103*s,852,z),1,156,2.4)
  block('canvas',(-91*s,775,-422),444,5,22,-s)
  for y in (775,928):welt('rubber',(-103*s,y,-422),2,444,3.2)
  for z in (-576,-262):
   block('rubber',(-104*s,906,z),22,44,3.2,-s)
   ring('raw_steel',(-105*s,896,z),.55,6.4,2.6,-s,10)
  for j in range(36):
   block('canvas',(-103.4*s,918,-631+12*j),7,1.7,1.4,-s)
 elif name=='fixed':
  for x,y,top in ((380,980,1470),(-500,1040,1513)):
   # Bound edges and stitched seams on the seat cushions and backrests.
   for sign in (-1,1):
    welt('rubber',(x+sign*199,y-12,-340),2,458,4.1)
    welt('rubber',(x+sign*199,(top+y+24)/2,-614),1,top-y-24,4.1)
   for z in (-111,-570):welt('rubber',(x,y-12,z),0,400,4.1)
   for yy in (top-10,y+30):welt('rubber',(x,yy,-614),0,400,4.1)
   for i in range(3):
    welt('canvas',(x,y-10,-225-115*i),0,390,4.6)
    welt('canvas',(x,y+30+(top-y-40)/4*(i+1),-611),0,390,4.6)
   # Paired seams follow the raised panels without spanning the gaps.
   for k in range(4):
    for sign in (-1,1):
     xx=x+sign*179
     for j in range(6):
      block('canvas',(xx-sign*4,y+.33,-206-115*k+15*j),1.7,1.2,8)
      block('canvas',(xx-sign*4,y+48+k*((top-y-40)/4)+14*j,-601.8),1.7,8,1.1)
     welt('canvas',(xx,y-.35,-167.5-115*k),2,96,1.6)
     h=(top-y-40)/4
     welt('canvas',(xx,y+30+h*(k+.5),-602.4),1,h-20,1.6)
   for sign in (-1,1):
    ring('raw_steel',(x+sign*159,y-50,-102),1,9,4,n=10)
    block('rubber',(x+sign*159,y-50,-98),10,1.7,.55,a=.48)
  for sign in (-1,1):
   # Bound rear bench edges, segmented cushion seams.
   for x_ in (470,760):welt('rubber',(sign*x_,1007,-1130),2,1196,4)
   for z_ in (-830,-1130,-1430):welt('canvas',(sign*615,1010,z_),0,284,4.6)
   welt('rubber',(sign*790,1215,-1130),2,1120,4.5)
   # Retaining buttons and raised side lips on the existing floor mats.
   for off in (-150,150):
    welt('rubber',(580*sign+off,665,110),2,362,4.5)
    for z in (-73,287):ring('raw_steel',(580*sign+off,665,z),1,8,4,2,10)
  # Three pleats on the short gear lever gaiter.
  for k in range(3):
   ring('rubber',(80,759+18*k,170),39-6*k,56-5*k,10,2,n=16,bevel=3)
 elif name=='fixtures':
  # Front normal of tilted dashboard and horn button. Keep added metal outside live dial faces.
  for x,y,z,r in ((5,1160.4,400.1,55),(-100,1150.6,398.1,36),(-185,1150.6,398.1,36),(-270,1150.6,398.1,36),(-355,1150.6,398.1,36)):
   def pos(u,v,d):return (x-u,y+.98058*v+.196116*d,z+.196116*v-.98058*d)
   ring('black_metal',pos(0,0,1),r+3,r+6.2,6,3,n=32)
   ring('bakelite',pos(0,0,10.35),r+1.0,r+3.2,1.6,3,n=32)
   for j in range(4):
    a=tau*(j+.5)/4
    u,v=(r+2)*cos(a),(r+2)*sin(a)
    ring('raw_steel',pos(u,v,11.4),.25,1.85,1.35,3,n=8)
    block('black_metal',pos(u,v,12.8),2.6,.6,.35,3,.44)
  for xx in (-455,105):
   for yy in (1092,1226):
    zz=386.11+.2027*(yy-1075.3)
    ring('raw_steel',(xx,yy,zz+1),.6,5.5,4,3,n=12)
    block('black_metal',(xx,yy+.63,zz-3),7,1.25,.6,3,-.5)
  # Thin bright horn ring with an inset centre and three bolt heads.
  ring('chrome',(380,1208.4,91.4),22,25.2,4,4,n=28)
  for j in range(3):
   a=tau*j/3
   ring('raw_steel',(380+30*cos(a),1205.5+21*sin(a),94.4+21*sin(a)),.3,3.1,2.3,4,n=10)

def details(name):
 s=1 if name.endswith('L') else -1
 if name.startswith('door'):
  # Washer seats on the existing 10 mm bolt heads and steel hinge knuckles.
  for y in (870,1150):
   for dy in (-15,15):
    for z in (-34,-4):
     ring('chrome',(-10.4*s,y+dy,z),5.2,9,2.2,s,12)
   for dy in (-12,9):
    ring('raw_steel',(-4.5*s,y+dy,32),7.2,9.0,3,2,14)
   ring('chrome',(-4.5*s,y+29.6,32),3.4,6.7,2.7,2,12)
  ring('rubber',(-12*s,1115,-679),13.1,16.6,2.6,s)
  ring('chrome',(-10.3*s,1115,-679),9.1,11.2,2.0,s)
  for y in (1101,1129):
   for z in (-816,-706):
    block('rubber',(-8.85*s,y,z),4.6,.92,.45,s,.55)
  # Slim rubber escutcheon under each end of the pull.
  for z in (-804,-724):
   block('rubber',(-9.45*s,1115,z),16.5,18,1.9,s)
  # Window latch pad with three raised grip ribs on the sliding pane.
  block('rubber',(-51.8*s,1415,-467),23,48,9,s)
  for i in (-1,0,1):block('raw_steel',(-46.8*s,1415+10*i,-467),18,3,2.5,s)
 elif name.startswith('lamp'):
  ring('rubber',(0,0,-19),82,87.3,12,n=48,bevel=1.0)
  ring('chrome',(0,0,-20),80.7,82.7,8.1,n=48)
  for k in range(3):
   a=tau*k/3+tau/4
   x,y=97*cos(a),97*sin(a)
   ring('rubber',(x,y,-4.6),2.4,5.8,1.55,n=12)
   screw('raw_steel','rubber',x,y,-3.7)
 elif name.startswith('wing'):
  for y in (-220,-100):
   ring('rubber',(-80*s,y,632.2),28.8,31.3,3.4,n=28)
   for d in (-1,1):screw('raw_steel','rubber',-80*s+35*d,y,634.3,.72)
 elif name=='grille':
  # Thin vitreous enamel badge, integral chromed rim and raised lettering.
  block('black_metal',(0,114,-5.7),116,20,1.9)
  font={'S':(31,16,16,31,1,1,31),'C':(15,16,16,16,16,16,15),'O':(14,17,17,17,17,17,14),'U':(17,17,17,17,17,17,14),'T':(31,4,4,4,4,4,4)}
  for j,ch in enumerate('SCOUT'):
   for i,row in enumerate(font[ch]):
    for k in range(5):
     if row & (16>>k):
      block('chrome',((j-2)*17+(k-2)*2.52,114+(3-i)*2.16,-4.38),2.51,2.15,1.12)
  for s in (-1,1):
   screw('chrome','black_metal',s*51,114,-5,.62)
   for y in (-235,-95,45):
    ring('black_metal',(s*227,y,3.5),2.4,7.2,1.8,n=12)
    screw('chrome','black_metal',s*227,y,4.65,1.15)
  # Rolled beading along the inside of the painted surround.
  for s in (-1,1):
   block('black_metal',(s*210,-95,2),4.5,350,4.8)
  for y in (-270,80):block('black_metal',(0,y,2),420,4.5,4.8)
def save(name):
 data=(parts/(name+'.glb')).read_bytes()
 size=struct.unpack_from('<I',data,12)[0]
 g=json.loads(data[20:20+size]); buf=data[28+size:]
 streams=[buf[v.get('byteOffset',0):v.get('byteOffset',0)+v['byteLength']] for v in g['bufferViews']]
 count=0
 for p in g['meshes'][0]['primitives']:
  tag=g['materials'][p['material']]['name']
  if tag not in extra:continue
  verts,inds=extra.pop(tag); count+=len(inds)//3
  base=g['accessors'][p['attributes']['POSITION']]['count']
  for key,index in list(p['attributes'].items())+[('INDEX',p['indices'])]:
   acc=g['accessors'][index]; vid=acc['bufferView']; orig=streams[vid]
   assert acc.get('byteOffset',0)==0 and 'byteStride' not in g['bufferViews'][vid]
   if key=='INDEX':
    fmt={5123:'H',5125:'I'}[acc['componentType']]
    add=struct.pack('<'+str(len(inds))+fmt,*(base+i for i in inds))
    if 'max' in acc:acc['max']=[base+max(inds)]
    acc['count']+=len(inds)
   else:
    assert acc['count']==base
    if key in ('POSITION','NORMAL','TEXCOORD_0'):
     k=('POSITION','NORMAL','TEXCOORD_0').index(key)
     vals=[v[k] for v in verts]
     add=b''.join(struct.pack('<'+'f'*len(v),*v) for v in vals)
     for key2,fn in [('min',min),('max',max)]:
      if key2 in acc:acc[key2]=[fn(col) for col in zip(acc[key2],*vals)]
    else:
     # Non-paintable inserts only. The original UV3 packing and rust boxes never move.
     assert tag in ('canvas','bakelite','chrome','rubber','raw_steel','black_metal')
     add=orig[:len(orig)//base]*len(verts)
    acc['count']+=len(verts)
   streams[vid]=orig+add
 assert not extra, extra.keys()
 output=bytearray()
 for v,stream in zip(g['bufferViews'],streams):
  v.update(byteOffset=len(output),byteLength=len(stream)); output.extend(stream);output.extend(bytes(-len(output)%4))
 g['buffers'][0]['byteLength']=len(output)
 j=json.dumps(g,separators=(',',':')).encode();j+=b' '*(-len(j)%4)
 (out/(name+'.glb')).write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(j)+len(output),len(j),b'JSON')+j+struct.pack('<I4s',len(output),b'BIN\0')+output)
 print(name,count)
# (The Series 3 remodel's grille and headlamps carry their own bezels and nameplate, and the lamps moved out to
# the wings: the fittings drawn for the old ones would hang in the air. ue_scout.py takes every glb here.)
for old in out.glob('*.glb'):old.unlink()
for name in ('screenFrame','fixed','fixtures','doorL','doorR','wingL','wingR'):
 extra={}
 details(name);cabin(name);save(name)
