import sys,os,json,subprocess,numpy as np,lab as L,ref,hide,extras as X,headview as V
from PIL import Image
def data(P,P0,tag,hair=True,**k):
    q,_=L.pose(P,ref.turns(P)); s=hide.sheet(); f=hide.Fig(s,P); parts=[X.eyes(q,P0,**k.get('eye',{})),X.tusks(**k.get('tusk',{}))]; d={}
    if hair:
        H,r,(T,a)=X.topknot(f,count=k.get('count',24000)); parts.append(X.wrap(T,a)); d.update(hair=H,hairr=r,haircol=np.array([.010,.008,.007]))
    np.savez(f'/tmp/{tag}.npz',p=q[:L.S],faces=L.H.faces,uv=L.H.uv[L.H.uv_faces].reshape(-1,2),parts=len(parts),**{f'part{i}':np.array(v,dtype=object) for i,v in enumerate(parts)},**d)
def views(kind,tag):
    out=[]
    if 'h' in kind: out+=[{k:v for k,v in j.items() if k not in('p','sub')} for j in V.jobs(None,tag,views=('front','side','q'))]
    if 'b' in kind: out+=[{k:v for k,v in ref.job(None,v,f'/tmp/v_{tag}{v}.png').items() if k not in('p','sub')} for v in('front','side','back')]
    return out
def render(tag,vs,tex='/tmp/tex',**k):
    # several Blenders at once: one a view
    ps=[]
    for i,v in enumerate(vs): json.dump(dict(data=f'/tmp/{tag}.npz',tex=tex,views=[v],**k),open(f'/tmp/{tag}_{i}.json','w')); ps.append(subprocess.Popen(['blender','-b','-t','2','--python','render.py','--',f'/tmp/{tag}_{i}.json'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True))
    for p in ps:
        o=p.communicate()[0]
        if 'RENDERDONE' not in o: print(o[-1500:])
def sheet(tag,out,h=1000):
    T=[]
    for v in('front','side','back'):
        f,box=ref.REF[v]; r=Image.open(f).convert('RGB').crop(box); m=Image.open(f'/tmp/v_{tag}{v}.png').convert('RGBA'); w=Image.new('RGBA',m.size,(255,)*4); w.alpha_composite(m); T+=[r,w.convert('RGB')]
    T=[t.resize((int(t.width*h/t.height),h)) for t in T]; W=Image.new('RGB',(sum(t.width for t in T),h)); x=0
    for t in T: W.paste(t,(x,0)); x+=t.width
    W.save(out)
if __name__=='__main__':
    P=np.load(os.environ.get('ORC','orc1.npy')); P0=L.base('m'); kind=sys.argv[1]; data(P,P0,'a'); vs=views(kind,'a'); render('a',vs[:3]); 
    if vs[3:]: render('a',vs[3:])
    if 'h' in kind: V.paste('a','h2.png',False,True,('front','side','q'))
    if 'b' in kind: sheet('a','s2.png')
