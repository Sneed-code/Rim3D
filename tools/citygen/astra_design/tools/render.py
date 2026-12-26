"""Cycles presentation of the tile JSON. blender -b -t 3 -P tools/render.py -- city dusk 1600 8 previews/city"""
import bpy,sys,json,os,glob,time
from math import *
from mathutils import Vector,Matrix
import numpy as np
from array import array
shot,light,res,smp,out=sys.argv[sys.argv.index('--')+1:][:5]
res=int(res);night=light in ('night','market');dusk=light=='dusk';soft=light=='soft'
street=shot in ['market','B3_street','C3_street','C4_street','close','gate','stall']
market=shot in ['market','C4_street','stall']
bpy.ops.wm.read_factory_settings(use_empty=True)
D=bpy.data;S=bpy.context.scene;C=S.collection.objects
S.render.compositor_device='CPU';S.render.threads_mode='FIXED';S.render.threads=3
S.render.engine='CYCLES';S.cycles.samples=int(smp);S.cycles.use_denoising=True;S.cycles.max_bounces=3 if street else 2
S.cycles.use_light_tree=True;S.cycles.diffuse_bounces=1;S.cycles.glossy_bounces=2;S.cycles.sample_clamp_indirect=4
S.render.resolution_x=res;S.render.resolution_y=round(res*9/16);S.render.resolution_percentage=100
S.render.use_persistent_data=(light=="three");S.render.use_simplify=True;S.cycles.texture_limit_render='1024'
S.render.filepath=os.path.abspath(out+'.png');S.render.image_settings.file_format='PNG'
S.view_settings.view_transform='AgX';S.view_settings.look='AgX - Medium High Contrast'
S.view_settings.exposure=.32 if night else -.05
data=json.load(open('data/cities/thalassa.json'))
tiles={os.path.basename(f)[:2]:json.load(open(f)) for f in glob.glob('tiles/??.json')}
lots={k:p for t in tiles.values() for k,p in t['plots'].items()}
def mix64(x):
 m=(1<<64)-1;x=(x+0x9e3779b97f4a7c15)&m;x=(x^(x>>30))*0xbf58476d1ce4e5b9&m;x=(x^(x>>27))*0x94d049bb133111eb&m;return x^(x>>31)
state=6650
def rnd():
 global state
 state=mix64(state);return (state>>32)/4294967296
def pick(l):return l[int(rnd()*len(l))]
def rgb(s):return tuple((int(s[i:i+2],16)/255)**2.2 for i in [0,2,4])
def camera(pos,dest,lens,shift=0):
 global eye,look
 eye=Vector(pos);look=(Vector(dest)-eye).normalized()
 cam=D.objects.new('Survey',D.cameras.new('Survey'));C.link(cam);S.camera=cam
 cam.location=eye;cam.rotation_euler=look.to_track_quat('-Z','Y').to_euler()
 cam.data.lens=lens;cam.data.clip_end=30000;cam.data.clip_start=.08 if street else 2;cam.data.shift_y=shift
def basis(a):return cos(radians(a)),sin(radians(a))
def place(x,y,a,u,v):
 c,s=basis(a);return (x+u*c-v*s,y+u*s+v*c)
def view(x,y,a,back,h,pitch,lens,side=0):
 camera((*place(x,y,a,side,-back),h),(*place(x,y,a,0,55),h+(back+55)*pitch),lens)
if shot=='city':camera((-85,-930,720),(1960,1780,-93),34.5)
elif shot in ['B3','C3','C4']:
 x,y=tiles[shot]['origin'];U,V={'B3':(-820,-440),'C3':(1740,1660),'C4':(1520,1880)}[shot];camera((x+U,y+V,1180),(x+500,y+500,106 if shot=='C4' else 54 if shot=='B3' else 15),28.6 if shot=='C4' else 29.6 if shot=='B3' else 32.5)
elif shot=='B3_street':view(1850,2350,0,42,1.68,.17,25,-9.6)
elif shot=='C3_street' or shot=='close':view(2060,2800,0,92 if shot=='C3_street' else 56,1.75,.28,22,-6)
elif shot=='gate':view(1290,2700,0,30,2,.09,30)
elif shot=='stall':camera((*place(2750,3700,-30,-.53,-16),1.56),(*place(2750,3700,-30,-3.68,-18),1.39),43)
elif market:view(2750,3700,150,-15 if shot!='C4_street' else 22,1.68,.085 if shot!='stall' else .01,31 if shot!='stall' else 45,-.75 if shot=='market' else 2.35)
elif shot.startswith('edit'):camera((1180,1950,265),(1400,2180,20),42)
def node(t,k):return t.nodes.new('ShaderNode'+k)
def link(t,a,b):t.links.new(a,b)
def value(n,k,v):n.inputs[k].default_value=v
def mathnode(t,op,inp,b):
 n=node(t,'Math');n.operation=op;link(t,inp,n.inputs[0]);value(n,1,b);return n.outputs[0]
def noise(t,scale,detail=4):
 n=node(t,'TexNoise');value(n,'Scale',scale);value(n,'Detail',detail);value(n,'Roughness',.68)
 link(t,node(t,'NewGeometry').outputs['Position'],n.inputs['Vector']);return n.outputs[0]
def bump(t,b,sock,strength,dist):
 n=node(t,'Bump');value(n,'Strength',strength);value(n,'Distance',dist);link(t,sock,n.inputs['Height']);link(t,n.outputs[0],b.inputs['Normal'])
def ramp(t,inp,colors):
 n=node(t,'ValToRGB');r=n.color_ramp;r.elements.remove(r.elements[1])
 for i,(k,v) in enumerate(colors):
  e=r.elements.new(k) if i else r.elements[0];e.position=k;e.color=(*v,1)
 link(t,inp,n.inputs[0]);return n.outputs[0]
world=S.world=D.worlds.new('Monsoon');world.use_nodes=True;t=world.node_tree
bg=t.nodes.get('Background')
sky=(.048,.084,.17) if night else (.39,.55,.84) if dusk else (.64,.81,1.08)
value(bg,'Color',(*sky,1));value(bg,'Strength',.52 if night else .72)
if street or shot=='city':
 cn=node(t,'TexNoise');value(cn,'Scale',6);value(cn,'Detail',7);value(cn,'Roughness',.72)
 link(t,node(t,'TexCoord').outputs['Normal'],cn.inputs[0])
 link(t,ramp(t,cn.outputs[0],[(.32,tuple(k*.23 for k in sky)),(.49,sky),(.66,tuple(k*2 for k in sky))]),bg.inputs[0])
# A moving bank of high cloud and a backlit gap across the sea.
if shot=='city' and dusk:
 uv=node(t,'TexCoord').outputs['Window']
 warp=node(t,'VectorMath');warp.operation='MULTIPLY';link(t,uv,warp.inputs[0]);value(warp,1,(3.6,9,1))
 cl=node(t,'TexNoise');value(cl,'Scale',3.8);value(cl,'Detail',8);value(cl,'Roughness',.66);value(cl,'Distortion',.27)
 link(t,warp.outputs[0],cl.inputs[0])
 bank=cl.outputs[0]
 deep=ramp(t,bank,[(.29,(.97,.88,.77)),(.43,(.54,.51,.48)),(.56,(.16,.19,.25)),(.72,(.055,.076,.125))])
 hot=ramp(t,bank,[(.28,(12,4.9,1.32)),(.44,(3.3,1.73,.76)),(.51,(2.2,.87,.29)),(.56,(.74,.39,.24)),(.65,(.25,.21,.23))])
 dist=node(t,'VectorMath');dist.operation='DISTANCE';link(t,uv,dist.inputs[0]);value(dist,1,(.082,.929,0))
 d=dist.outputs['Value']
 skyblend=node(t,'MixRGB');link(t,mathnode(t,'MULTIPLY',d,2.25),skyblend.inputs[0]);link(t,hot,skyblend.inputs[1]);link(t,deep,skyblend.inputs[2])
 disk=ramp(t,d,[(.009,(32,18,10)),(.013,(5,2,.38)),(.034,(2,.74,.24)),(.145,(.02,.01,.01))])
 diskblend=node(t,'MixRGB');diskblend.blend_type='ADD';value(diskblend,0,.9);link(t,skyblend.outputs[0],diskblend.inputs[1]);link(t,disk,diskblend.inputs[2])
 height=node(t,'SeparateXYZ');link(t,uv,height.inputs[0])
 fall=mathnode(t,'SUBTRACT',height.outputs['Y'],.776)
 fall=mathnode(t,'MULTIPLY',fall,8);fall.node.use_clamp=True
 haze=node(t,'MixRGB');link(t,fall,haze.inputs[0]);value(haze,1,(.67,.68,.76,1));link(t,diskblend.outputs[0],haze.inputs[2])
 lightpath=node(t,'LightPath')
 cameraSky=node(t,'MixRGB');link(t,lightpath.outputs['Is Camera Ray'],cameraSky.inputs[0])
 link(t,bg.inputs[0].links[0].from_socket,cameraSky.inputs[1]);link(t,haze.outputs[0],cameraSky.inputs[2]);link(t,cameraSky.outputs[0],bg.inputs[0])
def lamp(k,pos,power,color,size=.35):
 l=D.lights.new('Practical',k);l.energy=power;l.color=color
 if k=='POINT':l.shadow_soft_size=size
 ob=D.objects.new('Practical',l);C.link(ob);ob.location=pos;return ob
sun=lamp('SUN',(0,0,0),.23 if night else 1.1 if soft else 5.2 if dusk else 5,(.42,.62,1) if night else (1,.53,.245) if dusk else (1,.875,.7))
sun.rotation_euler=Vector((.9,-.32,-(.29 if dusk else .92 if not soft else 1.65))).to_track_quat('-Z','Y').to_euler()
sun.data.angle=.4 if soft else .032
S.view_layers[0].use_pass_mist=True
mist=world.mist_settings;mist.start=24 if shot=='B3_street' else 55 if street else 2940 if shot=='city' else 1560
mist.depth=650 if shot=='B3_street' else 3900 if street else 12700 if shot=='city' else 6700;mist.falloff='LINEAR'
tree=S.compositing_node_group=D.node_groups.new('Optics','CompositorNodeTree')
tree.interface.new_socket(name='Image',in_out='OUTPUT',socket_type='NodeSocketColor')
outnode=tree.nodes.new('NodeGroupOutput');rl=tree.nodes.new('CompositorNodeRLayers')
mix=tree.nodes.new('ShaderNodeMix');mix.data_type='RGBA'
veil=mathnode(tree,'MULTIPLY',rl.outputs['Mist'],.52 if street else 1)
if shot=='city' and dusk:
 gate=mathnode(tree,'SUBTRACT',rl.outputs['Mist'],1)
 gate=mathnode(tree,'MULTIPLY',gate,-1.7);gate.node.use_clamp=True
 product=tree.nodes.new('ShaderNodeMath');product.operation='MULTIPLY'
 link(tree,gate,product.inputs[0]);link(tree,veil,product.inputs[1]);veil=product.outputs[0]
link(tree,veil,mix.inputs[0]);link(tree,rl.outputs['Image'],mix.inputs[6])
value(mix,7,(*((.034,.067,.126) if night else (.54,.53,.56) if dusk else (.64,.81,1.04)),1))
gl=tree.nodes.new('CompositorNodeGlare');value(gl,'Type','Fog Glow');value(gl,'Threshold',.85 if night else 1.7);value(gl,'Strength',.44 if night else .22);value(gl,'Size',.4)
link(tree,mix.outputs[2],gl.inputs[0]);link(tree,gl.outputs[0],outnode.inputs[0])
mats=[]
def mat(name,col,rough=.65,metal=0,emit=0,texture='',wet=False):
 m=D.materials.new(name);m.use_nodes=True;t=m.node_tree;b=t.nodes.get('Principled BSDF')
 if isinstance(col,str):col=rgb(col)
 value(b,'Base Color',(*col,1));value(b,'Roughness',rough);value(b,'Metallic',metal)
 if emit:
  value(b,'Emission Color',(*col,1));value(b,'Emission Strength',emit)
 if texture:
  im=node(t,'TexImage');im.image=D.images.load(os.path.abspath('reference/kit_UR/textures/T_UR_'+texture+'_BaseColor.png'),check_existing=True);im.projection='BOX'
  p=node(t,'VectorMath');p.operation='SCALE';value(p,'Scale',.47 if street else .063);link(t,node(t,'NewGeometry').outputs['Position'],p.inputs[0]);link(t,p.outputs[0],im.inputs[0])
  mul=node(t,'MixRGB');mul.blend_type='MULTIPLY';value(mul,0,.62);value(mul,1,(*col,1));link(t,im.outputs[0],mul.inputs[2]);link(t,mul.outputs[0],b.inputs[0])
  if not wet:bump(t,b,im.outputs[0],.36,.07)
  else:
   im2=node(t,'TexImage');im2.image=D.images.load(os.path.abspath('reference/kit_UR/textures/T_UR_'+texture+'_WetMask.png'),check_existing=True)
   im2.image.colorspace_settings.name='Non-Color';im2.projection='BOX';link(t,p.outputs[0],im2.inputs[0]);link(t,im2.outputs[0],b.inputs['Coat Weight'])
 if wet:
  n=noise(t,1.5,6);link(t,ramp(t,n,[(.39,(.055,)*3),(.58,(.32,)*3)]),b.inputs['Roughness']);bump(t,b,noise(t,7),.32,.021);value(b,'Coat Weight',.65);value(b,'Coat Roughness',.07)
 mats.append(m);return len(mats)-1
stone=mat('Stone','c1bcaa',texture='Mineral');ivory=mat('Porcelain','fff3d8',.34,.09,texture='Porcelain')
gold=mat('Gilt','ffc057',.25,.79);steel=mat('Alloy','696662',.36,.65);dark=mat('Inset','292d31',.41,.3)
blue=mat('Lapis','123756');rust=mat('Port','ac5431',texture='Trim');asphalt=mat('Basalt','545052',texture='Road',wet=street)
plaza=mat('Saturated limestone','868079',texture='Mineral',wet=street)
green=[mat('Canopy',v,texture='Green') for v in ['405424','6e8034','253c24','768439']]
cyan=mat('Guide','83dcff',.25,0,3 if night else 1)
glow=mat('Tungsten','ffad52',.3,0,3.3 if night else 1.2)
white=mat('Opal','ffe3b9',.33,0,3.5 if night else 1)
red=mat('Beacon','ff3914',.2,0,18 if night else 2)
water=mat('Lagoon','106875',.18,.28)
t=mats[water].node_tree;b=t.nodes.get('Principled BSDF')
link(t,ramp(t,noise(t,.003),[(.24,rgb('14304a')),(.52,rgb('146374')),(.76,rgb('45b7ab'))]),b.inputs[0]);bump(t,b,noise(t,.32),.64,.38)
earth=mat('Land','696653',texture='Mineral')
# Unit cell curtain wall atlases generated in linear colour. Alpha drives the emissive window mask.
def facade(tint,share,office=False):
 size=1024;y,x=np.indices((size,size),dtype=np.float32);i=(x//32+32*(y//32)).astype(int)
 u=x%32;v=y%32;rand=np.array([[rnd() for j in range(1024)] for k in range(6)],np.float32)
 glass=(u>2)&(u<30)&(v>4)&(v<29)&(u!=16)&(v!=24)
 if not office:glass &= (v>9)&(u>4)&(u<28)
 shade=.43+.4*rand[0,i]-.23*(v>26)-.16*(u<2)-.23*(v<3)
 pixels=np.ones((size,size,4),dtype=np.float32)
 pixels[:,:,:3]=np.where(glass[:,:,None],np.array([.054,.093,.115])*(.25+rand[1,i]+rand[4,i]*(v>17))[:,:,None],np.array(rgb(tint))*shade[:,:,None])
 lit=glass&(rand[2,i]<share*.79)
 pixels[:,:,3]=lit*(.25+rand[3,i])*(.35+.65*(v<rand[5,i]*20+14))
 m=mat('Bays',tint,.38,.25);t=mats[m].node_tree;b=t.nodes.get('Principled BSDF')
 im=node(t,'TexImage');im.image=D.images.new('Bays',size,size,alpha=True,float_buffer=False);im.image.colorspace_settings.name='Non-Color';im.image.alpha_mode='CHANNEL_PACKED';im.image.pixels.foreach_set(pixels.ravel());im.image.update()
 link(t,im.outputs[0],b.inputs['Base Color']);value(b,'Emission Color',(1,.5,.18,1));link(t,mathnode(t,'MULTIPLY',im.outputs[1],1.45 if night else 1.15 if dusk else .045),b.inputs['Emission Strength']);return m
walls=[facade(t,s,o) for t,s,o in [('ded5be',.31,0),('9ba8ab',.43,1),('978168',.39,0),('d6bf9f',.5,0),('9aafa5',.3,0),('acb5bf',0,1),('cbcab9',.45,1)]]
print('materials ready',flush=True)
# Consolidate geometry in bounded batches with metric UVs.
verts=array('f');inds=array('i');counts=array('i');indices=array('i');uv=array('f')
def flush():
 if not counts:return
 m=D.meshes.new('Sector');m.vertices.add(len(verts)//3);m.vertices.foreach_set('co',verts)
 m.loops.add(len(inds));m.loops.foreach_set('vertex_index',inds);m.polygons.add(len(counts));m.polygons.foreach_set('loop_start',np.cumsum(np.array([0,*counts[:-1]],dtype=np.int32),dtype=np.int32))
 for ma in mats:m.materials.append(ma)
 m.polygons.foreach_set('material_index',indices);m.update()
 m.uv_layers.new().data.foreach_set('uv',uv)
 C.link(D.objects.new('Sector',m))
 for ar in [verts,inds,counts,indices,uv]:del ar[:]
def geom(v,f,m,tex=None):
 if len(verts)>900000:flush()
 base=len(verts)//3
 for p in v:verts.extend(p)
 for j,q in enumerate(f):
  counts.append(len(q));inds.extend(base+i for i in q);indices.append(m[j] if type(m) in (list,tuple) else m)
  uv.extend(tex[j] if tex else [0.]*(2*len(q)))
def block(x,y,z,w,d,h,m,a=0,roof=None):
 c,s=basis(a);u=c*w*.5;v=s*w*.5;r=-s*d*.5;t=c*d*.5
 lo=[(x-u-r,y-v-t,z),(x+u-r,y+v-t,z),(x+u+r,y+v+t,z),(x-u+r,y-v+t,z)]
 tx=None
 if m in walls:
  U=rnd();V=int(rnd()*32)/32
  tx=[(U,V,U+q/96,V,U+q/96,V+h/96,U,V+h/96) for q in (w,d,w,d,w,d)]
  if roof==None:roof=stone
 geom(lo+[(i,j,z+h) for i,j,k in lo],[(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(4,5,6,7),(3,2,1,0)],[m]*4+[m if roof==None else roof,dark],tx)
def cyl(x,y,z,r,h,m,n=12,r2=None):
 if r2==None:r2=r
 lo=[(cos(i*tau/n),sin(i*tau/n)) for i in range(n)]
 geom([(x+a*R,y+b*R,Z) for Z,R in [(z,r),(z+h,r2)] for a,b in lo],[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]+[list(range(n,n*2)),list(range(n-1,-1,-1))],m)
def beam(p,q,r,m,n=6):
 v=(Vector(q)-Vector(p)).normalized();e=v.orthogonal().normalized()*r;f=v.cross(e)
 ring=[e*cos(i*tau/n)+f*sin(i*tau/n) for i in range(n)]
 geom([Vector(o)+k for o in [p,q] for k in ring],[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]+[list(range(n,n*2)),list(range(n-1,-1,-1))],m)
def dome(x,y,z,r,h,m,n=24):
 for j in range(10):
  a=pi*j/20;b=a+pi/20;cyl(x,y,z+h*sin(a),r*cos(a),h*(sin(b)-sin(a)),m,n,r*cos(b))
closeplants=[]
def bush(x,y,z,r,h=None):
 if street and hypot(x-eye.x,y-eye.y)<112:
  if z<62:
   for n in range(5):
    closeplants.append((x+r*.48*cos(n*2.4),y+r*.48*sin(n*2.4),z,72*n,1+.16*n))
  return
 if not h:h=r*1.3
 n=6;m=pick(green)
 ring=[(x+cos(i*tau/n)*r*(.6+rnd()*.5),y+sin(i*tau/n)*r*(.7+rnd()*.45),z+h*(.19+rnd()*.4)) for i in range(n)]
 geom(ring+[(x+.25*r,y,z+h),(x,y,z-.1*h)],[(i,(i+1)%n,k) if k==6 else (k,(i+1)%n,i) for k in (6,7) for i in range(n)],m)
def line(p,q,z,w,h,m):
 x,y=p;X,Y=q;block((x+X)/2,(y+Y)/2,z,hypot(X-x,Y-y)+.05,w,h,m,degrees(atan2(Y-y,X-x)))
def terrain(x,y):return sum(h*max(0,1-((x-i)/w)**2-((y-j)/d)**2)**2 for i,j,w,d,h in data['hills'])
hill=mat('Cloud forest','37523c')
t=mats[hill].node_tree;b=t.nodes.get('Principled BSDF')
link(t,ramp(t,noise(t,.009,7),[(.24,rgb('162830')),(.47,rgb('2d4432')),(.63,rgb('57683c')),(.8,rgb('787264'))]),b.inputs[0])
bump(t,b,noise(t,.067),.65,7)
t=mats[earth].node_tree;b=t.nodes.get('Principled BSDF')
link(t,ramp(t,noise(t,.012,6),[(.29,rgb('383c31')),(.48,rgb('4e5546')),(.56,rgb('434336')),(.71,rgb('73684e'))]),b.inputs[0])
def hinterland():
 for axis in range(2):
  for i in range(-25,155):
   row=[]
   for j in range(34):
    x=65*i;y=4960+j*71
    if axis:x,y=y,x
    if x<0 or y<0:continue
    H=min(1,j/16)*(.78+.26*cos(.002*x+.004*y)+.18*cos(.007*y-.006*x)+.16*cos(.014*x-.009*y)+rnd()*.085)*272
    amount=(.12+.82*max(0,min(1,(x-2200)/3800))) if not axis else (.4+.44*cos(.00085*y))
    row.append((x,y,max(0,H*amount*(.94+.18*sin(i*.1+j*.14)))-7))
   if i>0 and len(row)==34 and len(prev)==34:
    geom(prev+row,[(k,k+34,k+35,k+1) for k in range(33)],hill)
   prev=row
def farland():
 if not street:hinterland()
 for l in data['land']:
  for p,q in zip(l,l[1:]):
   if p[0]>1900 or p[1]<2050 or p[1]>3640:continue
   length=hypot(q[0]-p[0],q[1]-p[1])
   for j in range(int(length/6)):
    x=p[0]+(q[0]-p[0])*j*6/length;y=p[1]+(q[1]-p[1])*j*6/length;h=5+rnd()*19
    cyl(x,y,-3,18,h,stone,7,9);bush(x,y,h-3,8+rnd()*8)
 for i in range(22):
  x=1240+45*i;y=4230+i*2
  block(x,y,0,31,120,5,stone)
  block(x,y,5,12,15,40,rust);beam((x,y+16,66),(x,y-47,47),1.2,rust)
  block(x,y,46,5,110,4,rust)
  for j in range(3):block(x+5,y-30*j,5,8,21,6,blue)
def ground():
 block(2200,2200,-3,18000,18000,1,water)
 if not street:
  for l in data['land']:
   for p,q in zip(l,l[1:]):
    L=hypot(q[0]-p[0],q[1]-p[1])
    if p[0]>4350 or p[1]>4200:continue
    for j in range(0,int(L),10):
     X=p[0]+(q[0]-p[0])*j/L;Y=p[1]+(q[1]-p[1])*j/L
     if rnd()<.4:
      cyl(X,Y,-2.1,4+rnd()*8,3+rnd()*4,stone,7,3)
      bush(X,Y,1,5+rnd()*5)
     if j%70==0:cyl(X,Y,0,.41,7,steel,6);cyl(X,Y,7,1,.65,glow)
  for i in range(240):
   x=1240+rnd()*840;y=3490+rnd()*565
   a=15+30*rnd();R=1+3*rnd()
   block(x,y,-2,4*R,R,R*.43,blue,a);block(x,y,-1.9+R*.42,2*R,.85*R,.55*R,stone,a)
   if i%3==0:cyl(x,y,-1,.14,3*R,steel,6)
  for i in range(2400):
   x=910+rnd()*389;y=1910+rnd()*520
   if x<1000 and y<2310:continue
   bush(x,y,-.4,2.5+rnd()*6.8)
  for i in range(460):
   x=690+rnd()*115;y=620+rnd()*830
   x+=(y-1000)*.29
   bush(x,y,-.92,5+rnd()*6)

 if shot=='city':
  # Water taxi piers along the shallows. Settlement follows the surveyed wrecks.
  for uid,lot in lots.items():
   if lot['type']!='Resort':continue
   x,y,a=lot['x'],lot['y'],lot['yaw']
   for j in range(24):
    t=tau*rnd();r=12+20*rnd();X=x+cos(t)*r;Y=y+sin(t)*r
    cyl(X,Y,-2.1,2.5+rnd()*3,1+rnd()*4,pick([stone,steel,dark]),7,1.5)
    if j%4==0:bush(X,Y,-1,3+rnd()*5)
   if y>1000:continue
   for s in [-1,1]:
    X,Y=place(x,y,a,s*34,-8)
    block(X,Y,-.48,3.1,59,.57,steel,a)
    for j in range(-28,28,4):
     for side in [-1,1]:
      X1,Y1=place(X,Y,a,side*1.4,j)
      cyl(X1,Y1,-2,.24,2+.45*rnd(),dark,6)
      if j%12==0:
       X2,Y2=place(X,Y,a,side*4,j)
       block(X2,Y2,-1.96,3,8,.81,pick([rust,steel,stone]),a)
       block(X2,Y2,-1.15,2,3,1.12,ivory,a)
  for i in range(96):
   x=582+rnd()*1320;y=120+rnd()*370
   if x<920 and y<310:continue
   a=-30+65*rnd()
   block(x,y,-2,12,3.3,1.7,pick([rust,blue,stone]),a)
   block(x,y,-.3,4.2,2.8,1.7,ivory,a)
   cyl(x,y,1.4,.143,5,steel,8)
   if i%5==0:cyl(x,y,6.4,.24,.4,glow,8)
 for tri in data['triangles']:
  geom([(*p,-.32) for p in tri],[(0,1,2)],earth)
 for l in data['land']:
  for p,q in zip(l,l[1:]):line(p,q,-2.3,5,2.3,stone)
 for X,Y,w,d,h in data['hills']:
  for i in range(-20,20):
   for j in range(-20,20):
    ring=[(X+(i+u)*w/20,Y+(j+v)*d/20) for u,v in [(0,0),(1,0),(1,1),(0,1)]]
    if terrain(*ring[0])<.1:continue
    geom([(*p,terrain(*p)-.42) for p in ring],[(0,1,2,3)],green[0])
    if not street:
     for _ in range(2):
      xx,yy=ring[0];x=xx+rnd()*23;y=yy+rnd()*22
      if terrain(x,y)>.1:bush(x,y,terrain(x,y)-2,3+7*rnd())
 for n,l in data['streets'].items():
  for p,q in zip(l['points'],l['points'][1:]):
   line(p,q,-.3,l['width'],.22,steel if l['kind']=='Boardwalk' else asphalt)
 for t in tiles.values():
  if street:break
  for l in t['streets'].values():
   for x,y,z,k,f,a,off in l['lights'].values():
    if night or dusk:block(*place(x,y,a,0,off),z,1.05,1.05,.85,glow)
    if l['kind'] in ('Street','Boulevard','Lane') and rnd()<.52:
     X,Y=place(x,y,a,0,off);bush(X,Y,terrain(X,Y),2+rnd()*2)
def transit():
 for n,l in data['routes'].items():
  kind=l['kind'];w=l['width'];mag=kind=='Maglev';road=kind in ('Expressway','Ramp','Maglev')
  if kind=='Cable':continue
  points=l['stations']
  for j,(x,y,a,H) in enumerate(points):
   if j%2:continue
   z=H+(l["z"]*max(0,1-j/(((len(points)-1)//2)*2)) if kind=='Ramp' else l['z'])
   if mag:
    z=H+9+min(9,max(0,abs(j*4-l["stop"])-32)*.06)
    if z==H+9:
     X,Y=place(x,y,a,0,6);block(X,Y,z-.6,8.15,6,.6,stone,a);block(X,Y,z+3.1,8.15,8,.46,ivory,a)
     cyl(X,Y,z,.28,3.2,steel,8)
   if street and (x-eye.x)**2+(y-eye.y)**2>550**2:continue
   if not road:
    block(x,y,-2.25,8.1,w,z+2.25,stone,a)
    if j%10==0:cyl(x,y,-2,4 if kind=='Wall' else 2,z+5,stone,8)
    continue
   block(x,y,z-2,8.2,w,2,stone,a);block(x,y,z,8.18,w-1,.09,asphalt,a)
   if j%10==0 and z-H>=3:
    cyl(x,y,H-2.5,1.5,z-H-2,stone,8,1.8);cyl(x,y,z-4.5,1.8,2.6,stone,8,min(6,w/2))
   for sgn in [-1,1]:
    X,Y=place(x,y,a,0,sgn*(w/2-.23));block(X,Y,z,8.2,.48,.92,ivory,a)
    block(X,Y,z+.93,8.2,.21,.16,cyan if mag else steel,a)
    if not street and (mag or kind=='Expressway'):
     block(X,Y,z-.64,8.18,.5,.43,cyan if mag else (glow if night or dusk else ivory),a)
    if j%8==0:
     cyl(X,Y,z+.8,.12,4,steel,6);block(X,Y,z+4.8,1.7,.5,.3,glow,a)
    if street:
     block(X,Y,z-1.6,8.2,.56,.12,dark,a)
     X,Y=place(x,y,a,0,sgn*w*.26);block(X,Y,z-2.45,8.2,1.6,.48,stone,a)
   if j%6==0 and not mag:
    X,Y=place(x,y,a,0,sgn*3);block(X,Y,z+.15,4,2,1,pick([rust,stone,dark]),a);block(X,Y,z+1.15,2.8,1.8,.65,dark,a)
   if mag and 135<j<151:
    block(x,y,z+.27,8.1,3.2,3,ivory,a);block(x,y,z+1.36,8.12,3.23,1.15,cyan,a)
def spire(p):
 x,y,h,a=p['x'],p['y'],p['storeys']*3,p['yaw'];key=p.get('crown',0)
 r=19+key%3*2
 for j in range(3):
  e=88-11*j;block(x,y,j*6,e,e,6,walls[6],a)
  block(x,y,j*6+5.2,e+2,e+2,.8,ivory,a)
 cyl(x,y,12,51,6,stone,48,53);cyl(x,y,13,51.5,.28,gold,48);cyl(x,y,16.9,52.96,.21,glow,48);cyl(x,y,17.5,53,.6,gold,48)
 for j in range(64):
  t=j*tau/64;X=x+49*cos(t);Y=y+49*sin(t)
  cyl(X,Y,0,.75,12.1,stone,64 if street else 12,1.6)
  if j%3==0:bush(X,Y,18,3)
  for h1 in [.5,5.8,11.7]:
   rad=.82+.071*h1
   cyl(X,Y,h1,rad,.12,gold,64 if street else 12)
   if street:
    cyl(X,Y,h1-.044,rad-.047,.044,steel,64,rad)
    cyl(X,Y,h1+.12,rad,.044,steel,64,rad-.043)
    cyl(X,Y,h1+.3,rad-.036,.022,gold,64)
  if j%2==1:cyl(X,Y,11.24,1.57,.16,glow,12)
 block(x,y,18,r*1.53,r*1.53,h-18,walls[5],a)
 for j in range(18,h,9):
  u=j/h;R=r*(.98+.92*max(0,1-u*2.2)**2+.28*max(0,4*u-3)**2)
  cyl(x,y,j,R,.68,stone,16)
  if j<65 or j>h-30:
   cyl(x,y,j+.7,R,.36,glow if j%18==0 else gold,16)
  if j%45==0 or j>=h-9:
   for i in range(18):
    t=rnd()*tau;X,Y=x+R*cos(t),y+R*sin(t)
    bush(X,Y,j,2+rnd()*4)
    if not street or hypot(X-eye.x,Y-eye.y)>112:cyl(X,Y,j-12,1,12,green[2],5,.55)
 for i in range(12):
  angle=radians(a)+i*tau/12
  fin=(i%3!=1)
  height=h+[18,35,12,28,9,22,16][key]*(1 if i%3==0 else .25)-((i*7)%5)*3
  def profile(u,shift=0):
   R=r+(48-r)*max(0,1-u*1.9)**2.8+r*.48*max(0,4*u-3)**2
   t=angle+[.09,.25,-.18,.4,-.4,.12,1.52][key]*u
   return x+cos(t)*R-sin(t)*shift,y+sin(t)*R+cos(t)*shift,16+(height-16)*u
  last=profile(0)
  for j in range(1,23):
   q=profile(j/22);beam(last,q,3.95 if fin else 1.6,ivory,8)
   if fin:beam(profile((j-1)/22,4),profile(j/22,4),.56,gold,5)
   last=q
  if i%2==0:
   X,Y,z=last;cyl(X,Y,z,.48,14,steel,8);cyl(X,Y,z+14,.65,1.5,red,8)
   for k in range(6):
    u=.8+.16*rnd();X,Y,z=profile(u);L=6+rnd()*33
    bush(X,Y,z,3+3*rnd());bush(X+3,Y,z-L,3,L+3)
 for j in range(5 if key in (0,5) else 2):
  R=r*1.24-j*4;cyl(x,y,h+j*6,R,5,dark,20);cyl(x,y,h+j*6+5,R+1,1.3,ivory,20)
  cyl(x,y,h+j*6+4,R+.2,.75,glow,20)
 if key in (0,5):cyl(x,y,h+30,2,25,gold,12,.18)
 if not street:
  for i in range(12):
   t=tau*i/12+radians(a)
   def az(R,off,z):return (x+R*cos(t+off),y+R*sin(t+off),z)
   lead=(i-key)%4==0
   if key in (1,2,3,6):
    side=1 if key in (1,3) else -1
    lift=(30 if lead else 8)+rnd()*12
    start=az(23,0,h-55)
    for j in range(1,11):
     u=j*.1
     end=az(23+11*u**2,side*(.47 if key==6 else .21)*u,h-55+(55+lift)*u)
     beam(start,end,3.5*(1.5-u) if lead else 1.6,ivory if lead else steel,8);start=end
   if key in (0,4,5):
    A=az(39,0,h-12)
    beam(az(23,0,h-44),A,1.83,ivory,8)
    beam(A,az(39,tau/12,h-12),2.1,stone,8)
   for k in range(6):
    X,Y,Z=az(25+rnd()*9,rnd()*.52,h-10+rnd()*18)
    bush(X,Y,Z,3.2+6*rnd())
    if k%2:bush(X,Y,Z-8-rnd()*34,2.6,46)

clocklit=mat('Etched clock','fde3af',.4,0,1.45)
halllit=mat('Civic glass','ffc47e',.28,.33,.88)
def hall(x,y):
 z=0
 for i in range(4):block(x,y+5,z,29-i*.35,19-i*.35,.125,stone);z+=.125
 block(x,y+7,.5,26,14,6,ivory)
 for i in range(-6,7):
  X=x+i*2
  for j in (0,1):
   Z=.5+j*3
   block(X,y-.05,Z,1.37,.2,2.21,dark)
   block(X,y-.18,Z+.25,1.18,.06,1.83,halllit)
   for u in [-.3,0,.3]:block(X+u,y-.23,Z+.22,.05,.1,1.88,gold)
   for k in range(10):
    def arch(l):return X+.72*cos(l*pi/10),y-.23,Z+2+.7*sin(l*pi/10)
    beam(arch(k),arch(k+1),.13,stone)
  cyl(X+.92,y-.6,.5,.16,6,ivory);cyl(X+.92,y-.6,.5,.27,.42,stone);cyl(X+.92,y-.6,5.95,.24,.5,gold)
 for z in (3.3,6.35):block(x,y+6,z,27,15,.25,stone);block(x,y+6,z+.25,27.3,15.2,.08,gold)
 for i in range(-6,7):
  X=x+i*2
  for j in range(2):
   Z=.5+j*3
   for k in range(14):
    def vault(l):return X+.82*cos(l*pi/14),y-.84,Z+1.96+.7*sin(l*pi/14)
    beam(vault(k),vault(k+1),.16,ivory,8)
   cyl(X+.94,y-.85,Z,.23,.4,stone);cyl(X+.94,y-.85,Z+2.53,.25,.28,gold)
 for j in range(3):block(x,y-3.6+j*.24,.14*j,6.8-j*.26,2,.15,stone)
 for s in [-1,1]:
  for j in range(14):block(x+s*8.65,y+7,6.6+j*.13,9.5,15-j*1.03,.14,blue)
 block(x,y+2,.5,8,8,9,ivory)
 block(x,y-2.21,.6,3,.5,4,dark);block(x,y-2.5,.75,2.56,.11,3.75,steel)
 for side in [-1,1]:
  X=x+.63*side
  for j in range(4):
   block(X,y-2.57,.84+j*.9,1.08,.07,.76,dark)
   block(X,y-2.63,.88+j*.9,.94,.04,.68,steel)
  cyl(x+.19*side,y-2.77,1.47,.04,.91,gold,12)
  for Z in (1.51,2.34):beam((x+.19*side,y-2.77,Z),(x+.19*side,y-2.56,Z),.04,gold)

 for s in [-1,1]:
  for i in range(2):
   X=x+s*(2.3+.87*i);cyl(X,y-2.36,.5,.24,5.8,stone);cyl(X,y-2.36,5.9,.38,.32,gold)
 for j in (6,9.4):
  block(x,y+2,j,8.65,8.65,.36,stone);block(x,y+2,j+.36,8.8,8.8,.1,gold)
 beam((x,y-2,7.99),(x,y-2.19,7.99),1.34,gold,48)
 beam((x,y-2.19,7.99),(x,y-2.24,7.99),1.18,clocklit,48)
 for side in [-1,1]:
  for i in range(2):
   X=x+side*(2.36+.88*i)
   cyl(X,y-2.24,6.46,.214,2.96,ivory,16)
   for Z in (6.47,6.65,9.14,9.28):cyl(X,y-2.24,Z,.285,.135,gold,16)
  if street:
   lamp('POINT',(x+side*2.53,y-3.2,6.7),86,(1,.62,.32))
   lamp('POINT',(x+side*3.79,y-4.9,2.6),92,(.38,.63,1))
 if shot=='B3_street':
  for i in range(72):
   def tooth(k):return x+1.31*sin(k*pi/36),y-2.26,7.99+1.31*cos(k*pi/36)
   beam(tooth(i),tooth(i+1),.068,gold,12)
  for side in [-1,1]:
   for dx in [4.57,10.4]:
    X=x+side*dx
    block(X,y-1.21,2.95,.74,.063,3.34,blue)
    for k in [-1,1]:block(X+k*.33,y-1.25,2.95,.037,.04,3.36,gold)
    beam((X-.55,y-1.22,6.32),(X+.55,y-1.22,6.32),.041,gold,10)
 for i in range(12):
  t=i*pi/6;beam((x+.91*sin(t),y-2.26,7.99+.91*cos(t)),(x+1.11*sin(t),y-2.26,7.99+1.11*cos(t)),.041,dark)
 for a,b in [(-.64,.46),(.44,.86)]:beam((x,y-2.29,7.99),(x+a,y-2.29,7.99+b),.065,dark)
 cyl(x,y+2,9.85,4,1.1,blue,4,2.2);cyl(x,y+2,10.95,2.26,.29,gold,24)
 for i in range(8):cyl(x+1.72*cos(i*pi/4),y+2+1.72*sin(i*pi/4),11.2,.15,1.7,ivory)
 cyl(x,y+2,11.2,1,1.6,glow);dome(x,y+2,12.8,2.07,1.55,gold);cyl(x,y+2,14.35,.22,1.55,gold,10,.04)
copper=mat('Gold leaf','f9bd54',.28,.77,.49 if night else .045)
washed=mat('Grazing light','ffcf91',.64,.06,.37 if night else .02,texture='Porcelain')
def shell(x,y,z,r,h):
 sides=80
 def pt(i,j,scale=1):
  a=i*tau/sides;u=j*pi/48
  return x+r*scale*cos(a)*cos(u),y+r*scale*sin(a)*cos(u),z+h*sin(u)
 rings=[[pt(i,j) for i in range(sides)] for j in range(25)]
 geom(sum(rings,[]),[(sides*j+i,sides*j+(i+1)%sides,sides*(j+1)+(i+1)%sides,sides*(j+1)+i) for i in range(sides) for j in range(24)],copper)
 for i in range(0,80,4):
  for j in range(23):beam(pt(i,j,1.005),pt(i,j+1,1.005),r*.012,gold,6)
 cyl(x,y,z+h-.2,.084*r,.12*r,washed,16)
 cyl(x,y,z+h+.12*r,.051*r,.31*r,copper,16,.01)
def palace(x,y):
 for i in range(138):
  ang=tau*i/138;X=x+183*cos(ang);Y=y+136*sin(ang)
  cyl(X,Y,-1,10,31,stone,12);cyl(X,Y,30,10.2,1.5,washed,12)
  bush(X,Y,31,7+rnd()*6)
  if i%11==0:
   cyl(X,Y,20,11,19,ivory,12);cyl(X,Y,38,11.5,1.2,glow,12);dome(X,Y,39,10,7,gold)
 for j in range(4):
  block(x,y,9*j,302-12*j,217-10*j,8.5,stone)
  block(x,y,9*j+8.48,303-12*j,218-10*j,.62,washed)
 block(x,y,36,201,121,18,walls[6])
 for i in [-1,1]:
  for j in [-1,1]:
   X=x+i*99;Y=y+j*61;cyl(X,Y,34,24,20,ivory,24)
   cyl(X,Y,54,24.6,1.6,glow,24);cyl(X,Y,55.6,23,9,washed,24)
   for k in range(16):cyl(X+23*cos(k*pi/8),Y+23*sin(k*pi/8),55,.8,10,gold,8)
   shell(X,Y,64,22,18)
  for n in range(2):
   a=0 if n==0 else 90
   length=102 if n==0 else 65
   for u in range(-length+4,length,6):
    X,Y=place(x,y,a,u,i*(64 if n==0 else 103))
    cyl(X,Y,36,1.8,18,washed,12)
    if u%12:cyl(X,Y,51,2.3,3,gold,12)
   for Z,H,M in [(53.9,1.7,ivory),(55.6,.6,glow),(56.2,1,gold)]:
    block(*place(x,y,a,0,i*(63 if n==0 else 102)),Z,length*2,10,H,M,a)
  for k in range(12):block(x,y+i*(93-2.2*k),27+k*.8,44,2.3,.82,ivory)
 cyl(x,y,53,57,19,washed,64)
 for j in range(48):
  X=x+56*cos(j*pi/24);Y=y+56*sin(j*pi/24)
  cyl(X,Y,54,2,20,ivory,10)
  cyl(X,Y,70,2.5,3,gold,10)
 for z,r,m in [(54,59,stone),(56,60,glow),(72,60,copper),(74,55,glow)]:cyl(x,y,z,r,2,m,64)
 shell(x,y,76,54,46)
 for sgn in [-1,1]:
  for i in range(16):
   X=x+sgn*125;Y=y+i*8-60
   bush(X,Y,36,4.6,8+rnd()*6)
   if i%3==1:cyl(X,Y,36,1,6,glow,8)
 if night:
  for i in range(8):
   a=i*pi/4;lamp('POINT',(x+79*cos(a),y+79*sin(a),65),18300,(1,.59,.28),6)

 if shot=='city':
  # Fresnel shield, rain scattering confined to the limb.
  m=D.materials.new('Shield');m.use_nodes=True;t=m.node_tree
  mix=node(t,'MixShader');clear=node(t,'BsdfTransparent');rim=node(t,'Emission')
  value(rim,'Color',(1,.84,.69,1));value(rim,'Strength',1.9)
  back=node(t,'NewGeometry').outputs['Backfacing']
  field=node(t,'Math');field.operation='SUBTRACT';field.use_clamp=True
  link(t,mathnode(t,'MULTIPLY',node(t,'Fresnel').outputs[0],.46),field.inputs[0]);link(t,back,field.inputs[1])
  link(t,field.outputs[0],mix.inputs[0]);link(t,clear.outputs[0],mix.inputs[1]);link(t,rim.outputs[0],mix.inputs[2]);link(t,mix.outputs[0],t.nodes.get('Material Output').inputs['Surface'])
  bpy.ops.mesh.primitive_uv_sphere_add(segments=128,ring_count=64,radius=216,location=(x,y,6))
  obj=bpy.context.object;obj.scale.z=.83;obj.data.materials.append(m);obj.visible_shadow=False
  for poly in obj.data.polygons:poly.use_smooth=True

def buildings():
 global state
 for id,p in lots.items():
  state=p['variant'];x,y,z,w,d,a,t=[p[k] for k in ['x','y','z','w','d','yaw','type']];h=3*p['storeys']
  dist=hypot(x-eye.x,y-eye.y)
  if street and (dist>1700 or ((x-eye.x)*look.x+(y-eye.y)*look.y< -50 and dist>80)):continue
  if t=='SuperTower':spire(p);continue
  if t=='Commons':hall(x,y);continue
  if t=='NightMarket':
   if not market:
    for side in [-1,1]:
     X,Y=place(x,y,a,side*13,0)
     for j in range(7):
      XX,YY=place(X,Y,a,0,-45+15*j)
      block(XX,YY,0,14,14.96,12,walls[2+(j%3)],a)
      block(XX,YY,12,14.1,15,.5,stone,a)
      if j%3==1:cyl(XX,YY,12,1.5,3,steel,8)
     for j in range(-48,50,4):
      XX,YY=place(x,y,a,side*4.2,j)
      block(XX,YY,0,1.7,3,.98,glow,a);block(XX,YY,2.3,2,3,.31,rust,a)
    for key,(u,v,Z,k,f) in p["lights"].items():
     if '.string' in key:block(*place(x,y,a,0,v),Z,11,.3,.38,glow,a)
   continue
  if t=='Palace':
   if not street:palace(x,y)
   continue
  if t=='Sunhouse':
   for i in range(6):
    X=x+(i%3-1)*83;Y=y+(i//3-.5)*84;R=29 if i!=1 else 46
    cyl(X,Y,0,R,17,steel,24);cyl(X,Y,14,R+.2,1,glow if i<2 else dark,24);dome(X,Y,17,R,R,ivory,24)
   continue
  if t in ['Park','Plaza','Yard','Plantation','Paddy']:
   if p['district']=='DC':continue
   block(x,y,z-1.04,w,d,1,plaza if t in ['Plaza','Yard'] else green[1],a)
   if not street and t!='Plaza':
    for i in range(12 if t=='Park' else 5):bush(*place(x,y,a,(rnd()-.5)*w,(rnd()-.5)*d),z,2+rnd()*4)
   continue
  if t in ('Stilt','Shack','Wharf','BoatMarket'):
   block(x,y,-.2,w,d,.7,stone,a)
   for j in [-1,1]:
    X,Y=place(x,y,a,j*w*.3,0)
    for k in [-1,1]:
     X1,Y1=place(X,Y,a,0,k*d*.29)
     block(X1,Y1,.5,w*.44,d*.44,3+rnd()*2,rust,a)
     block(X1,Y1,5.45,w*.47,d*.48,.26,pick([steel,stone,blue,rust]),a)
   if rnd()<.5:block(x,y,5.8,2,1,1,glow,a)
   for s in [-1,1]:
    for j in [-1,1]:cyl(*place(x,y,a,s*w*.45,j*d*.44),-3,.4,3.9,dark,6)
   continue
  if t=='ShopRow':d=14
  if t=='Resort':
   lean=.28+rnd()*.67
   for i in range(0,h//3):
    X,Y=place(x,y,a,(i-h/6)*lean,0);block(X,Y,i*3-5,w,d,3,walls[5],a);block(X,Y,i*3-2,w+5,d+5,.43,stone,a)
    for s in (-1,1):
     for j in range(0,w,5):block(*place(X,Y,a,j-w/2,s*(d/2+1.4)),i*3-5,.75,1,3,ivory,a)
   for i in range(16):bush(*place(X,Y,a,rnd()*w-w/2,(rnd()-.5)*d),h-5,2+rnd()*4)
   for j in range(0,w,4):
    if rnd()<.55:continue
    X1,Y1=place(X,Y,a,j-w/2,-d/2);cyl(X1,Y1,h-5,.52,2+rnd()*5,stone,8)
   if w>=20:block(X,Y,h-5,9,8,3.4,steel,a)

   continue
  face=walls[1] if t in ('Exchange','Office') else walls[0] if t=='HighRise' else pick([walls[2],walls[3],walls[4]])
  if p['era']=='Concord':face=ivory
  if street and t in ['Arcology','VertFarm','Megablock']:
   if shot=='B3_street':
    for u in range(0,int(w),4):
     X,Y=place(x,y,a,u-w*.5,-d*.46)
     block(X,Y,z,1.32,1.39,h+1.2,stone,a)

  if t=='Checkpoint':
   for sign in [-1,1]:
    X=x+sign*9;block(X,y,0,8,11,8,ivory);block(X,y,8,8.5,11.5,.6,gold);dome(X,y,8.6,3.6,3,gold)
   block(x,y,5.5,14,4,1.8,ivory)
   for sign in [-1,1]:block(x+sign*5,y-1,0,1,5,6,stone)
   continue
  if t=='Resort':z=-2
  if t in ['Megablock','VertFarm','Arcology']:
   block(x,y,z-1,w*.82,d*.7,h+1,walls[6],a)
   for j in range(5,h,10):
    block(x,y,z+j,w,d,1.2,ivory,a)
    for s in [-1,1]:
     for k in range(int(w/2)):
      bush(*place(x,y,a,(rnd()-.5)*w,s*d*.44),z+j+1,2+3*rnd())
    for s in [-1,1]:
     for k in range(int(d/4)):
      X,Y=place(x,y,a,w*s*.485,(rnd()-.5)*d)
      bush(X,Y,z+j+1,1+rnd()*4,2+rnd()*4)
      if k%2:bush(X,Y,z+j-4,1.24,9)
   for s in [-1,1]:
    for side in [-1,1]:
     block(*place(x,y,a,w*s*.43,d*side*.26),z,w*.085,d*.084,h+3,ivory,a)
   for k in range(28):bush(*place(x,y,a,w*(rnd()-.5),d*(rnd()-.5)),z+h+.2,1+rnd()*4)

  else:
   block(x,y,z-3,w,d,h+3,face,a)
   if h>=20 and not street:
    for u in range(1+int(w/12)):
     X,Y=place(x,y,a,-w*.44+u*10,d*.499)
     block(X,Y,z,1.3,1.4,h+1,stone,a)
    for j in range(2):
     block(x,y,z+j*4,w+1.4,d+1.4,3.9,walls[3],a)
   if p['district'] in ('ST','FU') and t!='Resort':
    for u in range(int(w/12)):
     X,Y=place(x,y,a,(u+.5)*12-w*.5,0)
     block(X,Y,z+h+1,11,d*.9,2.6,steel,a)
   if h>21:
    for j in range(9,h,9):block(x,y,z+j,w+.8,d+.8,.47,stone,a)
    for s in [-1,1]:
     for u in [-1,1]:block(*place(x,y,a,w*.48*s,d*.48*u),z,1.5,1.5,h+1,stone,a)
  if shot=='B3_street' and dist<157 and h>15:
   for sgn in [-1,1]:
    for i in range(2,w,4):
     X,Y=place(x,y,a,i-w*.5,d*.5*sgn)
     block(X,Y,z,.34,.93,h,stone,a)
     for j in range(4,min(35,h),6):
      if (i+j)%8==0:continue
      X,Y=place(x,y,a,i-w*.5+1,d*.5*sgn)
      block(X,Y,z+j,2.71,1.98,.21,stone,a)
      block(*place(X,Y,a,0,sgn*.72),z+j+.22,2.71,.16,.8,steel,a)
    for i in range(2,d,5):
     block(*place(x,y,a,w*.5*sgn,i-d*.5),z,.83,.41,h+1,stone,a)
  block(x,y,z+h,w+1,d+1,.8,stone,a)
  if p['district']=='FU' and t in ('Refinery','Factory','PowerPlant'):
   for i in range(1+(t=='PowerPlant')):
    X,Y=place(x,y,a,w*.28,i*13);H=(36 if t!='Factory' else 11)+26*rnd()
    cyl(X,Y,z+h,3.3,H,stone,16,1.9);cyl(X,Y,z+h+H,2,2,rust);cyl(X,Y,z+h+H+2,.55,1,red)
    for k in [5,10,15]:cyl(X,Y,z+h+H-k,2.3,1.6,rust)
   for i in range(1+int(rnd()*3)):
    X,Y=place(x,y,a,-w*.25,(i-1)*min(16,d*.29));H=6+rnd()*11
    cyl(X,Y,z+h,6,H,steel,16);dome(X,Y,z+h+H,5.9,1.84,stone)
    cyl(X,Y,z+h+H-.68,6.2,.49,gold,16)
   for i in range(3):block(*place(x,y,a,-w*.12+i*1.7,0),z+h+3.56,1.14,d*.96,1.13,rust,a)
  if p['district']=='HA' and not street:
   for side in [-1,1]:
    for j in range(3,h,6):
     X,Y=place(x,y,a,(rnd()-.5)*w*.73,d*.5*side)
     block(X,Y,z+j,3.56,1.79,.26,stone,a);block(X,Y,z+j+2.3,3.7,1.45,.24,pick([rust,blue,steel]),a)
   for j in range(2):
    block(*place(x,y,a,w*(rnd()-.5)*.6,0),z+h+.8,3.5,3,1.6,pick([rust,blue,stone]),a)
   if rnd()<.42:cyl(*place(x,y,a,w*.34,d*.28),z+h+.8,1.46,3.16,blue,12)
   if rnd()<.6:bush(*place(x,y,a,-w*.5,d*.46),z,2.6+rnd()*2,7)
  for i in range(int(min(w/5,7))):
   X,Y=place(x,y,a,(rnd()-.5)*w*.72,(rnd()-.5)*d*.72)
   block(X,Y,z+h+.8,2+rnd()*4,2+rnd()*4,1+rnd()*4,pick([steel,dark,stone]),a)
  if t=='Tenement' and p['roof']=='CT_P_WaterTower':
   cyl(x,y,z+h,1.55,4,steel);cyl(x,y,z+h+4,1.7,.93,stone,12,.27)
  if h>35:
   cyl(x,y,z+h,1.2,6,steel);cyl(x,y,z+h+6,.31,7+12*rnd(),dark,6);cyl(x,y,z+h+13,.49,1,red)
farland();ground();transit();buildings();flush()
if street:exec(open('tools/street.py').read())
flush()
print('City assembled',len(D.objects),flush=True)
if light=='three':exec(open('tools/lights.py').read())
else:bpy.ops.render.render(write_still=True)
