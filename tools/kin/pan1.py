from coat import *
import sys,json
VW=dict(front=[0,0],q=[35,5])
def panther(sex,n=130000,expr=None,seed=3):
    G=design(sex); G['Y']=over_eye(G,G['Y']); Y,T,V=G['Y'],G['T'],G['V']; F=fields(G,sex); rng=np.random.default_rng(seed); w=sex=='CreatorFemale'
    t=T[G['near'][T].all(1)]; C,L,k,b=grow_fur(Y,t,F,n,rng)
    fur=np.array([.013,.010,.0085]); 
    # ghost rosettes, a browner undercoat, paler chin and whisker pads
    root=C[:,0]
    base=np.ones((len(C),1))*fur*rng.lognormal(0,.28,(len(C),1)); pale=np.exp(-(((np.abs(root[:,0])-1.4)/1.0)**2+((root[:,2]+8.3)/.9)**2)); base=base*(1+1.2*pale[:,None])
    sk=np.array([.030,.024,.022]); col=np.ones((len(Y),1))*sk; nm=F['nose'][:,None]; col=col*(1-nm)+nm*np.array([.075,.040,.036]); inn=(np.load('vis_'+sex+'.npy')<.10)[:,None]&(np.abs(V[:,:1])<4)&(V[:,2:]<-4.6); col=np.where(inn,[.03,.013,.013],col); ns=G['nostril'][:,None]; ns=np.maximum(np.clip(ns*1.6,0,1),(np.load('vis_'+sex+'.npy')[:,None]<.12)*(F['nose'][:,None]>.2)); col=col*(1-ns)+.002*ns
    rough=np.where(F['nose']>.4,.34,.55)
    S={}; H={}; FF=[q for q in G['F'] if G['near'][q].all()]
    def add(n_,v,f,**kw):
        S[n_+'_v']=np.asarray(v)/100; a=np.empty(len(f),object); a[:]=[tuple(q) for q in f]; S[n_+'_f']=a
        for q,z in kw.items(): S[n_+'_'+q]=z
    add('body',Y,FF,c=col,r=rough); [add('eye%d'%i,v,f,c=c) for i,(v,f,c) in enumerate(eyeballs(G))]
    sz=1.0 if w else .95; Q,EF,out,vv,aa,up=ear(6.4 if w else 5.6,6.2 if w else 6.0,rnd=.8,seat=(5.3,4.4,6.6) if w else (6.0,4.6,5.6),lean=36,turn=30,back=6)
    CC=[C];BB=[base]
    for s_ in(1,-1):
        q,f=(Q,EF) if s_>0 else other(Q,EF); add('ear%d'%(s_>0),q,f,c=np.where(out[:,None]>.5,[.03,.024,.02],[.075,.045,.04]))
        et=tri(f); u=up*[s_,1,1]; N=vnorm(q,et); N*=np.where((N[:,1]>0)==(out>.5),1,-1)[:,None]*1.; D_=unit(np.ones((len(q),1))*u); D_=unit(D_-(D_*N).sum(1)[:,None]*N)
        rim=ss(.75,1.0,np.maximum(np.abs(aa),vv))
        # outside: short and dense; inside: long pale wisps from the front edge
        fo=dict(L=.42+.25*rim-.15*vv,d=D_,N=N,bare=np.where(out>.5,0,1.),lift=.12*np.ones(len(q))); c1,l1,_,_=grow_fur(q,et,fo,int(n*.10),rng); CC.append(c1); BB.append(fur*rng.lognormal(0,.25,(len(c1),1)))
        inn_=unit(np.array([-s_*.35,-.35,.9])); ind=unit(D_*.7+inn_*.6)
        fi=dict(L=(1.0+1.5*np.abs(aa)**2*(1-vv))*(1-.55*vv),d=ind,N=N,bare=np.where(out<.5,np.clip(.55-.5*np.abs(aa),0,.45),1.),lift=.35*np.ones(len(q))); c2,l2,_,_=grow_fur(q,et,fi,int(n*.022),rng,clump=.6); CC.append(c2); BB.append(np.array([.09,.075,.065])*rng.lognormal(0,.3,(len(c2),1)))
    # whiskers
    W=[]
    for s_ in(1,-1):
        for r_ in range(4):
            for j in range(5):
                h=np.array([1.35+.42*j,0,G['nz']-1.15-.32*r_]); z_=np.array([h[0]*s_,G['ny']+.4+.35*j,h[2]]); i=cKDTree(Y).query(z_)[1]; p0=Y[i]; ln=rng.uniform(4.5,8.5)*(.7 if w else 1); d0=unit(np.array([s_*1.0,-.32+.18*j,.12-.16*r_+rng.normal(0,.05)])); tt=np.linspace(0,1,6)[:,None]
                W.append(p0+d0*ln*tt+np.array([0,.25,-.55])*ln*.35*tt**2)
        for j in range(4):
            i=cKDTree(Y).query([s_*(3.2+.35*j),-2.2,2.0])[1]; ln=rng.uniform(2.5,4.); tt=np.linspace(0,1,6)[:,None]; W.append(Y[i]+unit(np.array([s_*(.5+.15*j),-.55,.75]))*ln*tt+np.array([0,.5,-.1])*ln*.4*tt**2)
    S['fur_p']=np.vstack(CC)/100; S['fur_c']=np.vstack(BB); S['wh_p']=np.array(W)/100; S['wh_c']=np.ones((len(W),3))*.55
    return G,F,S
if __name__=='__main__':
    for sex,n_ in(('CreatorFemale','pf'),('CreatorMale','pm')):
        G,F,S=panther(sex); np.savez(n_+'_s.npz',**S)
        J=dict(npz=n_+'_s.npz',out=n_,at=[0,.02,-.025],dist=.72,res=[640,640],spp=24,exp=.9,light=.42,sky=.4,
          meshes=dict(body=dict(bump=900),eye0=dict(coat=1.,rough=.3),eye1=dict(coat=1.,rough=.3),ear0=dict(rough=.6),ear1=dict(rough=.6)),hair=dict(fur=dict(rad=.000055),wh=dict(rad=.00012,rough=.2)),views=VW)
        json.dump(J,open(n_+'.json','w'))
