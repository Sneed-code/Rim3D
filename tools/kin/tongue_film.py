"""Pictures and films of a kin panting, licking its lips or its hand, without Unreal: the game's own parts mesh and body on the skeleton,
moved by the rules' own numbers (colony::BodyLife, a csv of its pose per frame) and the same steps as PawnLifeNode.cpp and PawnActor.cpp.
blender -b --python tongue_film.py -- kin sex folder blend csv view first last step width samples"""
import bpy,sys,os,math,numpy as np; from mathutils import Vector
kin,sex,DIR,BLEND,CSV,VIEW,A0,A1,ST,WI,SP=sys.argv[sys.argv.index('--')+1:][:11]
# FACES=file.json: one face after another (name -> ARKit unit weights as the game sets them) in place of the csv's frames
FACES=__import__('json').load(open(os.environ['FACES'])) if os.environ.get('FACES') else {}
src=open('/home/user/kin/gv_blend.py').read().replace("gp/f.blend","").replace("'/home/user/kin/'","BLEND").replace("'gp/","DIR+'/").replace('sys.argv[sys.argv.index(\'--\')+1:][:5]',"kin,sex,DIR+'/x','0',''")
src=src.replace("parts.parent=None; parts.shape_key_clear()","RIG=parts.parent; KEYS={k.name:np.array([p.co[:] for p in k.data]) for k in parts.data.shape_keys.key_blocks if k.name in[*('Face_AK_'+u for f in FACES.values() for u in f),'Basis','Face_AK_jawOpen','KinTongueReach','KinTongueHang','KinTongueUp','KinTongueSide','KinEarBackL','KinEarBackR']}; VG=[g.name for g in parts.vertex_groups]; PW=np.zeros((len(parts.data.vertices),len(VG)),'f4')\nfor v in parts.data.vertices:\n    for g_ in v.groups: PW[v.index,g_.group]=g_.weight\nbn=[(b.name,b.parent.name if b.parent else None,np.array(b.head_local[:])/100) for b in RIG.data.bones]\nparts.parent=None; parts.shape_key_clear(); at_=parts.data.attributes.new('orig','INT','POINT'); at_.data.foreach_set('value',np.arange(len(parts.data.vertices)))")
src=src[:src.index("for n in views.split(',')")].replace("(.6,.6,.6)); nt.links.new(q,b.inputs['Base Color'])","(.6,.6,.6)); q=tongue_(nt,kind,z.outputs[2],q,b); nt.links.new(q,b.inputs['Base Color'])")
def tongue_(nt,kind,c,q,b):
    "the buds of KinArtCommandlet.cpp's tongue"
    u=no(nt,'ShaderNodeUVMap',uv_map='Strands'); s_=no(nt,'ShaderNodeSeparateXYZ'); nt.links.new(u.outputs[0],s_.inputs[0]); M=lambda o,x,y:math_(nt,o,x,y); qy=M('MULTIPLY',s_.outputs[1],135.); qx=M('ADD',M('MULTIPLY',s_.outputs[0],19.),M('MULTIPLY',M('FLOORED_MODULO',M('FLOOR',qy,0.),2.),.5))
    bx=M('SUBTRACT',M('FRACT',qx,0.),.5); by=M('SUBTRACT',M('FRACT',qy,0.),.5); d=M('SQRT',M('ADD',M('MULTIPLY',bx,bx),M('MULTIPLY',by,by)),0.); h=M('SUBTRACT',1.,M('DIVIDE',d,.5)); nz=no(nt,'ShaderNodeTexNoise'); nz.inputs['Scale'].default_value=140
    sh=M('MULTIPLY',M('ADD',.95,M('MULTIPLY',h,.10)),M('ADD',.30,M('MULTIPLY',nz.outputs[0],1.25))); v=no(nt,'ShaderNodeVectorMath',operation='SCALE'); nt.links.new(c,v.inputs[0]); nt.links.new(sh,v.inputs[3]); is_=M('GREATER_THAN',kind,7.); bu=no(nt,'ShaderNodeBump'); bu.inputs['Distance'].default_value=.00016; nt.links.new(M('MULTIPLY',is_,.8),bu.inputs['Strength']); nt.links.new(h,bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
    b.inputs['Subsurface Radius'].default_value=(.004,.0012,.0008); b.inputs['Subsurface Scale'].default_value=1.; nt.links.new(M('MULTIPLY',is_,.08),b.inputs['Subsurface Weight']); nz.inputs['Detail'].default_value=6; nt.links.new(M('MULTIPLY',is_,.35),b.inputs['Coat Weight']); b.inputs['Coat Roughness'].default_value=.18; TW.append(is_); return mix(nt,is_,q,v.outputs[0])
TW=[]; exec(src.replace("math_(nt,op,a,b_)","math_(nt,op,a,b_)"),globals())
E=lambda v:v/np.linalg.norm(v)
par={n:p for n,p,_ in bn}; hd={n:h for n,_,h in bn}; kids={}; [kids.setdefault(p,[]).append(n) for n,p,_ in bn]
def under_(b): return [b]+[y for x in kids.get(b,[]) for y in under_(x)]
UN={n:under_(n) for n in hd}
def rot(ax,deg):
    a=math.radians(deg); x,y,z=ax; K_=np.array([[0,-z,y],[z,0,-x],[-y,x,0]]); return np.eye(3)+math.sin(a)*K_+(1-math.cos(a))*K_@K_
def between(a,b):
    a,b=E(a),E(b); c=np.cross(a,b); n=np.linalg.norm(c); return np.eye(3) if n<1e-9 else rot(c/n,math.degrees(math.atan2(n,a@b)))
def slerp(R,t):
    ang=math.acos(np.clip((np.trace(R)-1)/2,-1,1)); 
    if ang<1e-6: return np.eye(3)
    return rot(E(np.array([R[2,1]-R[1,2],R[0,2]-R[2,0],R[1,0]-R[0,1]])),math.degrees(ang)*t)
class Pose_:
    def __init__(s): s.R={n:np.eye(3) for n in hd}; s.T={n:np.zeros(3) for n in hd}
    def at(s,b): return s.R[b]@hd[b]+s.T[b]
    def turn(s,b,R):
        if b not in hd: return
        p=s.at(b)
        for k_ in UN[b]: s.R[k_]=R@s.R[k_]; s.T[k_]=R@s.T[k_]+p-R@p
    def aim(s,b,c,d): s.turn(b,between(s.at(c)-s.at(b),np.array(d,float)))
X,Y_,Z_=np.eye(3); fwd=lambda d:rot(X,d); side_=lambda d:rot(Y_,-d); yaw=lambda d:rot(Z_,-d)   # faces -Y: forward is the top going to -Y
al=hd['middle_01_l']-hd['hand_l']; ou=np.cross(al,hd['pinky_01_l']-hd['index_01_l']); ou=E(ou)*(1 if ou[2]>0 else -1); BACK=al*.75+ou*.022; LIPS=np.array([0,-.155,-.047])
def basis(x,z): x=E(x); z=E(z-(z@x)*x); return np.stack([x,np.cross(z,x),z],1)
def pose(L):
    r,h,u,sd,g_,hy,hp,br,sh,le=L; p=Pose_()
    for s_,q in(('l',1),('r',-1)): p.aim('upperarm_'+s_,'lowerarm_'+s_,(.16*q,.05,-1)); p.aim('lowerarm_'+s_,'hand_'+s_,(.10*q,-.28,-1)); p.aim('hand_'+s_,'middle_01_'+s_,(.02*q,-.22,-1))
    for i,(b,s_) in enumerate((('spine_01',.4),('spine_02',.35),('spine_04' if 'spine_04' in hd else 'spine_03',.25))): p.turn(b,(yaw(hy*.15)@fwd(-br) if i==2 else np.eye(3))@fwd(le*s_))
    p.turn('clavicle_l',rot(Y_,-sh)); p.turn('clavicle_r',rot(Y_,sh)); lv_=-(le-br)*.7
    for b,ys,s_ in(('neck_01',.35,.4),('head',.5,.6)): p.turn(b,yaw(hy*ys)@fwd(lv_*s_-hp*s_))
    if g_>.001:
        S,El,W_=p.at('upperarm_l'),p.at('lowerarm_l'),p.at('hand_l'); lips=p.R['head']@LIPS+p.at('head'); f=p.R['head']@E(LIPS); ah=E(np.array([f[0],f[1],0])); le_=np.cross(ah,Z_)*-1; le_=le_ if le_[0]>0 else -le_; Hr=p.R['hand_l']
        Want=basis(-.80*le_+.42*ah+.20*Z_,Z_-.55*ah)@basis(al,ou).T; Turned=slerp(Want@Hr.T,g_)@Hr; Goal=lips-Want@BACK; To=W_+(Goal-W_)*g_+(.06*le_+.09*ah)*math.sin(g_*math.pi)
        a_,b_=np.linalg.norm(El-S),np.linalg.norm(W_-El); far=np.clip(np.linalg.norm(To-S),abs(a_-b_)+.01,(a_+b_)*.995); ln=E(To-S); To=S+ln*far; asd=E(El-S)*(1-g_)+E(.55*le_-Z_)*g_; pole=E(asd-ln*(asd@ln)); lo=(a_*a_+far*far-b_*b_)/(2*far); bend=S+ln*lo+pole*math.sqrt(max(0,a_*a_-lo*lo))
        p.turn('upperarm_l',between(El-S,bend-S)); e2=p.at('lowerarm_l'); p.turn('lowerarm_l',between(p.at('hand_l')-e2,To-e2)); ax=E(To-e2); D_=Turned@p.R['hand_l'].T; tw=2*math.atan2(np.array([D_[2,1]-D_[1,2],D_[0,2]-D_[2,0],D_[1,0]-D_[0,1]])@ax,1+np.trace(D_)); p.turn('lowerarm_l',rot(ax,math.degrees(tw)*.6)); p.turn('hand_l',Turned@p.R['hand_l'].T)
    return p
JAWS=(.46,.62,.34)
def lbs(P_,W_,names,p):
    out=np.zeros_like(P_); 
    for k_,n in enumerate(names):
        i=np.nonzero(W_[:,k_]>1e-4)[0]
        if len(i) and n in p.R: out[i]+=W_[i,k_][:,None]*(P_[i]@p.R[n].T+p.T[n])
    return out
norm=lambda W_:W_/np.maximum(W_.sum(1,keepdims=True),1e-6)
jo=JO; bw=norm(D['body_w'].astype(float)); bwf=norm(W.astype(float)); bg=list(D['body_g']); orig=np.zeros(len(parts.data.vertices),int); parts.data.attributes['orig'].data.foreach_get('value',orig); KE={k_:v[orig]/100 for k_,v in KEYS.items()}; PW=norm(PW[orig].astype(float)); 
kn=KDTree(len(P1)); [kn.insert(x,i) for i,x in enumerate(P1)]; kn.balance()
def cloth(o_):
    c=np.array([v.co[:] for v in o_.data.vertices]); w_=np.zeros((len(c),bw.shape[1]))
    for i,x in enumerate(c):
        for _,j,d_ in kn.find_n(x,4): w_[i]+=bw[j]/(d_+.004)
    return o_,c,norm(w_)
O={n:bpy.data.objects[n] for n in('body','eyes','tank','trousers')}; CL=[cloth(O['tank']),cloth(O['trousers'])]; EY=np.array([v.co[:] for v in O['eyes'].data.vertices]); parts.scale=(1,1,1)
def put(o_,c): o_.data.vertices.foreach_set('co',c.astype('f4').ravel()); o_.data.update()
rows=np.loadtxt(CSV,delimiter=','); s.cycles.samples=int(SP); w_=int(WI); s.render.resolution_x,s.render.resolution_y=w_,int(w_*1.0)
AA=Vector(Z['c']); VV=dict(face=(-34,0,.80,AA+Vector((0,-.02,-.075))),front=(-8,2,.80,AA+Vector((0,-.02,-.075))),side=(-88,0,.80,AA+Vector((0,-.06,-.075))),bust=(-24,3,1.5,AA+Vector((.03,0,-.13))),bustl=(38,3,1.4,AA+Vector((.03,0,-.13))))
EL=Z['ear'].astype(float); EA=Vector((EL.min(0)+EL.max(0))/2)-Vector((0,0,.012)); VV.update(earf=(12,8,.42,EA),ears=(72,8,.42,EA),earb=(150,14,.46,EA),head=(-24,3,.85,AA+Vector((0,.02,-.02))),back=(158,8,1.,AA+Vector((0,.05,-.02))))
def look(v): y,p_,d,at=VV[v]; y,p_=math.radians(y),math.radians(p_); q=Vector((math.sin(y)*math.cos(p_),-math.cos(y)*math.cos(p_),math.sin(p_))); cam.location=Vector(at)+q*d; cam.rotation_euler=q.to_track_quat('Z','Y').to_euler()
s.render.image_settings.file_format='JPEG'; s.render.image_settings.quality=93; s.render.use_persistent_data=True
for n in('tank','trousers'):   # woven cloth, not a flat colour
    nt=O[n].data.materials[0].node_tree; b=nt.nodes['Principled BSDF']; g_=no(nt,'ShaderNodeTexCoord'); a=no(nt,'ShaderNodeTexNoise'); a.inputs['Scale'].default_value=9; a.inputs['Detail'].default_value=8; w0=[no(nt,'ShaderNodeTexWave',bands_direction=x) for x in 'XZ']
    for x in w0: x.inputs['Scale'].default_value=170; x.inputs['Distortion'].default_value=.6; nt.links.new(g_.outputs['Generated'],x.inputs[0])
    nt.links.new(g_.outputs['Generated'],a.inputs[0]); c=b.inputs['Base Color'].default_value[:3]; h=math_(nt,'MULTIPLY',w0[0].outputs[1],w0[1].outputs[1]); q_=mix(nt,math_(nt,'ADD',math_(nt,'MULTIPLY',a.outputs[0],.9),math_(nt,'MULTIPLY',h,.25)),tuple(x*.45 for x in c),tuple(x*1.7 for x in c)); nt.links.new(q_,b.inputs['Base Color']); bu=no(nt,'ShaderNodeBump'); bu.inputs['Distance'].default_value=.0006; bu.inputs['Strength'].default_value=.6; nt.links.new(h,bu.inputs['Height']); nt.links.new(bu.outputs[0],b.inputs['Normal'])
rows[:,5]*=.3
if FACES: rows=np.repeat(rows[:1],len(FACES),0)
for f_ in range(int(A0),min(int(A1),len(rows)),int(ST)):
    L=rows[f_]; j=float(np.dot(L[:3],JAWS)); p=pose(L); put(O['body'],lbs(P+j*jo+(XO[f_] if FACES else 0),bwf,bg,p)); q_=KE['Basis']+j*(KE['Face_AK_jawOpen']-KE['Basis'])
    for k_,w0 in zip(('Reach','Hang','Up','Side'),L[:4]): q_=q_+w0*(KE['KinTongue'+k_]-KE['Basis'])
    for u,w0 in(list(FACES.values())[f_].items() if FACES else()):
        k_=u if u in KE else 'Face_AK_'+u
        if k_ in KE: q_=q_+w0*(KE[k_]-KE['Basis'])
    put(parts,lbs(q_,PW,VG,p)); put(O['eyes'],EY@p.R['head'].T+p.T['head'])
    for o_,c,w0 in CL: put(o_,lbs(c,w0,bg,p))
    for v_ in VIEW.split(','): look(v_); s.render.filepath=f'{DIR}/{v_}_{f_:03d}.jpg'; bpy.ops.render.render(write_still=True)
