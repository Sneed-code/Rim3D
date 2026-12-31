"""The real Blender steps on a stand-in body: cloth lifted (mh_build_keys.lift_off_skin), the body's shapes for suits (dump_body), a plate shell bent by
suit_builds.suit_keys. SEX=m python3 cloth_blend.py writes the data and starts Blender on itself"""
import sys,os,json,numpy as np
D='/tmp/cb.npz'
if '--' not in sys.argv:
    import subprocess; sys.argv=['x','MuscleTee']; src=open('cloth.py').read(); src=src[:src.index("    race=sum(R.values())")]+"    break\n"; exec(src)
    N=['Heavy','Muscular','Massive','BigBoned','Obese','FatBelly']; ks={n:K.T(s,n) for n in N}; ks['RaceOrcBody']=R['body']; ks['RaceOrcHead']=R['head']
    J=L.joints(B); bi=L.W[:S].argsort(1)[:,-4:]; o=dict(p=B[:S],T=T,cp=base['p'],cf=f,bones=np.array(L.BN),heads=np.array([J.get(b,np.zeros(3)) for b in L.BN]),bi=bi,bw=np.take_along_axis(L.W[:S],bi,1))
    for n,d in ks.items(): o['b_'+n]=d[:S]; o['c_'+n]=make(d,g)['p']-base['p']
    np.savez(D,**o); r=subprocess.run(['blender','-b','--python',__file__,'--'],capture_output=True,text=True); print(r.stdout[-2500:],r.stderr[-1500:]); sys.exit()
import bpy; sys.path.insert(0,'/home/user/rim3d/tools/makehuman'); import mh_build_keys as MK,suit_builds as SB
d=np.load(D); bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene; names=[str(b) for b in d['bones']]
a=bpy.data.armatures.new('a'); rig=bpy.data.objects.new('rig',a); sc.collection.objects.link(rig); bpy.context.view_layer.objects.active=rig; bpy.ops.object.mode_set(mode='EDIT')
for b,h in zip(names,d['heads']): e=a.edit_bones.new(b); e.head=h; e.tail=h+[0,0,.05]
bpy.ops.object.mode_set(mode='OBJECT')
def mesh(n,p,f,pre):
    m=bpy.data.meshes.new(n); m.from_pydata(p.tolist(),[],f.tolist()); o=bpy.data.objects.new(n,m); sc.collection.objects.link(o); o.shape_key_add(name='Basis')
    for k in d.files:
        if k.startswith(pre): o.shape_key_add(name=k[2:],from_mix=False).data.foreach_set('co',(p+d[k]).astype(np.float32).ravel())
    return o
body=mesh('body',d['p'],d['T'],'b_'); g=mesh('tee',d['cp'],d['cf'],'c_'); body.parent=rig; m=body.modifiers.new('a','ARMATURE'); m.object=rig
for i,b in enumerate(names): body.vertex_groups.new(name=b)
for v in range(len(d['p'])):
    for b,w in zip(d['bi'][v],d['bw'][v]):
        if w>0: body.vertex_groups[int(b)].add([v],float(w),'REPLACE')
before=np.empty(len(d['cp'])*3); g.data.shape_keys.key_blocks['RaceOrcBody'].data.foreach_get('co',before)
MK.lift_off_skin(body,[g],female=False); after=before.copy(); g.data.shape_keys.key_blocks['RaceOrcBody'].data.foreach_get('co',after); print('CLOTH race shape moved at most mm',np.abs(after-before).max()*1e3)
MK.dump_body(rig,body,'/tmp/builds.npz'); skin=SB.Skin('/tmp/builds.npz'); print('KEYS',list(skin.keys))
# a breastplate: the trunk's own surface 2.5 cm out
p=d['p']; T=d['T']; n=np.cross(p[T[:,1]]-p[T[:,0]],p[T[:,2]]-p[T[:,0]]); N=np.zeros_like(p); [np.add.at(N,T[:,i],n) for i in range(3)]; N/=np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9)
z=p[:,2]; pick=np.isin(T,np.nonzero((z>1.0)&(z<1.42)&(abs(p[:,0])<.17))[0]).all(1); ids,t=np.unique(T[pick],return_inverse=True); t=t.reshape(-1,3); q=p[ids]+N[ids]*.025; e=np.concatenate([t[:,[0,1]],t[:,[1,2]]])
b,h=SB.part_weights(names,d['bi'][ids],d['bw'][ids]); k=SB.suit_keys(q,e,b,h,skin,skin.points); print('SUIT',{n:round(float(np.linalg.norm(v,axis=1).max()*1e3)) for n,v in k.items()})
W={'Heavy':.15,'Muscular':.62,'Massive':.38,'BigBoned':.8,'RaceOrcBody':1,'RaceOrcHead':1}; bn=p+sum(d['b_'+n]*w for n,w in W.items()); n=np.cross(bn[T[:,1]]-bn[T[:,0]],bn[T[:,2]]-bn[T[:,0]]); N=np.zeros_like(p); [np.add.at(N,T[:,i],n) for i in range(3)]; N/=np.maximum(np.linalg.norm(N,axis=1,keepdims=True),1e-9)
for lab,skip in(('with the race shape',()),('without',('RaceOrcBody','RaceOrcHead'))):
    c=q+sum(k[n]*w for n,w in W.items() if n in k and n not in skip); off=((c-bn[ids])*N[ids]).sum(1); print('SUIT',lab,'stands off the skin, mm: least',round(off.min()*1e3),'5 %',round(np.percentile(off,5)*1e3),'mean',round(off.mean()*1e3),'sunk in',round(float((off<0).mean())*100),'%')
