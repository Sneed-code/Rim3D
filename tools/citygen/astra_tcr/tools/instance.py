"""Shared, pivot-preserving instances of the imported intact states."""
catalog=json.load(open('data/cities/modules.json'))
layers={uid:rows for file in sorted(glob.glob('tiles/??.layers.json')) for uid,rows in json.load(open(file)).items()}
exec(open('tools/batch.py').read())
assets={}
def kit(name,x,y,z,a=0,scale=1,pitch=0,shear=0,shift=0,near=None):
 dist=hypot(x-eye.x,y-eye.y)
 if street and (x-eye.x)*look.x+(y-eye.y)*look.y < -7 and dist>8:return
 if name in catalog:
  if near is None:
   threshold=126 if name in ['TC_Podium','TC_Spring'] else 38
   if shot=='C3_street' and name in ('TC_Rib','TC_Web'):threshold=135
   near=street and hypot(dist,z-eye.z)<threshold
  if not near:name+='.far'
 assets.setdefault(name,[]).append((x,y,z,a,scale,pitch,shear,shift))
def build_instances():
 base=[n for n in assets if n.startswith(('UR_','SR_'))]
 meshes={}
 def append(path,names):
  with D.libraries.load(os.path.abspath(path),link=False) as (src,dst):
   assert not set(names)-set(src.meshes),set(names)-set(src.meshes)
   dst.meshes=names[:]
  meshes.update(zip(names,dst.meshes))
 if base:append('build/library.blend',base)
 for name in sorted(set(n.split('.')[0] for n in assets)-set(base)):
  append('build/modules/'+name+'.blend',[n for n in [name,name+'.far'] if n in assets])
 # Controlled scattering on the field mesh. Avoid stochastic speckle from
 # stacking the two optical shells at aerial sampling distances.
 for material in D.materials:
  if not material.node_tree:continue
  t=material.node_tree
  bs=next((b for b in t.nodes if b.type=='BSDF_PRINCIPLED'),None)
  if 'Glass__Field' in material.name:
   clear=node(t,'BsdfTransparent');rim=node(t,'Emission');add=node(t,'AddShader')
   # Additive thin-film response, no random selection between layers.
   value(rim,'Color',(.84,.73,.62,1))
   face=node(t,'LayerWeight').outputs['Facing']
   link(t,mathnode(t,'MULTIPLY',mathnode(t,'POWER',face,5),.26),rim.inputs[1])
   link(t,clear.outputs[0],add.inputs[0]);link(t,rim.outputs[0],add.inputs[1])
   link(t,add.outputs[0],t.nodes.get('Material Output').inputs['Surface'])
  if not bs:continue
  if material.name.startswith('M_UR_Glass') and bs.inputs['Alpha'].links:
   for lk in list(bs.inputs['Alpha'].links):t.links.remove(lk)
   value(bs,'Alpha',1);value(bs,'Coat Weight',.35);value(bs,'Coat Roughness',.21)
  if 'Glow__face' in material.name:
   col=bs.inputs['Emission Color'];mul=node(t,'MixRGB');mul.blend_type='MULTIPLY';value(mul,0,1)
   luma=node(t,'RGBToBW');link(t,col.links[0].from_socket,luma.inputs[0]);link(t,luma.outputs[0],mul.inputs[1]);link(t,node(t,'ObjectInfo').outputs['Color'],mul.inputs[2]);link(t,mul.outputs[0],col)
   value(bs,'Emission Strength',1.24)
  if 'Glow__hot' in material.name:value(bs,'Emission Strength',4.3)
  if 'UR_Porcelain' in material.name and bs.inputs[0].links:
   link(t,bs.inputs[0].links[0].from_socket,bs.inputs['Emission Color'])
   value(bs,'Emission Strength',.45 if not night else .23)
 parent=D.objects.new('Survey origin',None);C.link(parent)
 shifted={}
 for n,positions in assets.items():
  if len(positions)>=96 and not any(row[-1] for row in positions):
   scatter(n,meshes[n],positions)
   continue
  for x,y,z,a,s,pitch,shear,shift in positions:
   mesh=meshes[n]
   if shift:
    if (n,shift) not in shifted:
     mesh=shifted[n,shift]=mesh.copy()
     v=np.empty(len(mesh.vertices)*3,np.float32);mesh.vertices.foreach_get('co',v)
     u=v.reshape(-1,3)[:,:2];u*=1+shift/np.maximum(.01,np.linalg.norm(u,axis=1))[:,None]
     mesh.vertices.foreach_set('co',v);mesh.update()
    mesh=shifted[n,shift]
   ob=D.objects.new(n,mesh);C.link(ob)
   sc=(s,)*3 if type(s)!=tuple else s
   if shear:
    # Parent inverse retains affine shear, which TRS decomposition drops.
    mat=Matrix.Diagonal((*sc,1));mat[0][2]=shear if n.startswith('TC_Rib') else 0
    mat[2][0]=shear if not n.startswith('TC_Rib') else 0
    ob.parent=parent;ob.matrix_parent_inverse=Matrix.Translation((x,y,z))@Matrix.Rotation(radians(a),4,'Z')@mat
   else:ob.location=x,y,z;ob.rotation_euler=(0,radians(pitch),radians(a));ob.scale=sc
   if n.startswith('CT_P_BladeSign'):
    ob.color=[(1.46,.14,.036,1),(.16,.91,.62,1),(1.73,.65,.109,1)][int(x*3+y*5)%3]
   if n.startswith('TC_Shield'):ob.visible_shadow=False
 # The importers use unique suffixes for shared images. Unify only identical files.
 images={}
 for im in list(D.images):
  if not im.filepath or im.packed_file:continue
  path=os.path.abspath(bpy.path.abspath(im.filepath));name=os.path.basename(path)
  assert os.path.isfile(path),path
  limit=2048 if street and res>=1200 and ('TC_Catch' in name or 'UR_Trim' in name or 'UR_Fibre' in name or '28_Glow' in name or 'UR_Mineral' in name) else 1024 if street and res>=600 else 256
  for dim in (limit,1024,256):
   file=f'build/mips/{dim}/'+name
   if dim<=limit and os.path.isfile(file):path=os.path.abspath(file);break
  im.filepath=path
  # Matching UR maps sometimes arrive through both kit paths.
  import hashlib
  key=(hashlib.sha1(open(path,'rb').read()).digest() if name.startswith('T_UR_') and 'mips' in path else path,im.colorspace_settings.name)
  if key in images:im.user_remap(images[key])
  else:images[key]=im
 print('Instances',len(meshes),sum(map(len,assets.values())),'images',len(images),flush=True)

def installed(uid,p):
 x,y,a,w,d,z,t=(p[k] for k in ('x','y','yaw','w','d','z','type'))
 distance=hypot(x-eye.x,y-eye.y)
 if uid not in layers or (street and distance>220 and t!='SuperTower'):return
 for n,X,Y,Z,A,*extra in layers[uid]:
  if n.startswith('SR_') and (not market or abs(X-w/2)>9 or n.startswith(('SR_Slab','SR_Roof','SR_Party'))):continue
  if n in ['TC_Web','TC_Spring','TC_Podium','TC_Nursery'] and street and distance>520:continue
  if n=='TC_Web' and not street and distance>3100:continue

  if n=='CT_F_Mosaic' and distance>90 and not (t=='Garrison' and w>=120 and Y<=1 and not street):continue
  if n.startswith(('CT_W_','CT_D_')) and distance>120 and not (t=='Garrison' and w>=120 and not street):continue
  if n in ['TC_Catch','TC_Stool','TC_Stockpot','TC_Produce'] and not market:continue
  if n.startswith('TC_') and t in ['Megablock','VertFarm','Arcology'] and (distance>2350 or street and distance>130):continue
  if t in ['Megablock','VertFarm','Arcology'] and n=='TC_Tree' and X%8==7 and not street:continue
  U,V=X-w/2,Y-d/2
  px,py=place(x,y,a,U,V)
  m=extra[0] if extra else {}
  if n=='TC_Rib':
   kit(n,px,py,z+Z,a+A,shear=(m[1]-m[0])/3)
   continue
  if t=='NightMarket' and street:
   if shot=='stall' and abs(V+18)>11:continue
   if n=='TC_Umbilical':
    for sign in (-1,1):beam((*place(x,y,a,4*sign,V),Z),(*place(x,y,a,6*sign,V),Z),.048,steel)
   if n=='CT_P_FishCrates':
    for i,j,k in [(-.431,-.334,.517),(.431,.317,.517)]:
     kit('TC_Catch',*place(px,py,a+A,i,j),Z+k,a+A,.44)
   if n=='CT_P_LanternString':
    lamp('POINT',(px,py,Z+.08),93,(1,.39,.1),.64)
   if n in ('UR_Counter','CT_P_FoodCart','CT_P_NoodleBar','CT_P_FishCrates'):
    side=1 if U>0 else -1
    lamp('POINT',(*place(x,y,a,side*3.9,V),1.94),81,(1,.53,.26) if V%16<8 else (1,.72,.47),.28)
   if n=='TC_Stockpot' and hypot(px-eye.x,py-eye.y)<10:steam(px,py,Z+.42)
  kit(n,px,py,z+Z,a+A,(1,m.get('scaleY',1),1),shift=m.get('radialShift',0))
def network():
 for tile in tiles.values():
  for group in ('routes','streets'):
   for name,l in tile[group].items():
    for n,x,y,z,a,d,surface,side,*ext in l['fixtures']:
     if n not in catalog:continue
     dist=hypot(x-eye.x,y-eye.y)
     if street:
      if dist>(330 if group=='routes' else 70):continue
     elif group=='streets' and dist>1500:continue
     elif n.startswith(('CT_P_Hydrant','CT_P_Standpipe','TC_Bollard','TC_UnderLight')) and dist>1300:continue
     along,yaw,pitch,sy,sz,shear=(ext+[0,0,0,1,1,0])[:6] if len(ext)>=6 else (0,0,0,1,1,0)
     X,Y=place(x,y,a,along,side)
     kit(n,X,Y,z,a+yaw,(1,sy,sz),pitch,shear)
     if not street and n=='CT_X_Deck':
      for direction in (-1,1):
       block(*place(X,Y,a,0,direction*(12*sy+.045)),z-.65,8.04,.23,.41,railLight if dusk or night else ivory,a)
     if not street and n=='CT_X_MagTrack':
      block(*place(X,Y,a,0,-2.34),z-.45,8.04,.24,.3,cyan,a)
 for l in data['routes'].values():
  if l['kind']=='Wall':
   for j,(x,y,a,z) in enumerate(l['stations'][::2]):
    block(x,y,-2.25,8.1,l['width'],z+8.25,stone,a)
    if j%5==0:cyl(x,y,-2,4,z+11,stone,8)

def light_budget():
 # Small emissive triangles remain visible on camera and in specular paths.
 # Sampling millions of tiny emitters duplicates the grouped light rigs.
 if shot in ('C3_street','close'):
  for light_obj in D.objects:
   if light_obj.type=='LIGHT' and light_obj.data.type=='POINT':light_obj.visible_glossy=False
 for material in D.materials:
  material.cycles.emission_sampling='NONE'
 S.cycles.volume_bounces=0
 S.cycles.volume_step_rate=3
 S.cycles.transparent_max_bounces=8 if not street else 5
