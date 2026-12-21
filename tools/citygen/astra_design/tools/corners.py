# Round the secondary bends after taking reservations. Keep the junction at Harbour Road.
def soften(routes,pads):
 tree=STRtree(pads)
 for name in ['North Bridge','Coast Highway']:
  road=routes[name]
  points=road['points']
  result=[points[0]]
  def blend(a,b,u):return tuple(x+(y-x)*u for x,y in zip(a,b))
  for prev,centre,nxt in zip(points,points[1:],points[2:]):
   if centre in [[2800,3900],[900,4110],[520,3120]]:result.append(centre);continue
   d1,d2=math.dist(prev,centre),math.dist(centre,nxt)
   for size in (84,65,48,32,24,16,8):
    s=min(size,d1*.45,d2*.45)
    a=blend(centre,prev,s/d1);b=blend(centre,nxt,s/d2)
    bend=[blend(blend(a,centre,k/24),blend(centre,b,k/24),k/24) for k in range(25)]
    if not len(tree.query(LineString(bend).buffer(10),predicate='intersects')):break
   else:bend=[centre]
   result+=bend
  road['points']=list(map(xy,result))
  line=LineString(road['points'])
  for uid,slip in routes.items():
   if not uid.startswith(name+'.r'):continue
   old=slip['points'];first=nearest_points(Point(old[0]),line)[1]
   end=old[-1];a=xy(first.coords[0]);b=old[3];c=old[-6]
   def ease(t):
    return xy(blend(blend(blend(a,b,t),blend(b,c,t),t),blend(blend(b,c,t),blend(c,end,t),t),t))
   curve=[ease(t/40) for t in range(41)]
   if not len(tree.query(LineString(curve).buffer(6),predicate='intersects')):slip['points']=curve
   else:old[0]=a
soften(routes,taken)
