import sys; sys.argv=['x','-11']
exec(open('leon.py').read().split("if __name__")[0])
big=tl==0; skin=near&big&(hm[:,1]<.11)
np.savez('leoskin.npz',p=p,t=t[skin],eye=np.array([p[t[tl==c]].reshape(-1,3).mean(0) for c in(17,56)]))
P={'l':(p,t[skin],(.6,.55,.5)),'e':(p,t[(tl==17)|(tl==56)],(.9,.9,.9)),'tth':(p,t[np.isin(tl,[21,31,20])],(.8,.3,.3))}
scene('lcf',P,dict(front=(0,0)),(0,0,-.03),1,res=[1000,1000],ortho=.17,spp=24)
scene('lcs',P,dict(side=(90,0)),(0,0,-.03),1,res=[1000,1000],ortho=.17,spp=24)
