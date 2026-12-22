"""One-off survey authoring. Runtime uses only the checked-in JSON, in metres."""
import math,json,itertools
from pathlib import Path
from shapely.geometry import Polygon, LineString, Point, box, MultiPolygon
from shapely.ops import unary_union,nearest_points,substring
from shapely import affinity,STRtree,constrained_delaunay_triangles
from collections import Counter
src=Path('reference/atlas/thalassa.py').read_text()
exec(src[src.index('LAND='):src.index('def tf')])
exec(src[src.index('HW='):src.index('for n,(g,c,rot')])
def xy(p):return [round(t,3) for t in p]
def coords(l):return list(map(xy,l.coords))
def lines(g):
 if g.is_empty:return []
 if hasattr(g,'geoms'):return sum([lines(p) for p in g.geoms],[])
 return [g] if g.geom_type=='LineString' else []
def tile(x,y):return chr(65+min(4,int(x//1000)))+str(1+min(4,int(y//1000)))
def frame(x,y,w,d,a):return affinity.rotate(box(x-w/2,y-d/2,x+w/2,y+d/2),a)
def offset(x,y,a,u,v):
 c=math.cos(math.radians(a));s=math.sin(math.radians(a))
 return xy((x+c*u-s*v,y+s*u+c*v))
def heights(x,y):
 return round(sum(h*max(0,1-((x-i)/w)**2-((y-j)/d)**2)**2 for i,j,w,d,h in hills),2)
hills=[[820,2850,535,610,35],[3160,2690,600,580,53],[3880,2100,590,800,60],[3070,1920,540,450,27]]
ids='PA CC HA NA HG ST FU DC GB'.split()
D['Greenbelt']=(Polygon(list(WALL.coords)+[(5000,5000),(5000,150)]),(0,0,0),0,140,None,None,.4)
# Break the drowned grid along the surviving causeways and lagoon contours.
g,co,*rem=D['Drowned Coast']
g=g.intersection(Polygon([(380,480),(520,330),(700,510),(960,590),(1230,285),(1610,230),(1850,390),(2030,490),(1980,880),(1480,1530),(1260,1970),(500,1630),(965,1290),(830,1040),(510,1170)]))
D['Drowned Coast']=(g,co,*rem)
districts={k:dict(name=n,polygon=coords(g.exterior),angle=a,pitch=b or dict(HG=109,DC=94,PA=170,NA=140)[k]) for k,(n,(g,col,a,b,*_)) in zip(ids,D.items())}
river=LineString([(5000,2700),(4600,2780),(4200,2850),(3900,2980),(3600,3050),(3300,3080),(3000,3150),(2600,3300),(2250,3400)])
coast=LAND.difference(WATER)
out=dict(name='Thalassa',seed=6650,datum='SW',hills=hills,districts=districts,land=[coords(p.exterior) for p in LAND.geoms],water=[coords(p.exterior) for p in WATER.geoms],triangles=[coords(t.exterior)[:3] for t in constrained_delaunay_triangles(coast).geoms],river=coords(river),canals=[coords(l) for l in lines(CANALS.boundary)],power=[[[3300,700],p] for p in [[2000,2550],[2900,3800],[850,2850],[3200,2600],[1900,1200],[1100,900]]])
# Realign the ring for a tangent at the north interchange, skirt the palace gardens.
HW['Ring Expressway']=LineString([(1990+660*math.cos(t*math.pi/72),2540+736*math.sin(t*math.pi/72)) for t in range(145)])
HW['Coast Highway']=LineString([(1000,4180),(900,4110),(520,3120),(490,2850),(740,2480),(1180,2350),*list(HW['Coast Highway'].coords)[4:]])
HW['North Bridge']=LineString([(2150,3254),(2360,3490),(2550,3620),(2660,3595),(2815,3520),(2890,3680),(2800,3900),(2500,4350),(1800,4380),(1000,4180)])
HW['East Spoke']=LineString([(2638,2400),*list(HW['East Spoke'].coords)[1:]])
HW['South Spoke']=LineString([(1900,1811),*list(HW['South Spoke'].coords)[1:]])
ML=LineString([(850,3180),(1250,2950),(1650,2800),(2010,2560),(2100,1900),(2150,1450),(2600,1050),(3200,800)])
routes={};roads={};sites={};taken=[]; obstacles=[]
def route(n,l,k,w,z,mesh):
 routes[n]=dict(points=coords(l),kind=k,width=w,z=z,mesh=mesh)
 if k not in ('Cable','Wall','Bank','Barrier'):obstacles.append(l.buffer(w/2+4))
for n,l in HW.items():
 route(n,l,'Expressway',24 if n.startswith('Ring') else 18,14 if n=='North Bridge' else 12,'CT_X_Deck')
# Parallel slips with a 6 percent fall.
for n,l in HW.items():
 for i in range(260,int(l.length)-225,510):
  if n=='Coast Highway' and i<1430:continue
  pts=[]
  for j in range(0,201,8):
   p=l.interpolate(i+j);q=l.interpolate(i+j+1);pts.append((p.x-(q.y-p.y)*min(22,j*.3),p.y+(q.x-p.x)*min(22,j*.3)))
  route(n+'.r'+str(i),LineString(pts),'Ramp',12,routes[n]['z'],'CT_X_Ramp')
route('Maglev',ML,'Maglev',10,18,'CT_X_MagTrack')
route('Cable',LineString([(1500,2650),(880,2830)]),'Cable',2,68,'TC_Haul')
route('Breakwater',LineString([(900,4110),(520,3120)]),'Barrier',18,6,'TC_Turbine')
route('Wall',WALL,'Wall',4,6,'TC_Rampart')
for side in [-1,1]:route('Kessa'+str(side),river.offset_curve(35*side),'Bank',3,2,'TC_Quay')
district='PA PA PA PA PA PA PA CC CC CC CC CC CC CC HA HA NA NA HA NA PA HA HA HG HG HG HG GB ST ST ST ST ST ST ST FU FU FU FU FU FU GB DC DC DC DC DC GB GB GB GB GB'.split()
specs='Palace:258:178:5 Vault:26:18:1 ShuttlePad:200:90:1 Garrison:138:98:4 Chapel:82:62:5 Checkpoint:34:26:2 ShieldPylon:38:30:16 Commons:70:50:3 SuperTower:102:102:140 Exchange:62:58:48 TitheCourt:62:50:4 Bazaar:80:50:1 Hospital:54:42:14 Relay:30:30:26 NightMarket:46:104:4 Warehouse:58:42:3 ContainerYard:118:78:1 Shipyard:90:74:2 FishMarket:40:24:1 Barrier:18:18:1 Desal:50:34:3 Police:42:30:5 Tenement:26:26:12 Villa:26:22:3 Embassy:94:38:4 Dam:110:30:3 PumpStation:46:30:3 Checkpoint:34:26:2 Megablock:102:62:36 PasteWorks:62:54:4 VertFarm:62:54:28 Hospital:54:42:8 Arena:90:78:6 Shrine:30:26:3 Crematorium:46:38:3 Sunhouse:254:178:4 PowerPlant:114:78:3 Factory:90:74:4 Refinery:102:74:4 Sewage:90:74:2 Substation:54:42:2 Checkpoint:34:26:2 Resort:50:26:15 Stilt:18:14:1 BoatMarket:46:30:1 Wharf:50:26:1 Breach:26:14:1 Plantation:90:74:1 Paddy:90:74:1 Landfill:110:90:7 Hamlet:90:74:2 Camp:50:38:1'.split()
moves={3:(860,3270),5:(710,2660),9:(2060,2800),51:(4650,4050),7:(600,2980),10:(2060,2560),12:(1760,1965),16:(2500,4060),17:(1800,4460),18:(1150,4300),21:(855,2510),26:(3600,2290),28:(4250,2260),29:(2080,1220),35:(2650,1600),36:(3400,800),38:(3060,1140),44:(1320,840),47:(1020,1700)}
def site(k,b,p,x,y,w,d,a,**extra):
 t=tile(x,y);uid=t+'.'+k+'.'+b;name=uid+'.'+p
 sites[name]=dict(tile=t,district=k,block=uid,x=x,y=y,z=heights(x,y),w=w,d=d,yaw=a,axis=[round(1000000*math.cos(math.radians(a))),round(1000000*math.sin(math.radians(a)))],salt=max(0,100-int(coast.boundary.distance(Point(x,y))/3)),**extra)
 taken.append(frame(x,y,w,d,a))
for i,((label,ax,ay),k,s) in enumerate(zip(json.load(open('reference/atlas/landmarks.json')),district,specs),1):
 typ,w,d,f=s.split(':');x,y=moves.get(i,(ax,ay));a=-30 if i==15 else 0
 site(k,'L%02d'%i,'p0',x,y,int(w),int(d),a,landmark='L%02d'%i,label=label,atlas=[ax,ay],type=typ,storeys=int(f))
for i,(x,y,f) in enumerate([(1660,2925,102),(1790,2600,119),(2380,2820,108),(2410,2400,94),(2190,2180,130),(1670,2370,88)],1):
 site('CC','spire'+str(i),'p0',x,y,94,94,20,type='SuperTower',storeys=f,crown=i)
for i,(X,Y,A) in enumerate([(550,780,30),(814,465,-12),(715,1340,15),(898,1140,8),(865,1580,12),(595,1090,-35),(1200,640,20),(1475,785,15)]):
 site('DC','reef'+str(i),'p0',X,Y,86,34,A,type='Resort',storeys=10+i)
for i,g in enumerate(taken):
 if any(g.intersects(h) for h in taken[:i]) or not box(*[int(t//1000)*1000 for t in g.centroid.coords[0]],*[int(t//1000)*1000+1000 for t in g.centroid.coords[0]]).covers(g): print('fault',i+1)
 if g.intersects(unary_union(obstacles)):print('deck',i+1,[n for n,r in routes.items() if g.distance(LineString(r['points']))<r['width']/2+2])
# Author independent local street grids. Clip against fixed reservations first.
reserve=unary_union(taken);hi=unary_union(obstacles+[WALL.buffer(4)])
areas={};grids={};borders=[]
def street(name,k,kind,width,l):
 if l.length>4:roads[name]=dict(district=k,kind=kind,width=width,points=coords(l))
for k,(name,(g,col,a,*_)) in zip(ids,D.items()):
 area=g if k=='DC' else g.intersection(coast)
 area=area.difference(unary_union(borders));borders.append(area)
 areas[k]=area
 cx,cy=xy(g.centroid.coords[0]);pitch=districts[k]['pitch']
 def pt(i,j):return offset(cx,cy,a,i*pitch,j*pitch+(24*math.sin(i*.95) if k=='HG' else 0))
 grids[k]={(i,j):pt(i,j) for i in range(-31,32) for j in range(-31,32)}
 for i in range(-30,31):
  for q in range(2):
   if k=='PA' and i%2:continue
   if k=='DC' and (i*31+q)%5==1:continue
   l=LineString([(pt(i,j) if q else pt(j,i)) for j in range(-30,31)])
   if not area.intersects(l):continue
   kind,width=('Boardwalk',4) if k=='DC' else ('Lane',8) if k in ('HG','GB') or (k=='HA' and i%3) else ('Boulevard',20) if i%4==0 else ('Street',12)
   for h in lines(l.intersection(area).difference(reserve.buffer(width/2+1))):
    x,y=xy(h.coords[0]); street(f'{k}.{"XY"[q]}{i}@{x},{y}',k,kind,width,h.simplify(.05))
for n,k,l in [('Royal','PA',[(680,2700),(1290,2700),(1400,2700)]),('Square','CC',[(1790,2318),(1910,2318)]),('Lantern','HA',[(2710,3630.718),(2790,3769.282)])]:
 street(n,k,'Lane' if k=='HA' else 'Street',8 if k=='HA' else 12,LineString(l))
# Short public approaches join the nearest street. Reserve these before infill.
def index():
 names=list(roads);ls=[LineString(v['points']) for v in roads.values()]
 return names,ls,STRtree(ls)
names,ls,tree=index()
for uid,s in sites.items():
 x,y=s['x'],s['y'];p=Point(x,y-s['d']/2)
 j=tree.nearest(p);n=names[j]
 if s.get("landmark")=="L15": s["access"]="Lantern";continue
 if n not in ('Royal','Square','Lantern') and p.distance(ls[j])>10:
  dest=nearest_points(p,ls[j])[1];n=uid+'.approach'
  street(n,s['district'],'Lane',6,LineString([p,dest]))
 s['access']=n
blocked=unary_union([hi,reserve.buffer(3.2)]+[LineString(r['points']).buffer(r['width']/2+1) for r in roads.values()])
names,ls,tree=index()
import shapely
shapely.prepare(blocked)
for k,grid in grids.items():
 area=areas[k];shapely.prepare(area)
 a=districts[k]['angle'];pitch=districts[k]['pitch']
 for i,j in itertools.product(range(-30,30),repeat=2):
  x,y=grid[i,j]
  if not area.bounds:continue
  if not area.intersects(Point(x,y).buffer(pitch*1.45,resolution=2)):continue
  parts={'CC':(2,2,34,34),'HA':(2,2,26,26),'ST':(1,2,102,58),'FU':(1,2,102,58),'NA':(1,2,98,46),'HG':(2,2,26,22),'PA':(1,1,54,42),'DC':(2,2,18,14),'GB':(1,1,82,66)}
  cols,rows,w,d=parts[k]
  for u,v in itertools.product(range(cols),range(rows)):
   xx,yy=offset(x,y,a,pitch*(u+.5)/cols,pitch*(v+.5)/rows+(grid[i+1,j][1]-y)*(u+.5)/cols if k=='HG' else pitch*(v+.5)/rows)
   if not area.contains(Point(xx,yy)):continue
   W,H=w,d
   if k=='DC':
    W,H=34,30;xx+=((i*37+j*19+u)%7)-3;yy+=((i*17+j*13+v)%7)-3
   for _ in range(3):
    f=frame(xx,yy,W,H,a)
    if area.covers(f) and not blocked.intersects(f) and all(tile(*p)==tile(xx,yy) for p in f.exterior.coords):break
    if k in ('FU','ST','NA') and W>50:W-=24;H-=8;continue
    if k not in ('CC','HA') or min(W,H)<=18: f=None;break
    W-=4;H-=4
   if f is None or not area.covers(f) or blocked.intersects(f) or not all(tile(*p)==tile(xx,yy) for p in f.exterior.coords):continue
   ang=a+180*v
   p=Point(offset(xx,yy,ang,0,-H/2));m=tree.nearest(p)
   if p.distance(ls[m])>max(pitch*.42,22):continue
   site(k,'b%02d-%02d'%(i+30,j+30),'p'+str(v*cols+u),xx,yy,W,H,ang,access=names[m])
# Fit smaller frontage plots in the residual wedges. Retain the original site addresses.
occupied=unary_union([f.buffer(3.25) for f in taken]);shapely.prepare(occupied)
inserted=[];capacity=Counter(p['tile'] for p in sites.values())
for n in sorted(roads):
 r=roads[n];k=r['district']
 if k not in ('CC','HA','ST','FU','PA','NA'):continue
 l=LineString(r['points'])
 if n.endswith('approach') or n in ('Lantern','Square','Royal'):continue
 spacing={'CC':32,'HA':30,'ST':43,'FU':61,'NA':66,'PA':65}[k]
 w,d={'CC':(22,18),'HA':(18,14),'ST':(34,26),'FU':(42,30),'NA':(50,34),'PA':(30,22)}[k]
 for j in range(20,int(l.length)-14,spacing):
  X,Y=l.interpolate(j).coords[0];q=l.interpolate(j+1);a=round(math.degrees(math.atan2(q.y-Y,q.x-X)),2)
  for side in [0,180]:
   A=a+side;x,y=offset(X,Y,A,0,d*.5+r['width']*.5+2.5);t=tile(x,y)
   if capacity[t]>=282 or not areas[k].contains(Point(x,y)):continue
   if k=='CC' and ((1770<x<1910 and 2260<y<2415) or (2020<x<2120 and 2650<y<2760)):continue
   if k=='HA' and abs((x-2750)*.866-(y-3700)*.5)<23 and 3300<y<3800:continue
   f=frame(x,y,w,d,A)
   if not all(tile(*v)==t for v in f.exterior.coords) or not areas[k].covers(f) or blocked.intersects(f) or occupied.intersects(f):continue
   if any(f.distance(h)<3.25 for hx,h in inserted if abs(x-hx)<90):continue
   inserted.append((x,f));site(k,'edge'+str(round(x))+'-'+str(round(y)),'p0',x,y,w,d,A,access=n);capacity[t]+=1
print('frontages',len(inserted),capacity)
print(Counter(s['tile'] for s in sites.values()),len(roads))
out.update(routes=routes,streets=roads,plots=sites)

exec(Path('tools/corners.py').read_text())
# The seam key is the same on both sides. Include coasts and every channel.
out['seams']={}
def seam(n,l):
 for b in range(1,5):
  for a in range(5):
   for q in range(2):
    x,y=b*1000,a*1000
    seg=LineString([(x,y),(x,y+1000)] if q==0 else [(y,x),(y+1000,x)])
    pts=l.intersection(seg)
    if pts.is_empty:continue
    key=('X' if q==0 else 'Y')+str(b)+str(a)
    out['seams'].setdefault(key,{}).setdefault(n,[]).extend(sorted(map(xy,shapely.get_coordinates(pts))))
for n,l in [('coast',LAND.boundary),('water',WATER.boundary)]:seam(n,l)
for n,r in {**roads,**routes}.items():
 l=LineString(r['points']);seam(n,l)
 r['bounds']=xy(l.bounds)
 r['stations']=[]
 step=4
 for j in range(0,int(l.length),step):
  p=l.interpolate(j);q=l.interpolate(j+.1)
  r['stations'].append([*xy(p.coords[0]),round(math.degrees(math.atan2(q.y-p.y,q.x-p.x)),2),heights(p.x,p.y)])
# Short pedestrian easements. Choose a visible curb, never tunnel through another lot.
tree=STRtree(taken)
names,ls,idx=index()
fail=[]
for b,(uid,s) in enumerate(sites.items()):
 x,y,a=s['x'],s['y'],s['yaw']
 p=Point(offset(x,y,a,0,-s['d']/2))
 m=names.index(s['access'])
 def path(j):
  q=nearest_points(p,ls[j])[1];return LineString([p,q])
 def visible(l):
  return all(i==b or not taken[i].intersects(l) for i in tree.query(l))
 l=path(m)
 if not visible(l):
  opts=sorted((path(j).length,names[j],j) for j in idx.query(p.buffer(130)))
  for _,n,j in opts:
   if visible(path(j)):s['access']=n;l=path(j);break
  else: fail.append(uid)
 s['walk']=coords(l)
mag=routes['Maglev'];mag['stop']=min(range(0,len(mag['stations']),2),key=lambda k:math.dist(mag['stations'][k][:2],[2010,2560]))*4
for uid in fail:
 assert 'landmark' not in sites[uid];del sites[uid]
print('removed due to blocked frontage',fail[:10],len(fail))
Path('data/cities/thalassa.json').write_text(json.dumps(out,separators=(',',':')).replace('},"','},\n"'))
