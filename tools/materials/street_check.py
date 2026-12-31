"""street_check.py [place]: does the condition rule hold on a whole street? Forty equal painted doors in a row: draws their conditions, looks at the picture and says how many are worn and whether two carry the same marks. Real scenes: condition.check(condition.rows(), place)."""
import sys,os; PL=(sys.argv[1:] or ['street'])[0]; sys.argv=[sys.argv[0],'/tmp/street']; import proof; from proof import *; import condition as C, numpy as np; from PIL import Image
def alike(P):
    """pictures of equal pieces: marks = what differs from the middle one of all; the most alike pair, -1 to 1"""
    A=np.stack(P).astype('f'); m=np.median(A,0); D=A-m; D=D-D.mean((1,2),keepdims=True); s=D.std((1,2)); v=(D/np.maximum(s[:,None,None],1e-6)).reshape(len(P),-1); c=v@v.T/v.shape[1]; np.fill_diagonal(c,-1); return c,s
if __name__=='__main__':
    kd.reset(11); B=[]; rows,cols=4,10
    for i in range(rows*cols):
        o=kd.join([box((.9,.05,.9),(0,0,.5),'GreenPaint',.004,grain='z')],f'd{i}'); o.location=(i%cols*1.0,0,i//cols*1.0); B.append(o)
    bpy.context.view_layer.update(); G={o.name:[o] for o in B}; print(C.give(G,PL,3)); [o.__setitem__('ground',o.location.z) for o in B]; R=[('door',b,v[0]['wear'],v[0]['wseed']) for b,v in G.items()]; why=C.check(R,PL)
    kd.stage((52,0,38),3.4,sky=1.); f='/tmp/street.jpg'; W=1500; import surface; X=W//cols; kd.shot(f,(4.5,-40,2.0),(4.5,0,2.0),(W,W*rows//cols),14.25,24,4,.1); im=np.asarray(Image.open(f).convert('L').resize((W,W*rows//cols))); k=int(X*.12)
    P=[im[(rows-1-i//cols)*X+k:(rows-i//cols)*X-k,i%cols*X+k:(i%cols+1)*X-k] for i in range(rows*cols)]; w=[i for i in range(len(P)) if R[i][2]>.15]; c,s=alike([P[i] for i in range(len(P))]); c=c[np.ix_(w,w)]
    if len(w)>1 and c.max()>.6: a,b=np.unravel_index(c.argmax(),c.shape); why.append(f'd{w[a]} and d{w[b]} look the same ({c.max():.2f})')
    from collections import Counter; print('street_check:',dict(Counter(C.name(r[2]) for r in R)),f'most alike pair {c.max() if len(w)>1 else 0:.2f} (at most .60);','; '.join(why) or 'fine'); sys.exit(bool(why))
