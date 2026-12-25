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
S.render.compositor_device='CPU';S.render.threads_mode='FIXED';S.render.threads=4
S.render.engine='CYCLES';S.cycles.samples=int(smp);S.cycles.use_denoising=True;S.cycles.max_bounces=3 if street else 2
S.cycles.use_light_tree=True;S.cycles.diffuse_bounces=1;S.cycles.glossy_bounces=2;S.cycles.sample_clamp_indirect=4
S.render.resolution_x=res;S.render.resolution_y=round(res*9/16);S.render.resolution_percentage=100
S.render.use_persistent_data=(light=="three");S.render.use_simplify=True;S.cycles.texture_limit_render='2048' if street and res>=1200 else '1024' if res>=1000 else '256'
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
sky=((.13,.21,.43) if shot=="B3_street" else (.044,.066,.119)) if night else (.39,.55,.84) if dusk else (.64,.81,1.08)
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
 deep=ramp(t,bank,[(.29,(.74,.63,.54)),(.43,(.38,.36,.35)),(.56,(.16,.19,.25)),(.72,(.055,.076,.125))])
 hot=ramp(t,bank,[(.28,(12,4.9,1.32)),(.44,(3.3,1.73,.76)),(.51,(2.2,.87,.29)),(.56,(.74,.39,.24)),(.65,(.25,.21,.23))])
 dist=node(t,'VectorMath');dist.operation='DISTANCE';link(t,uv,dist.inputs[0]);value(dist,1,(.082,.929,0))
 d=dist.outputs['Value']
 skyblend=node(t,'MixRGB');link(t,mathnode(t,'MULTIPLY',d,2.25),skyblend.inputs[0]);link(t,hot,skyblend.inputs[1]);link(t,deep,skyblend.inputs[2])
 disk=ramp(t,d,[(.009,(32,18,10)),(.013,(5,2,.38)),(.034,(2,.74,.24)),(.145,(.02,.01,.01))])
 diskblend=node(t,'MixRGB');diskblend.blend_type='ADD';value(diskblend,0,.9);link(t,skyblend.outputs[0],diskblend.inputs[1]);link(t,disk,diskblend.inputs[2])
 height=node(t,'SeparateXYZ');link(t,uv,height.inputs[0])
 fall=mathnode(t,'SUBTRACT',height.outputs['Y'],.776)
 fall=mathnode(t,'MULTIPLY',fall,8);fall.node.use_clamp=True
 haze=node(t,'MixRGB');link(t,fall,haze.inputs[0]);value(haze,1,(.39,.44,.55,1));link(t,diskblend.outputs[0],haze.inputs[2])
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
mist.depth=420 if shot=='B3_street' else 3900 if street else 12700 if shot=='city' else 9600 if shot=='C4' else 7800;mist.falloff='LINEAR'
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
value(mix,7,(*((.034,.067,.126) if night else (.42,.48,.59) if dusk else (.64,.81,1.04)),1))
if shot=='B3_street':value(mix,7,(.083,.16,.35,1))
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
railLight=mat('Edge strip','ffbb77',.35,0,6 if night else 3.4)
red=mat('Beacon','ff3914',.2,0,18 if night else 2)
water=mat('Lagoon','106875',.18,.28)
t=mats[water].node_tree;b=t.nodes.get('Principled BSDF')
link(t,ramp(t,noise(t,.003),[(.24,rgb('14304a')),(.52,rgb('20626b')),(.76,rgb('45b7ab'))]),b.inputs[0]);bump(t,b,noise(t,.47,5),.77,.55)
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
 link(t,im.outputs[0],b.inputs['Base Color']);value(b,'Emission Color',(1,.5,.18,1));link(t,mathnode(t,'MULTIPLY',im.outputs[1],.86 if night else .78 if dusk else .045),b.inputs['Emission Strength']);return m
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
 if shot=='B3_street' and 112<=hypot(x-eye.x,y-eye.y)<390 and z>6:
  # Plant the silhouettes visible over the covered walk on the actual ledges.
  if (y-eye.y)>abs(x-eye.x)*1.1:
   yaw=(x*7.3+y*4.8)%360
   if h and h>8:kit('TC_Vine',x,y,z+5.2,yaw,(1.3,1.3,1.25),near=False)
   else:kit('TC_Tree',x,y,z-.12,yaw,min(1.45,r*.31),near=False)
   return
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
exec(open('tools/surfaces.py').read())
exec(open('tools/instance.py').read())
if shot in ('city', 'B3'):exec(open('tools/coast.py').read())
if not street and night:exec(open('tools/night_grid.py').read())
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
    cyl(x,y,-3,18,h,shore,7,9);bush(x,y,h-3,8+rnd()*8)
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
   boat_wake(x,y,a,i)
   block(x,y,-2,12,3.3,1.7,pick([rust,blue,stone]),a)
   block(x,y,-.3,4.2,2.8,1.7,ivory,a)
   cyl(x,y,1.4,.143,5,steel,8)
   if i%5==0:cyl(x,y,6.4,.24,.4,glow,8)
 for tri in data['triangles']:
  geom([(*p,-.32) for p in tri],[(0,1,2)],earth)
 for l in data['land']:
  for p,q in zip(l,l[1:]):line(p,q,-2.3,5,2.3,shore)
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
    if night or dusk:block(*place(x,y,a,0,off),z,1.05,1.05,.85,cyan if k>=3600 else glow)
    if l['kind'] in ('Street','Boulevard','Lane') and rnd()<.52:
     X,Y=place(x,y,a,0,off);bush(X,Y,terrain(X,Y),2+rnd()*2)
def spire(p):
 x,y,h,a=p['x'],p['y'],p['storeys']*3,p['yaw']
 R=p['w']*.5
 # Transfer deck and sheltered concourse under the independent bearing sectors.
 cyl(x,y,0,R-5.5,11.8,dark,96)
 cyl(x,y,11.8,R,.2,stone,96)
 for i in range(60):
  theta=radians(a)+tau*i/60
  X=x+(R-2)*cos(theta);Y=y+(R-2)*sin(theta)
  count=128 if street and hypot(X-eye.x,Y-eye.y)<72 else 32
  cyl(X,Y,0,.72,11.8,stone,count,1.4)
  for h1 in [.5,5.8,11.55]:
   bead=.79+.061*h1
   if count==128:
    cyl(X,Y,h1,bead-.026,.026,gold,count,bead)
    cyl(X,Y,h1+.026,bead,.088,gold,count)
    cyl(X,Y,h1+.114,bead,.026,gold,count,bead-.026)
    cyl(X,Y,h1-.024,bead-.04,.024,steel,count)
   else:cyl(X,Y,h1,bead,.14,gold,count)
  if i%2==1:cyl(X,Y,11.23,1.47,.16,glow,20)
  X=x+(R-5)*cos(theta);Y=y+(R-5)*sin(theta)
  if shot in ('C3_street','close') and x==2060 and sin(theta)<-.55:continue
  for j in range(4):
   block(X,Y,3*j,4.6,.27,2.82,walls[6],degrees(theta)+90)
   block(X,Y,3*j+2.84,4.7,.38,.16,gold,degrees(theta)+90)
 for z0 in [12.09,15.02,17.92]:
  for i in range(96):
   def rim(u):return (x+(R+.04)*cos(tau*u/96),y+(R+.04)*sin(tau*u/96),z0)
   beam(rim(i),rim(i+1),.089,glow if z0!=15.02 else gold,6)
 block(x,y,12,26,26,h-12,walls[5],a)
 for j in range(18,h,3):
  f=j/3
  r=24+(R-26)*(max(0,46-f)/40)**2+10*(max(0,f-h/3+24)/24)**2
  cyl(x,y,j,18.36,3,dark,36)
  if j%9==0 or j<36 or j>=h-18:
   cyl(x,y,j,r-1.97,.48,stone,48)
   cyl(x,y,j+.48,r-1.96,.18,glow if j%18==0 else gold,48)
 for j in range(12):
  t=radians(a)+tau*(j+.5)/12
  X=x+29*cos(t);Y=y+29*sin(t)
  if j%3==0:
   cyl(X,Y,h, .3,7,steel,8);cyl(X,Y,h+7,.53,.9,red,8)
  if not street:
   for k in range(4):
    T=t+.22*rnd();X=x+31*cos(T);Y=y+31*sin(T)
    bush(X,Y,h-2,3+rnd()*3)
    if k==1:kit('TC_Vine',X,Y,h+1,degrees(T)+90,2.4)
    if k%2:bush(X,Y,h-10-rnd()*15,1.8,26)
clocklit=mat('Etched clock','fde3af',.4,0,1.45)
halllit=mat('Civic glass','ffc47e',.28,.33,.88)
def hall(x,y):
 z=0
 block(x,y+7,0,29,18,.5,stone)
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
 for i in range(8):cyl(x+1.72*cos(i*pi/4),y+2+1.72*sin(i*pi/4),11.2,.15,3.35,ivory)
 dome(x,y+2,14.55,2.07,1.55,gold);cyl(x,y+2,16.1,.22,1.55,gold,10,.04)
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
 block(x,y,36,201,121,13.98,walls[6])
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
 cyl(x,y,48,25,1.98,ivory,64)
 for sgn in [-1,1]:
  for i in range(16):
   X=x+sgn*125;Y=y+i*8-60
   bush(X,Y,36,4.6,8+rnd()*6)
   if i%3==1:cyl(X,Y,36,1,6,glow,8)
 if night:
  for i in range(8):
   a=i*pi/4;lamp('POINT',(x+79*cos(a),y+79*sin(a),65),18300,(1,.59,.28),6)

def buildings():
 global state
 for id,p in lots.items():
  state=p['variant'];x,y,z,w,d,a,t=[p[k] for k in ['x','y','z','w','d','yaw','type']];h=3*p['storeys']
  dist=hypot(x-eye.x,y-eye.y)
  if street and (dist>1700 or ((x-eye.x)*look.x+(y-eye.y)*look.y< -50 and dist>80)):continue
  installed(id,p)
  if t=='SuperTower':spire(p);continue
  if t=='Commons':hall(x,y+7);continue
  if t=='NightMarket':
   if not market:
    for side in [-1,1]:
     X,Y=place(x,y,a,side*13,0)
     for j in range(7):
      XX,YY=place(X,Y,a,0,-45+15*j)
      block(XX,YY,0,14,14.96,12,walls[2+(j%3)],a)
      block(XX,YY,12,14.1,15,.5,stone,a)
      if j%3==1:cyl(XX,YY,12,1.5,3,steel,8)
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
   if shot=='city' or (shot=='B3' and dist<1500):
    cluster_decks(x,y,w,d,a,p['variant'])
    continue
   block(x,y,-.2,w,d,.7,stone,a)
   for j in [-1,1]:
    X,Y=place(x,y,a,j*w*.3,0)
    for k in [-1,1]:
     X1,Y1=place(X,Y,a,0,k*d*.29)
     block(X1,Y1,.5,w*.44,d*.44,5.06,rust,a)
     # Galvanised pitched sheets with a capped ridge, shaded hatch and projecting eave.
     W=w*.232;L=d*.233;H=5.55;rise=.72+rnd()*1.21
     def local(u,v,h):return (*place(X1,Y1,a,u,v),h)
     skin=pick([steel,stone,blue,rust,ivory])
     for side in (-1,1):
      geom([local(side*W,-L,H),local(side*W,L,H),local(0,L,H+rise),local(0,-L,H+rise)],[(0,1,2,3) if side==1 else (3,2,1,0)],skin)
      geom([local(-W,side*L,H),local(W,side*L,H),local(0,side*L,H+rise)],[(0,1,2)],rust)
     block(X1,Y1,H+rise,.2,2*L,.13,steel,a)
     block(*place(X1,Y1,a,0,-d*.221),1.07,W*.95,.17,2.9,dark,a)
     block(*place(X1,Y1,a,0,-d*.25),3.97,W*1.27,d*.11,.15,skin,a)
     if rnd()<.4:block(*place(X1,Y1,a,0,-d*.229),3.52,W*.8,.16,.28,glow,a)
   if rnd()<.5:block(x,y,5.8,2,1,1,glow,a)
   for s in [-1,1]:
    for j in [-1,1]:cyl(*place(x,y,a,s*w*.45,j*d*.44),-3,.4,3.9,dark,6)
   continue
  if t=='ShopRow':d=14
  if t=='Resort':
   if shot=='city' or (shot=='B3' and dist<1500):
    flooded_hotel(x,y,w,d,h,a,p['variant'])
    continue
   lean=.28+rnd()*.67
   for i in range(0,h//3):
    X,Y=place(x,y,a,(i-h/6)*lean,0);block(X,Y,i*3-5,w,d,3,walls[1],a);block(X,Y,i*3-2,w+5,d+5,.51,ivory,a)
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
   block(x,y,z-1,w,d,1,asphalt,a)
   continue
  if t=='Resort':z=-2
  if t in ['Megablock','VertFarm','Arcology']:
   block(x,y,z-1,w*.82,d*.7,h+1,walls[6],a)
   for j in range(15,h,15):
    block(x,y,z+j,w,d,1.2,ivory,a)
    if street and dist<130:
     block(*place(x,y,a,0,-d*.49),z+j-.46,w,.56,.46,stone,a)
     for u in range(1,w-1,4):
      beam((*place(x,y,a,u-w*.5,-d*.345),z+j-2.48),(*place(x,y,a,u-w*.5,-d*.5-2.3),z+j-.16),.135,steel,8)
      block(*place(x,y,a,u-w*.5,-d*.50-1.35),z+j-.18,.26,2.7,.18,stone,a)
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
   if t=='Garrison' and w>=120:
    # Recess behind the assembled marble skin. Keep the elevation of the roof walk.
    block(*place(x,y,a,0,.4),z-3,w,d-.8,h+3,face,a)
    for side in (-1,1):
     block(*place(x,y,a,0,side*(d/2-1)),z+h+.8,w-2,1,1.3,ivory,a)
     block(*place(x,y,a,side*(w/2-1),0),z+h+.8,1,d-2,1.3,ivory,a)
     for i in range(-5,6):
      X,Y=place(x,y,a,i*9,side*28)
      block(X,Y,z+h+.8,8.8,6,.83,stone,a)
      if i%3:
       bush(X,Y,z+h+1.63,3.25,6)
      else:
       block(X,Y,z+h+1.63,7.6,5,2.6,steel,a)
       for k in [-2,0,2]:block(*place(X,Y,a,k,0),z+h+4.23,1.7,4.8,.18,blue,a)
     for end in (-1,1):
      X,Y=place(x,y,a,end*(w/2-9),side*(d/2-9))
      cyl(X,Y,z+h+.8,7,5.4,ivory,16)
      cyl(X,Y,z+h+6.2,7.32,.61,gold,16)
      dome(X,Y,z+h+6.81,6.95,3.8,copper)
    for k in (-1,1):block(*place(x,y,a,k*22,0),z+h+.8,12,36,.5,blue,a)
   else:block(x,y,z-3,w,d,h+3,face,a)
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
  lid=[stone,steel,stone,rust,stone,dark][p['variant']%6] if p['district']=='HA' else stone
  block(x,y,z+h,w+1,d+1,.8,lid,a)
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

  if h>35:
   cyl(x,y,z+h,1.2,6,steel);cyl(x,y,z+h+6,.31,7+12*rnd(),dark,6);cyl(x,y,z+h+13,.49,1,red)
if street:exec(open('tools/street.py').read().split('# ASSEMBLE')[0])
farland();ground();network();buildings();flush()
if street:exec(open('tools/street.py').read().split('# ASSEMBLE')[1])
build_instances();light_budget()
flush()
import resource,atexit
atexit.register(lambda: print('Peak KiB',resource.getrusage(resource.RUSAGE_SELF).ru_maxrss,flush=True))
print('City assembled',len(D.objects),flush=True)
if light=='three':exec(open('tools/lights.py').read())
else:bpy.ops.render.render(write_still=True)
