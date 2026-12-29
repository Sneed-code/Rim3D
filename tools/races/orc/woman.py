"the woman's body from the same two sheets: SEX=f python3 woman.py"
import numpy as np,lab as L,ref,solve as Q,body as Y,sys
S=L.S
ARM=[([(944,290),(949,322),(952,360),(959,397),(962,412),(957,431),(949,460),(944,501),(935,527),(923,549)],1),([(1023,290),(1022,312),(1018,342),(1016,368),(1009,397),(1007,420),(999,449),(981,490),(968,520),(967,542)],-1)]
def before(s):
    import rules_before; L.MR.RACES['before']=rules_before.ORC; return L.MR.shapes(L.H,'before',s)
def start(k=.35,extra=.9):
    p=L.base('f'); a=lambda n:L.asset('mh_builds','f_'+n); sh=before('f'); return p+L.muscular('f')*.9+k*a('massive')+extra*(a('muscle_torso')+a('muscle_arms')+a('muscle_legs'))+.4*a('bigboned')+1.15*sh['hands']+.8*sh['feet']
def cut(v,rP):
    x,y=rP.T
    if v=='front': return ~((abs(x-ref.CF)<113)&(y<577))&(y>300)
    if v=='back': return ~((abs(x-ref.BX)<46)&(y<482))&(y>262)
    return ~((x>1016)&(y<505))&(y>240)&~((x>925)&(x<1015)&(y<480))
def stage(P,n,far,lap):
    q,A=L.pose(P,ref.turns(P,POSE)); q=q[:S]; nr=Q.normals(q); rows=[]; use=(Y.wh<.35)&(Y.hand<.25)
    for v in('front','back','side'):
        m=Q.rmask(v); rP,rN=Q.contour(m); k=cut(v,rP); vs=use if v!='side' else use&(Y.arm<.3); fc=Y.fa((Y.wh<.6)&((Y.arm<.5)|(v!='side'))); rows+=Q.match(q,nr,v,np.where(vs)[0],fc,rP[k],rN[k],m.shape,far)
    rP,rN=Q.lines(ARM); al=(Y.arm>.5)&Y.left&(Y.hand<.6); rows+=Q.match(q,nr,'side',np.where(al&use)[0],Y.fa((Y.arm>.3)&Y.left&(Y.hand<.5)),rP,rN,m.shape,far)
    D=Q.sym(Q.solve(rows,lap=lap)); print(n,len(rows),'gap cm',round(np.abs([r[2] for r in rows]).mean()*100,2),flush=True); P=P.copy(); P[:S]+=np.einsum('vji,vj->vi',A[:S],D); return P
POSE=dict(up=(.075,.01,-.279),low=(.035,-.12,-.24),hand=(-.01,-.06,-1.))
if __name__=='__main__':
    P=start(); 
    for n,(far,lap) in enumerate([(.09,40),(.07,30),(.06,20),(.05,12),(.04,8),(.03,5),(.03,3)]): P=stage(P,n,far,lap)
    j=L.joints(P); a,b=j['neck_01'],j['head']; z=P[:,2]; w=np.clip((z-a[2]+.01)/.03,0,1)*np.clip((b[2]+.03-z)/.04,0,1)*(abs(P[:,0])<.12); print('neck',a,b); P[:,0]*=1+.32*w; np.save('bodyf_plain.npy',P)
    import flesh; P=flesh.feet(P); P,m=flesh.onbody(P); np.save('flesh_f.npy',m); np.save('bodyf.npy',P)
