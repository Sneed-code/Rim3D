import sys,os,json,glob
R='/home/user/rim3d'; sys.path.insert(0,R+'/tools/citygen/district')
os.chdir(R)
import bpy, kit
GL={'LITWIN','LITPANE','PANE','AV_GLASS','PANELGLASS','SR_Glass','TOWERGLASS'}
def rects(ob,names,ymin=-9):
    me=ob.data; ok=set(i for i,m in enumerate(me.materials) if m and any(m.name.split('.')[0].startswith(n) for n in names))
    fs=[p for p in me.polygons if p.material_index in ok]
    out=[]
    for p in fs:
        v=[me.vertices[i].co for i in p.vertices]
        out.append([min(q.x for q in v),min(q.z for q in v),max(q.x for q in v),max(q.z for q in v),min(q.y for q in v)])
    ch=True
    while ch:
        ch=False; new=[]
        for r in out:
            for q in new:
                if r[0]<q[2]+.13 and r[2]>q[0]-.13 and r[1]<q[3]+.13 and r[3]>q[1]-.13:
                    q[:]=[min(q[0],r[0]),min(q[1],r[1]),max(q[2],r[2]),max(q[3],r[3]),min(q[4],r[4])]; ch=True; break
            else: new.append(r[:])
        out=new
    return [[round(v,2) for v in r] for r in out if r[2]-r[0]>.2 and r[3]-r[1]>.2]
P=kit.all_pieces(); book=json.load(open(R+'/data/city/district_pieces.json'))['pieces']
import re
res={}
for n,f in P.items():
    if not re.match(r'(DX_(Win|Door|Log|Lou|Entry|Shop|Shut|Wall|Sheet|Cage)|ST_(Face|Under)|CC_(Face|Arc|Screen)|PA_(Face|Under)|HG_Face|FU_Face|DC_(Face|Under)|RM_)',n): continue
    s=set(book.get(n,{}).get('slots',[]))
    try: ob=f().build(n)
    except Exception as e: print('ERR',n,e); continue
    g=rects(ob,GL); d=rects(ob,{'PAINTWOOD','DARKWOOD','SHUTTER','IRON'})
    d=[q for q in d if q[1]<.3 and q[3]>1.8 and q[2]-q[0]>.6]
    if n.startswith('RM_') and not g: continue
    res[n]={'glass':g,'door':d}
for p in glob.glob('/work/CityDistrict/borrowed/SR_*LOD0.glb'):
    n=os.path.basename(p)[:-9]
    if not re.match('SR_(Window|Wall|Balc)',n): continue
    bpy.ops.object.select_all(action='DESELECT'); before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=p)
    for ob in set(bpy.data.objects)-before:
        if ob.type=='MESH': print(n,[m.name for m in ob.data.materials],ob.rotation_euler[:], [round(c,2) for c in ob.dimensions]); res[n]={'glass':rects(ob,{'SR_Glass','Glass','LITPANE','PANE'}),'door':[]}
json.dump(res,open('/work/s/open.json','w'))
for k,v in sorted(res.items()): print(k,'G',v['glass'][:6],len(v['glass']),'D',v['door'][:3])
