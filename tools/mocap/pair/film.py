"""Today next to fixed, two very different people a motion: blender -b -P film.py -- [still] [names]; frames go to PAIR_WORK/fr."""
import os, sys
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from rule import *
import rend as R, bpy
from mathutils import Vector
# name, motion, lead, partner, from, seconds
SEG=[('hug1','Hug','bigman','smallwoman',.4,4.0),('hug2','Hug','tallman','bigwoman',.8,3.0),('cuddle','Cuddle','bigman','smallwoman',0.,4.0),
     ('propose','Propose','tallman','bigwoman',5.6,4.2),('chat','Chat','bigman','smallwoman',2.0,3.4),('argue','Argue','tallman','smallwoman',1.5,3.0)]
FPS=15
def poses(s):
    _,m,a,b,t0,n=s; a,b=who(a),who(b); k=dict(seat=.42) if m=='Cuddle' else {}; out=[]; w=Two(m,a,b,at=(1.25,0),fps=30,**k)
    for j in range(20): w.at_(max(0,t0-(20-j)/30))
    for i in range(int(n*FPS)):
        t=t0+i/FPS; q=pair(m,a,b,t,at=(-1.25,0),**k); f=w.at_(t); w.at_(t+.5/FPS); out.append([x[1:] for x in q+f])
    return out
def tex(name,scale,rot=(0,0,0)):
    m=bpy.data.materials.new(name); m.use_nodes=True; N=m.node_tree; b=next(x for x in N.nodes if x.type=='BSDF_PRINCIPLED'); b.inputs['Roughness'].default_value=.7
    t=N.nodes.new('ShaderNodeTexImage'); t.image=R.img(f'{WORK}/ph/{name}.jpg'); c=N.nodes.new('ShaderNodeTexCoord'); p=N.nodes.new('ShaderNodeMapping'); p.inputs['Scale'].default_value=(scale,)*3
    N.links.new(c.outputs['UV'],p.inputs[0]); N.links.new(p.outputs[0],t.inputs[0]); N.links.new(t.outputs[0],b.inputs['Base Color']); return m
def setup(w=1120,h=520,s=8):
    R.start(w,h,s); R.room(1.7); R.cam((0,-6.0,1.45),(0,0,.93),42)
    p=[o for o in bpy.data.objects if o.type=='MESH']; p[0].data.materials[0]=tex('wood_floor_deck',18); p[1].data.materials[0]=tex('plastered_wall_02',16)
def sofas():
    out=[]
    for x in(-1.25,1.25):
        a=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=WORK+'/ph/sofa.gltf'); n=[o for o in bpy.data.objects if o not in a]; bpy.context.view_layer.update()
        P=[o.matrix_world@Vector(c) for o in n if o.type=='MESH' for c in o.bound_box]; lo=[min(p[i] for p in P) for i in range(3)]; hi=[max(p[i] for p in P) for i in range(3)]
        print('SOFA',lo,hi); e=bpy.data.objects.new('e',None); R.sc.collection.objects.link(e)
        for o in n:
            if o.parent is None: o.parent=e
        e.location=(x-(lo[0]+hi[0])/2,.22,0); e.scale=(min(1,2.0/(hi[0]-lo[0])),1,1); out+=n
    return out
if __name__=='__main__':
    W=sys.argv[sys.argv.index('--')+1:]; stills=W[0]=='still'; W=W[1:] if stills else W
    setup(); F={}; S=sofas()
    for s in SEG:
        if W and s[0] not in W: continue
        P=poses(s); X=np.array([[x[1] for x in f] for f in P]); acc=np.linalg.norm(np.diff(X,2,axis=0),axis=-1).max(axis=(0,2)); print('JUMP',s[0],acc.round(3))
        for i,n in enumerate((s[2],s[3])*2):
            if (i,n) not in F: F[i,n]=R.Fig(who(n))
        use=[F[i,n] for i,n in enumerate((s[2],s[3])*2)]
        for f in F.values():
            for o in f.o: o.hide_render=f not in use
        for o in S: o.hide_render=s[0]!='cuddle'
        os.makedirs(WORK+'/fr',exist_ok=True); R.sc.camera.data.lens=48 if s[0]=='cuddle' else 42
        for i in([len(P)//2] if stills else range(len(P))):
            for f,x in zip(use,P[i]): f.set(*x)
            R.shot(f'{WORK}/{"st_" if stills else "fr/"}{s[0]}_{i:03d}.jpg')
