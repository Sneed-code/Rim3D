"""Picture of the game's own way of drawing a kin: the fur painted in the skin (the material's maths, KinMaterials.h, done in numpy on the sheet) and the finished parts mesh."""
import numpy as np,sys,os; from scipy.ndimage import map_coordinates; from PIL import Image
kin=sys.argv[1]; H_=kin=='skink'; os.environ['KIN']='lizard' if H_ else kin; os.environ.update(FACE='human' if H_ else ''); coat=sys.argv[2]; sex=sys.argv[3]; S=4096
def im(p): return np.asarray(Image.open(p)).astype('f4')/255
C=im(f'out/T_Kin{kin.capitalize()}Coat.png'); F=im(f'out/T_Kin{kin.capitalize()}Fur_{sex}.png'); H=im('gp/KinHairs.png')
def samp(T,u,v,wrap=False):
    h,w=T.shape[:2]; return np.stack([map_coordinates(T[...,k],[v*h-.5,u*w-.5],order=1,mode='wrap' if wrap else 'nearest') for k in range(T.shape[2])],-1)
u,v=np.meshgrid((np.arange(S)+.5)/S,(np.arange(S)+.5)/S); u=u.astype('f4');v=v.astype('f4')
fr=lambda x:x-np.floor(x)
def rnd(a,b): return fr(np.sin(a*127.1+b*311.7)*43758.5453)
own=samp(F,u,v); d0=own[...,:2]*2-1; d0[...,1]*=-1; lizard=kin in('lizard','snake','skink')
if lizard:      # the scale sheet is this body's own (lizard.py): no tile, no turning
    q=np.asarray(Image.open(f'out/T_Kin{kin.capitalize()}Scales_{sex}.png')); t,hi,tu=[q[...,k].astype('f4')/255 for k in range(3)]; M=samp(C,u,v)
else:
    CE=110.; T=34.; cu,cv=u*CE-.5,v*CE-.5; bu,bv=np.floor(cu),np.floor(cv); fu,fv=[np.clip((x-.2)/.6,0,1) for x in(cu-bu,cv-bv)]; fu=fu*fu*(3-2*fu); fv=fv*fv*(3-2*fv)
    h=np.zeros((S,S,3),'f4')
    for i in(0,1):
        for j in(0,1):
            x,y=(bu+i+.5)/CE,(bv+j+.5)/CE; L=samp(F,x,y); d=L[...,:2]*2-1; d[...,1]*=-1; bad=np.linalg.norm(d,axis=-1)<.5; d[bad]=d0[bad]; d/=np.maximum(np.linalg.norm(d,axis=-1,keepdims=True),1e-3)
            pu,pv=(u-x)*T,(v-y)*T; a=pu*-d[...,1]+pv*d[...,0]; b=pu*d[...,0]+pv*d[...,1]; q=samp(H[...,:3],a+7*rnd(bu+i,bv+j),-(b)+5*rnd(bv+j,bu+i+3),True); h+=q*((fu if i else 1-fu)*(fv if j else 1-fv))[...,None]
    t,hi,tu=h[...,0],h[...,1],h[...,2]; dn=d0/np.maximum(np.linalg.norm(d0,axis=-1,keepdims=True),1e-3)
    M=samp(C,u+dn[...,0]*(t-.5)*.004,v+dn[...,1]*(t-.5)*.004)
import body; K=body.COATS[coat]; col=lambda n:np.array(K.get(n,K['spot']),'f4'); ss=lambda a,b,x:(lambda q:q*q*(3-2*q))(np.clip((x-a)/(b-a),0,1)); mix=lambda a,b,w:a+(b-a)*w[...,None]
c=np.ones((S,S,3),'f4')*col('base'); g=kin!='panther'
c=mix(c,col('pale'),M[...,2]); c=mix(c,col('warm') if g else col('fill'),M[...,1]*(1 if g else .75)*(K['pattern']!='none')); sp=ss(t-.12,t+.12,M[...,0])*.85 if g else ss(.3,.7,M[...,0]); c=mix(c,col('spot'),sp if K['pattern']!='none' else sp*0); c=mix(c,col('mark'),M[...,3] if not g else M[...,3]*.5)
c*=(tu/.62*(1+(t-.5)*(.44-.26*M[...,2])))[...,None] if lizard else ((.36+1.05*hi)*(.80+.40*t)*(.72+.56*tu))[...,None]; bare=ss(.30,.70,own[...,2]+(0 if lizard else (t-.5)*.4))
a=own[...,3]; sk=np.array(K['skin'],'f4')*1.3; bc=mix(mix(np.zeros((S,S,3),'f4')+.002,col('nose'),np.clip(a*2,0,1)),sk,np.clip(a*2-1,0,1)); c=mix(c,bc,bare)
lin=lambda x:np.where(x<.0031308,x*12.92,1.055*np.clip(x,1e-9,None)**(1/2.4)-.055)
Image.fromarray((np.clip(lin(c),0,1)*255).astype('u1')).save('gp/col.png',compress_level=1); Image.fromarray((np.clip((hi if lizard else hi*.7+tu*.3)*(1-bare),0,1)*255).astype('u1')).save('gp/hei.png',compress_level=1); np.savez('gp/k.npz',**{k:np.array(x) for k,x in K.items() if k!='pattern'})
Image.fromarray((bare*255).astype('u1')).save('gp/bare.png',compress_level=1); Image.fromarray((bare*ss(.05,.14,a)*ss(.5,.3,a)*255).astype('u1')).save('gp/wet.png',compress_level=1)      # wet: the lids' rims, not the nostrils

# the eye sheet: MhKinEyeCode's maths on the eyeballs' own picture (no bending through the cornea)
import eyes; EYE_=1.24 if H_ else 1.95; n=1536; U,V_=np.meshgrid((np.arange(n)+.5)/n,(np.arange(n)+.5)/n); L=U<.5; dx=(U-np.where(L,.293,.707))/(.111*EYE_); dy=(V_-np.where(L,.713,.297))/(.111*EYE_); le=np.where(L,.10,-.10)
q=np.stack([dx*np.cos(le)+dy*np.sin(le),dx*np.sin(le)-dy*np.cos(le)],-1); r=np.hypot(dx,dy); i,o=body.IRIS[coat]; e=eyes.iris(q,i,o,eyes.EYES[kin]['pupil']); w=ss(1.,1.6,r)[...,None]; w=np.array([.02,.013,.009])*(1-w)+np.array([.13,.075,.055])*w; w=np.where(H_,np.array([.36,.28,.19])*(1-.75*np.exp(-((r-1.)/.10)**2))[...,None],w); m=ss(1.02,.985,r)[...,None]
Image.fromarray((np.clip(lin(w*(1-m)+e*m),0,1)*255).astype('u1')).save('gp/eye.png',compress_level=1); K['tip']=body.FOXTIP.get(tuple(K['base']),K['pale']); np.savez('gp/k.npz',**{k:np.array(x) for k,x in K.items() if k!='pattern'})
