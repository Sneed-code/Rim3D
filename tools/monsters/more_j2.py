"""Carving and foundry work. All dimensions in metres."""
import os
import numpy as np
from scipy.spatial import cKDTree
from sculpt import V, ball, chain, cone, bend, unit, cut, mark, lathe, on_skin
import pieces as K
from stones import rock, ball_mesh, noise3

look = os.getenv("LOOK", "")
ornament = []


def carving(H, s, horn):
    if s < 0:
        horn = horn[:12]
    chain(horn, np.linspace(.039, .016 if s > 0 else .025, len(horn)) *
          (1 + .115*np.sin(np.arange(len(horn))*2.2)), .008)
    ornament.extend(horn)
    if s < 0:
        p = horn[-1]
        ball(p + (0,.032,.026), (.056,.033,.033), .002, op=cut)
        mark("fresh", p + (0,.006,.011), .026)
    else:
        d = unit(horn[9]-horn[5])
        p = horn[7]
        lathe("lead", p, d, [(.029,-.034),(.036,-.03),(.038,-.026),(.036,-.022),
              (.035,.018),(.036,.021),(.034,.026),(.026,.028)], 32, "Head")
        axis = unit((.75,-1,.22))
        lathe("pin", p, axis, [(.007,.018),(.008,.036),(.012,.038),(.011,.042),(.007,.044),(.0001,.045)], 9, "Head")
        mark("rust", p+axis*.034, .021)
        for t in np.arange(0,.14,.018):
            mark("rust", p+axis*.031 - d*t + (.002,0,-.01), .024)
    # Spiralled temple locks with a narrow raised return along each roll
    for i in range(6):
        p = H + (s*(.084+.007*np.sin(i)), -.084+.045*i, .046-.022*i)
        path = bend([p, p+(s*.039,.032,-.058),p+(s*.048,.084,-.099),
                     p+(s*.022,.109,-.138),p+(s*.013,.089,-.144)], 4)
        chain(path,np.linspace(.034,.011,len(path)),.009)
        chain(path[:14]+(s*.013,-.017,.004),np.linspace(.015,.006,14),.005)
    eye = H+(s*.057,-.136,.023)
    axis = unit((s*.47,-1,.02))
    ball(eye,(.029,.029,.028),.007,op=cut)
    lathe("ivory",eye,axis,[(.013,-.024),(.025,-.009),(.025,.002),(.022,.011),
          (.016,.017),(.013,.018),(.012,.016),(.011,.019),(.009,.02),(.008,.018),(.007,-.005),(.0001,-.007)],36,"Head")
    chain(bend([eye+(s*(-.027),-.022,.009),eye+(0,-.016,.017),
                eye+(s*.028,.004,.027),eye+(s*.05,.048,.015)],6),
          np.linspace(.011,.019,19),.006)
    for i in range(3):
        p=H+(s*(.082-.01*i),-.115-.015*i,.002-.011*i)
        chain(bend([p,p+(s*.025,.023,-.024),p+(s*.026,.069,-.045)],5),.011,.005)
        cone(p+(s*.004,-.013,0),p+(0,.013,0),.007,.005,.002,op=cut)
    for i in range(3):
        p=H+(s*.018,-.145+.031*i,.048+.012*i)
        chain(bend([p,p+(s*.043,.033,.022),p+(s*.079,.091,.023)],4),.014,.007)


def spout(H):
    lathe("lead",H+(0,-.072,-.087),(0,-1,-.065),
          [(.029,0),(.028,.116),(.03,.119),(.03,.126),(.027,.129),
           (.023,.129),(.021,.126),(.022,.12),(.021,0)],36,"Head")


def fluting(rows):
    for j in range(1,8):
        path=rows[j]
        start=3+abs(4-j)
        if np.linalg.norm(path[-1]-path[start]) < .15:
            continue
        # Flutes taper away before the scallop. Shallow barbs catch raking light.
        a=path[start:-1] + (0,-.012,0)
        chain(a,np.linspace(.013,.006,len(a)),.006)
        for k in range(start+1,13,2):
            for side in (-1,1):
                p=path[k-1]*.54+rows[j+side][k-1]*.46
                cone(p+(0,-.01,0),path[k+1]+(0,-.011,0),.006,.009,.005)


def tendons(a,b,r):
    for i in (-1,0,1):
        v=unit((.45*i,-1,.15))
        path=[on_skin(a+(b-a)*t,v,r, -.004,True) for t in np.linspace(.1,.92,17)]
        for p,q in zip(path,path[1:]):
            if p is not None and q is not None and np.linalg.norm(q-p)<.063:
                cone(p,q,.013,.012,.006)


def relief(P,N,marks):
    # Distance to the actual rib and horn centrelines, and ledges overhead.
    x,y,z=P.T
    gilt=np.clip((.046-cKDTree(ornament).query(P)[0])/.016,0,1)
    ix,iy=np.rint(P[:,:2].T/.015).astype(int)
    heights=np.zeros((320,240))
    np.maximum.at(heights,(ix,iy),z)
    from scipy.ndimage import maximum_filter
    drop=maximum_filter(heights,5)[ix,iy]-z
    shelter=np.clip(drop*8,0,1)
    lime=np.zeros(len(P))
    for p in ((.31,-.14,1.78),(-.34,-.16,1.77),(.014,-.61,2.132)):
        lime=np.maximum(lime,np.exp(-np.sum(((P-p)/(.043,.071,.09))**2,axis=1)))
    # millimetre-scale spalling along the unprotected edges
    relief=noise3(P*22,57,3)*.00145 + np.minimum(0,noise3(P*9,11,3)-.95)*.002
    compact={key:np.round(value*1024).astype('f')/1024 for key,value in marks.items()}
    return relief,dict(**compact,gilt=gilt.astype('f'),shelter=shelter.astype('f'),lime=np.round(255*lime).astype("f")/255)

tau=2*np.pi
glass=look=="obsidian"
char=look=="charcoal"


def furnace_plate(c,out,w,h,bone,seed,thick=.05,up=(0,0,1)):
    T=K.turn_to(out,up)
    rng=np.random.default_rng(seed)
    n=16
    u,v,d=ball_mesh(n)[0].T
    p=rock("slag",c,(w,h,thick),bone,seed,T,planes=9 if glass else 14,n=n,
           rough=.025 if glass else .078,keep=.66,round_=.021 if glass else .05,
           marks={"hot":np.clip(.29-1.12*d,0,.86)})
    verts=K.PIECES[-1][1]
    if char:
        verts[:]=c+(verts-c)*((abs(u)**6+abs(v)**6+abs(d)**6)**(-1/6))[:,None]
    if not (glass or char):
        # Scalloped lips around collapsed gas pockets in the outer face.
        x,y,z=((p-c)@T).T
        for j in range(5):
            idx=rng.choice(np.flatnonzero(d>.58))
            r=rng.uniform(.012,.028)
            t=np.hypot(x-x[idx],y-y[idx])/r
            depth=np.where(d>.15,.004*np.exp(-((t-1)*3)**2)-.014*np.exp(-2*t*t),0)
            verts[:]+=depth[:,None]*T[:,2]
        if seed%3:
            # Draw the cooling folds along the actual outer surface
            field=cKDTree(np.c_[x,y,z*.18])
            for j in range(3):
                a=np.linspace(-.64,.61,16)
                b=.28*a+.13*np.sin(5*a+seed)+.13*j-.18
                ds,idx=field.query(np.c_[a*w,b*h,np.full(len(a),.18*thick)],5)
                weights=1/(ds+.002)**2
                line=np.sum(verts[idx]*weights[:,:,None],axis=1)/weights.sum(1)[:,None]
                K.cord("slag",line,.002+.005*np.sin(np.linspace(0,np.pi,len(a))),bone,7)
    if seed%5==0 or (char and seed%2==0):
        q=verts[np.argmax((verts-c)@T[:,2])]
        axis=unit(T[:,2]+rng.uniform(-.62,.62)*T[:,0]+.4*T[:,1])
        K.turned_piece("pin",q-axis*.03,q+axis*.033,
                       [(0,.006),(.78,.008),(.81,.016),(.94,.017),(1,.014),(1.01,.0002)],bone,4 if char else 7)


def section(rows,heat,bone,seed,closed=False):
    """Sweep annular cross sections, marking only the inner wall incandescent."""
    pts=np.asarray(rows).reshape(-1,3)
    m,n=np.shape(rows)[:2]
    F=[]
    for i in range(m if closed else m-1):
        a,b=i*n,((i+1)%m)*n
        for j in range(n):
            k=(j+1)%n
            F.append((a+j,a+k,b+k,b+j))
    if not closed:
        for j in range(1,n-1):
            F.extend([(0,j+1,j),((m-1)*n,(m-1)*n+j,(m-1)*n+j+1)])
    pts+=noise3(pts*18,seed,3)[:,None]*V([.002,.002,.003])
    if seed != 12:
        F=[face[::-1] for face in F]
    K.put("slag",pts,F,bone,{"hot":np.broadcast_to(heat,(m,n)).ravel(),"make":seed*.013})


def funnel():
    # Three helical flights with a common tapered spine. Local x radial, y vertical.
    for i in range(3):
        for tier,(lo,hi,bone) in enumerate(((.23,1.23,"Body"),(1.19,1.59,"Belly"))):
            rows=[]
            for z in np.linspace(lo,hi,64 if not tier else 30):
                a=z*6.3+tau*i/3
                r=.018+.18*z+.016*np.sin(a*3+i)
                w=.026+.043*z
                h=.04+.073*z
                row=[]
                for q in np.arange(14)*tau/14:
                    radius=r+w*np.cos(q)+.036*np.sin(q)
                    row.append((radius*np.cos(a),.045+radius*np.sin(a),z+h*np.sin(q)))
                rows.append(row)
            section(rows,.74*np.clip(.24-np.cos(np.arange(14)*tau/14),0,1),bone,23+i+4*tier)
    rows=[]
    for z in np.linspace(.036,1.18,66):
        r=.006+.151*z**1.45+.014*np.exp(-((z-.062)/.022)**2)
        a=np.arange(28)*tau/28
        rr=r*(1+.126*np.cos(5*a-z*19)+.052*np.sin(9*a+z*28))
        rows.append(np.c_[rr*np.cos(a)+.018*np.sin(z*10),rr*np.sin(a)+.044,z+0*a])
    section(rows,0,"Body",12)
    rng=np.random.default_rng(72)
    for tier,z in enumerate((.25,.53,.83,1.125)):
        for i in range(11+tier):
            a=tau*i/(11+tier)+tier
            r=.113+.245*z
            out=V((np.cos(a),np.sin(a),0))
            rock("slag",out*r+(0,.04,z+.061*np.cos(a+.9*tier)),rng.uniform(.012,.033,3),
                 "Body",600+tier*19+i,K.turn_to(out),n=5,planes=8,
                 marks={"hot":np.clip(-ball_mesh(5)[0][:,2],0,.78)})


def crucible():
    # Separate staves break through the lip. Two narrow gaps look into the pot.
    for i,(start,end) in enumerate(zip([-np.pi,-1.19,-.11,.11,1.19,2.34],
                                       [-1.19,-.11,.11,1.19,2.34,np.pi])):
        split=i in (1,3)
        for upper in range(2 if split else 1):
            rows=[]
            for a in np.linspace(start+.019,end-.019,27):
                eye=2.361+.045*abs(a)
                bottom=eye+.017 if upper else 2.205+.026*np.cos(3*a)
                top=eye-.018 if split and not upper else 2.554+.019*np.sin(5*a)+.035*np.exp(-12*a*a)
                row=[]
                # Vertical then radial inward around the wall, tangent along increasing angle.
                for t,offset in [(0,-.005),(.09,0),(.53,.003),(.81,.005),(.85,.017),(.96,.017),(1,.01),
                                 (1,-.023),(.95,-.038),(.51,-.04),(.06,-.036),(0,-.024)]:
                    z=bottom+t*(top-bottom)
                    r=.113+.18*(z-2.2)+offset
                    lip=.104*np.exp(-10*a*a)*np.clip((z-2.43)/.12,0,1)
                    row.append((r*np.sin(a),-.352-r*np.cos(a)-lip,z))
                rows.append(row)
            section(rows,[.28,0,0,0,0,0,.05,.4,.79,.94,.85,.57],"Head",100+i+upper*11)
    for s in (-1,1):
        T=K.turn_to((s*.5,-1,0),(0,0,1))
        rock("slag",(s*.065,-.426,2.386),(.074,.027,.026),"Head",150+s,T,n=12,
             marks={"hot":np.clip(.96+.04*ball_mesh(12)[0][:,2],0,1)})
    rock("slag",(0,-.35,2.24),(.117,.117,.045),"Head",182,n=10,
         marks={"hot":np.clip(ball_mesh(10)[0][:,2],0,1)})


def salvage():
    # Broken shackle on the wrist and a bent shoe caught in the breast
    for j in range(6):
        a=np.linspace(0,tau,25)
        d=unit((1,.25,0) if j%2 else (-.28,1,0))
        p=V((.914+.018*np.sin(j*.65),-.44-.046*min(1,j*.65),1.023-.047*j))
        K.cord("pin",p+.022*np.cos(a[:,None])*d+.036*np.sin(a[:,None])*V((0,0,1)),.008,"ArmL_Hand",8)
    a=np.linspace(-2.24,2.24,42)
    line=np.c_[-.165+.087*np.sin(a),-.395-.025*np.sin(a),1.856-.109*np.cos(a)]
    K.cord("pin",line,.017+.005*np.cos(3*a),"Chest",8)
    for p in line[3:-2:6]:
        K.turned_piece("pin",p+(0,.061,0),p+(0,-.026,0),[(0,.006),(.7,.008),(.78,.011),(.93,.01),(1,.0001)],"Chest",4)


def stone_claws():
    """Use each nail bed as a frame for a thick hooked, fluted talon."""
    from sculpt import HARD
    for i,(kind,p,faces,b) in enumerate(HARD):
        if kind!="nail":
            continue
        across=unit(p[6]-p[0])
        axis=unit(p[-4]-p[3])
        up=unit(np.cross(across,axis))
        width=np.linalg.norm(p[6]-p[0])*.56
        a=np.arange(14)*tau/14
        rows=[]
        for t,w in ((-.23,.38),(-.11,.95),(.025,1.11),(.08,1.04),(.16,1.08),
                    (.38,.94),(.57,.83),(.76,.63),(.91,.39),(1,.18),(1.025,.04)):
            c=p[3]+t*(p[-4]-p[3])-up*(.008+.014*t**3)
            radius=width*w*(1+.095*np.sin(a*5+.85*t))
            rows.append(c+np.outer(radius*np.cos(a),across)+np.outer(radius*np.sin(a),up))
        f=[(14*j+k,14*j+(k+1)%14,14*j+(k+1)%14+14,14*j+k+14)
           for j in range(len(rows)-1) for k in range(14)]
        HARD[i]=(kind,np.vstack(rows),[q[::-1] for q in f],b)


def keel():
    # Ribs sweep onto the sternum, with pendant leaf-shaped rolls below the neck.
    for s in (-1,1):
        for i in range(6):
            z=1.596-.049*i
            end=.194-.008*i
            points=[]
            for t in np.linspace(0,1,13):
                c=(s*(.024+(end-.024)*t),0,z-.049*np.sin(t*np.pi*.94))
                p=on_skin(c,(0,-1,0),.384,-.004,True)
                if p is not None:
                    points.append(p)
            if len(points)>2:
                chain(points,np.linspace(.013,.018,len(points)),.007)
        for i in range(4):
            x=.07+.043*i
            p=V((s*x,-.26+.011*i,1.704-.005*i))
            path=bend([p,p+(s*.026,-.037,-.032),p+(s*.007,-.052,-.083),
                       p+(-s*.031,-.036,-.138)],5)
            chain(path,np.linspace(.031,.012,len(path)),.012)
            chain(path[2:-2]+(0,-.022,0),.01,.006)


def knuckle(q,d,bone,seed):
    T=K.turn_to(d,(0,-1,0))
    rock("slag",q,(.037,.037,.031),bone,seed,T,n=8,planes=11,rough=.052,
         marks={"hot":np.clip(-ball_mesh(8)[0][:,1]*.81,0,.81)})
    if not glass:
        for j in range(2):
            t=np.linspace(-1.28,1.28,13)
            path=q+np.c_[.034*np.sin(t),.034*np.cos(t),.012*j+.006*t]@T.T
            K.cord("slag",path,.005+np.cos(t)*.002,bone,7)
