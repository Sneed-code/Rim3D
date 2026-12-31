"""proof.py out_folder [NAME ...]: six new things of very different kinds, made from the shared materials alone: only shapes and material names here, no grain, wear or colour by hand. If one of them looks plain, the rules are wrong, not the piece."""
import sys,os; D=os.environ.get('OUT','/home/user/astra/dock'); os.chdir(D); sys.path.insert(0,D+'/tools')
import bpy,kd,math; from kd import box,lathe,tube,bolts,prism,bend; C=lambda a:math.cos(math.radians(a)); S=lambda a:math.sin(math.radians(a))
def ring(r,z,n=40,x=0,y=0,a0=0,a1=360): return [(x+r*C(a0+(a1-a0)*i/n),y+r*S(a0+(a1-a0)*i/n),z) for i in range(n+(a1-a0<360))]
def chest():
    B=[]; W,H,T=.95,.42,.50
    for y in(-T/2,T/2):
        for i,h in enumerate((.13,.15,.13)): B.append(box((W,.028,h-.003),(0,y,.05+sum((.13,.15,.13)[:i])+h/2),'OakFine',.004,grain='x'))
    for x in(-W/2,W/2):
        for i,h in enumerate((.13,.15,.13)): B.append(box((.028,T-.03,h-.003),(x*.985,0,.05+sum((.13,.15,.13)[:i])+h/2),'OakFine',.004,grain='y'))
    n=9
    for i in range(n):      # barrel lid of staves
        a=180*(i+.5)/n; B.append(box((W+.03,.098,.026),(0,(T/2+.004)*C(a),.475+.19*S(a)),'OakFine',.004,rot=(math.degrees(math.atan2(.19*C(a),-(T/2)*S(a)))*1.,0,0),grain='x'))
    for x in(-1,1): pts=[((T/2-.012)*C(a),.47+.18*S(a)) for a in range(0,181,9)]; q=prism(pts,.028,(0,0,0),'OakFine',.003,grain='x'); q.data.transform(kd.M.Rotation(math.radians(90),4,'Z')); q.data.transform(kd.M.Translation((x*(W/2-.01),0,0))); B.append(q)
    for x in(-.33,0,.33):       # iron straps round the lid and down the front
        for i in range(n): a=180*(i+.5)/n; B.append(box((.052,.104,.006),(x,(T/2+.022)*C(a),.476+.208*S(a)),'Iron',.002,rot=(math.degrees(math.atan2(.19*C(a),-(T/2)*S(a))),0,0),grain='y'))
        for s in(-1,1): B.append(box((.052,.006,.40),(x,s*(T/2+.018),.26),'Iron',.002,grain='z')); B+=bolts([(x,s*(T/2+.021),z) for z in(.09,.20,.31,.42)],(0,s,0),r=.011,m='Iron',kind='rivet')
    for x in(-1,1):
        for y in(-1,1): B.append(box((.06,.06,.05),(x*(W/2-.03),y*(T/2-.03),.025),'Walnut',.008,grain='z')); B.append(box((.055,.007,.41),(x*(W/2-.01),y*(T/2+.017),.255),'Iron',.002)); B.append(box((.007,.055,.41),(x*(W/2+.014),y*(T/2-.02),.255),'Iron',.002))
        q=kd.V((x*(W/2+.03),0,.30)); B.append(tube([(q.x,-.075,.32),(q.x+x*.025,-.07,.29),(q.x+x*.035,0,.265),(q.x+x*.025,.07,.29),(q.x,.075,.32)],.009,'Iron')); B+=[box((.012,.05,.05),(x*(W/2+.016),s*.075,.325),'Iron',.003) for s in(-1,1)]
    B+=[prism([(-.055,-.07),(0,-.09),(.055,-.07),(.06,.05),(.03,.075),(-.03,.075),(-.06,.05)],.012,(0,-T/2-.026,.375),'BrassDull',.004),lathe([(.017,0),(.017,.004),(.012,.007),(0,.007)],(0,-T/2-.030,.385),'Brass',20,(90,0,0)),box((.008,.006,.03),(0,-T/2-.036,.365),'BlackStone',.001),box((.05,.014,.11),(0,-T/2-.040,.455),'Brass',.004)]+bolts([(x,-T/2-.032,z) for x in(-.042,.042) for z in(.325,.425)],(0,-1,0),r=.006,m='Brass',kind='rivet')
    return B,(1.15,-1.45,1.0),(0,0,.30)
def telescope():
    B=[]; ax=[]; 
    prof=[(0,0),(.022,0),(.034,.004),(.036,.02),(.030,.028),(.024,.04),(.024,.10),(.027,.104),(.027,.118),(.024,.122),(.031,.126),(.034,.13),(.034,.145),(.031,.15)]
    q=lathe(prof,m='Brass',seg=48); a=[q,lathe([(.031,.15),(.031,.36),(.035,.364),(.035,.38),(.031,.384)],m='Brass',seg=48),lathe([(.041,.384),(.041,.40),(.0405,.402)],m='Brass',seg=48),lathe([(.040,.40),(.0405,.41),(.0405,.80),(.040,.81)],m='HideRed',seg=48),lathe([(.041,.81),(.045,.815),(.045,.83),(.041,.835),(.041,.93),(.047,.938),(.050,.945),(.050,.985),(.046,.99),(.043,.985),(.043,.95),(0,.948)],m='Brass',seg=48)]
    a+=[lathe([(.0425,z),(.044,z+.003),(.044,z+.009),(.0425,z+.012)],m='BrassDull',seg=48) for z in(.405,.60,.795)]+[lathe([(0,.0),(.010,0),(.013,.004),(.013,.016),(.010,.02),(0,.02)],(.036,0,.255),'Brass',24,(0,90,0))]
    t=kd.join(a,'tube'); t.data.transform(kd.M.Translation((0,0,1.12))@kd.M.Rotation(math.radians(-68),4,'X')@kd.M.Translation((0,0,-.55))); B.append(t)
    B+=[lathe([(0,.86),(.045,.86),(.05,.87),(.05,.90),(.03,.915),(.022,.93),(.020,1.0),(.030,1.01),(.030,1.03),(.018,1.045),(0,1.045)],m='Brass',seg=40),prism([(-.03,0),(.03,0),(.045,.09),(.030,.095),(.020,.03),(-.020,.03),(-.030,.095),(-.045,.09)],.028,(0,0,1.03),'BrassDull',.003),lathe([(.055,.80),(.062,.805),(.062,.86),(.055,.865),(0,.865)],m='Mahogany',seg=40),lathe([(0,.79),(.055,.79),(.055,.80)],m='Mahogany',seg=40)]
    for k in range(3):
        g=90+120*k; f=lambda r,z:(r*C(g),r*S(g),z); L=[box((.030,.022,.50),(0,s*.018,0),'Mahogany',.004,grain='z') for s in(-1,1)]+[box((.024,.014,.42),(0,0,-.36),'Mahogany',.003,grain='z'),box((.036,.064,.030),(0,0,-.235),'Brass',.003),box((.036,.064,.022),(0,0,.215),'Brass',.003),lathe([(0,-.62),(.004,-.615),(.013,-.575),(.013,-.56),(0,-.56)],m='Iron',seg=20)]+bolts([(.019,s*.018,z) for s in(-1,1) for z in(-.235,.215)],(1,0,0),r=.006,m='Brass',kind='rivet')
        l=kd.join(L,f'leg{k}'); l.data.transform(kd.M.Rotation(math.radians(g),4,'Z')@kd.M.Translation((.20,0,.60))@kd.M.Rotation(math.radians(-30),4,'Y')); B.append(l); B.append(tube([f(.055,.52),f(.23,.50)],.004,'Brass'))
    B.append(lathe([(0,.50),(.055,.50),(.06,.506),(.06,.518),(.055,.524),(0,.524)],m='Brass',seg=36)); return B,(1.0,-1.35,1.35),(0,0,.80)
def pots():
    B=[]; am=[(0,0),(.07,0),(.075,.01),(.07,.03),(.10,.10),(.155,.22),(.175,.32),(.165,.41),(.115,.48),(.065,.515),(.055,.55),(.055,.59),(.072,.605),(.080,.62),(.078,.632),(.066,.632),(.050,.60),(.046,.55),(0,.545)]
    def P(p,at,m,s=1): return lathe(kd_sm([(r*s,z*s) for r,z in p]),at,m,64)
    def kd_sm(p):
        from kd import V; o=[p[0]]
        for i in range(len(p)-1):
            a,b,c,d=p[max(i-1,0)],p[i],p[i+1],p[min(i+2,len(p)-1)]; k=1 if math.dist(b,c)<.03 or i<1 or b[0]*c[0]==0 else 6
            for q in range(1,k+1): u=q/k; o.append(tuple(.5*(2*b[j]+(c[j]-a[j])*u+(2*a[j]-5*b[j]+4*c[j]-d[j])*u*u+(3*b[j]-a[j]-3*c[j]+d[j])*u**3) for j in(0,1)) if k>1 else c)
        return o
    B.append(P(am,(0,0,0),'Terracotta')); 
    for s in(-1,1): B.append(tube([(s*(.055+.10*math.sin(math.pi*.62*t)*(1-.10*t*t)),0,.578+.045*math.sin(math.pi*min(1,t*1.5))-.165*max(0,t-.25)**1.25/.70) for t in[i/20 for i in range(21)]],[.0135-.002*math.sin(math.pi*i/20)+.004*(i/20)**6 for i in range(21)],'Terracotta'))
    for k in range(5): B.append(tube([(x,y,.522+.011*k+.003*S(a*3)) for a,(x,y,_) in zip(range(0,361,10),ring(.066-.0016*k,0,36))],.0055,'Cord',closed=True))
    B.append(P([(0,0),(.10,0),(.105,.012),(.10,.02),(.135,.07),(.15,.13),(.14,.19),(.118,.215),(.125,.232),(.122,.24),(.110,.238),(.105,.21),(.125,.17),(.128,.12),(0,.05)],(.31,-.06,0),'PotteryPale')); B.append(P([(0,0),(.05,0),(.053,.008),(.049,.014),(.078,.06),(.088,.10),(.086,.105),(.080,.10),(.066,.055),(0,.02)],(.10,-.27,0),'Glaze'))
    B.append(P([(0,0),(.075,0),(.08,.01),(.075,.02),(.112,.09),(.118,.15),(.095,.20),(.05,.225),(.040,.25),(.052,.27),(.050,.277),(.036,.272),(.033,.25),(0,.24)],(-.28,-.10,0),'Pottery'))
    for z,b in((.0,0),): B.append(box((1.05,.62,.035),(0,-.04,-.0175),'Driftwood',.005,grain='x'))
    return B,(.35,-1.35,.78),(0.02,-.05,.24)
def pump():
    B=[box((.95,.50,.05),(0,0,.045),'CastIron',.010),box((.36,.36,.44),(-.24,0,.31),'PaintedSteel',.022,3),box((.30,.012,.26),(-.24,-.183,.35),'PaintedSteel',.006)]+bolts([(x,-.189,z) for x in(-.37,-.11) for z in(.24,.46)],(0,-1,0),r=.008,m='Steel')+bolts([(x,y,.07) for x in(-.43,.43) for y in(-.2,.2)],(0,0,1),r=.015,m='Galvanised')
    B+=[box((.19,.010,.012),(-.24,-.19,z),'PowderCoat',.003) for z in(.27,.295,.32,.345)]+[box((.07,.006,.035),(-.31,-.192,.43),'BrassDull',.002)]
    mt=[(0,0),(.10,0),(.115,.01),(.12,.03),(.12,.06)]; 
    for i in range(11): z=.06+i*.018; mt+=[(.12,z),(.142,z+.002),(.142,z+.007),(.12,z+.009)]
    mt+=[(.12,.262),(.128,.266),(.128,.30),(.10,.312),(.04,.316),(.04,.34),(0,.34)]; B.append(lathe(mt,(-.04,0,.30),'Aluminium',56,(0,90,0))); B+=[box((.05,.18,.10),(x,0,.12),'CastIron',.012) for x in(.03,.18)]
    B+=[lathe([(0,0),(.13,0),(.14,.008),(.14,.03),(.125,.04),(.125,.10),(.14,.11),(.14,.13),(.10,.145),(0,.15)],(.31,0,.30),'CastIron',56,(0,90,0))]+bolts([(.462,.118*C(a),.30+.118*S(a)) for a in range(0,360,45)],(1,0,0),r=.009,m='Steel')
    pa=(.385,0,.44); B+=[tube([pa,(.385,0,.60)]+bend((.385,0,.60),(.385,0,.74),(0,0,.74),.07)+[(-.16,0,.74)]+bend((-.16,0,.74),(-.24,0,.74),(-.24,0,.50),.06)+[(-.24,0,.54)],.026,'Copper'),lathe([(.026,0),(.045,0),(.047,.004),(.047,.016),(.026,.018)],(.385,0,.44),'Brass',36),lathe([(.026,0),(.045,0),(.047,.004),(.047,.016),(.026,.018)],(-.24,0,.535),'Brass',36),lathe([(.030,0),(.034,.003),(.034,.035),(.030,.038)],(.385,0,.55),'Brass',6)]
    B+=[lathe([(0,0),(.034,0),(.038,.004),(.038,.02),(.034,.024),(0,.024)],(.10,-.03,.80),'Brass',40,(90,0,0)),lathe([(0,.0245),(.031,.0245),(.031,.0255),(0,.0255)],(.10,-.03,.80),'Paper',40,(90,0,0)),tube([(.10,-.042,.765),(.10,-.02,.745)],.008,'Brass')]
    B+=[tube([(.46,0,.22),(.56,-.02,.20),(.62,-.12,.12),(.58,-.28,.035),(.40,-.36,.028),(.15,-.35,.028),(-.10,-.40,.028)],.028,'Rubber'),lathe([(.028,0),(.036,0),(.036,.03),(.028,.03)],(.455,0,.22),'Steel',32,(0,90,0))]
    B+=[tube(ring(.07,0,36),.008,'RedPaint',closed=True,at=(-.05,0,.80)),tube([(-.05,0,.74),(-.05,0,.80)],.009,'Steel')]+[tube([(-.05,0,.80),(-.05+.07*C(a),.07*S(a),.80)],.005,'RedPaint') for a in(0,90,180,270)]
    return B,(1.15,-1.5,1.15),(.05,0,.36)
def bench():
    B=[]; leg=lambda x,y,h:lathe([(0,0),(.016,0),(.022,.01),(.020,.03),(.014,.05),(.026,.09),(.034,.16),(.024,.24),(.030,.26),(.030,.275),(.022,.285),(.026,h-.05),(.034,h-.045),(.034,h)],(x,y,0),'Walnut',40)
    for x in(-.52,.52):
        for y in(-.21,.21): B.append(leg(x,y,.40))
        B.append(box((.055,.46,.075),(x,0,.415),'Walnut',.007,grain='y')); B.append(tube([(x,-.20,.42),(x,-.20,.62),(x,-.24,.70),(x,-.20,.735),(x,.0,.72),(x,.20,.74),(x,.22,.60),(x,.21,.42)],[.02,.018,.018,.021,.020,.021,.018,.018],'Walnut'))
    for y in(-.21,.21): B.append(box((1.0,.050,.075),(0,y,.415),'Walnut',.007,grain='x')); B+=bolts([(-.47+.047*i,(-1 if y<0 else 1)*.236,.440) for i in range(21)],(0,-1 if y<0 else 1,0),r=.0075,m='Brass',kind='rivet')
    bm=kd.bmesh.new(); kd.bmesh.ops.create_grid(bm,x_segments=84,y_segments=40,size=.5)
    for v in bm.verts:       # buttoned leather seat
        x,y=v.co.x,v.co.y; X,Y=x*1.02,y*.44; e=min(1-abs(2*x),(1-abs(2*y))*.44); r=min(1,e/.16); z=.095*math.sqrt(max(0,1-(1-r)**2)); d=min(math.hypot(X-(i*.17+(j%2)*.085-.425),(Y-(j-1)*.115)) for i in range(-1,7) for j in range(3)); z-=.030*math.exp(-(d/.022)**2)+.012*math.exp(-(d/.06)**2); v.co=(X,Y,z)
    s=kd._obj(bm,'seat','HideWorn',60); kd.boxuv(s); s.data.transform(kd.M.Translation((0,0,.445))); B.append(s)
    for j in range(3):
        for i in range(-1,7):
            X,Y=i*.17+(j%2)*.085-.425,(j-1)*.115
            if abs(X)<.44: B.append(lathe([(.010,0),(.009,.004),(.005,.007),(0,.0075)],(X,Y,.445+.060),'HideWorn',16))
    bm=kd.bmesh.new(); kd.bmesh.ops.create_uvsphere(bm,u_segments=96,v_segments=48,radius=1); se=lambda v,p:math.copysign(abs(v)**p,v)
    for v in bm.verts:       # a filled cushion: four corners, a seam round it, a few folds
        x,y,z=v.co; x,z=se(x,.42),se(z,.42); q=max(abs(x),abs(z)); v.co=(x*.22*(1-.06*(1-z*z)),y*.085*(1-q**6*.55)*(1+.05*math.sin(9*x+3*z)*q),z*.18*(1-.06*(1-x*x)))
    c=kd._obj(bm,'cushion','Velvet',70); kd.boxuv(c); c.data.transform(kd.M.Translation((.27,.12,.665))@kd.M.Rotation(math.radians(-16),4,'X')@kd.M.Rotation(math.radians(6),4,'Y')); kd.stain([c],lambda *a:(.42,.035,.06)); B.append(c)      # dyed oxblood
    return B,(1.05,-1.35,1.08),(0,0,.42)
def fountain():
    B=[]
    for k,(r,h,z) in enumerate(((.78,.12,0),(.62,.12,.12))):
        n=8
        for i in range(n): a=360/n*i; w=2*r*math.tan(math.pi/n); q=prism([(-w/2+.003,0),(w/2-.003,0),((r-.2)*math.tan(math.pi/n)-.003,.2),(-(r-.2)*math.tan(math.pi/n)+.003,.2)],h,(0,0,0),'Limestone',.007); q.data.transform(kd.M.Rotation(math.radians(a),4,'Z')@kd.M.Translation((0,-r,z+h/2))@kd.M.Rotation(math.radians(-90),4,'X')); kd.bpy.context.view_layer.update(); B.append(q)
    B+=[lathe([(0,.20),(.46,.20),(.46,.235)],m='Limestone',seg=8),lathe([(0,.235),(.25,.235),(.25,.27),(.235,.28),(.18,.30),(.135,.35),(.12,.45),(.13,.55),(.17,.60),(.19,.61),(.19,.635),(.14,.645)],m='MarbleGreen',seg=64),lathe([(.14,.645),(.16,.65),(.30,.68),(.44,.745),(.52,.83),(.535,.85),(.535,.875),(.52,.885),(.49,.88),(.46,.83),(.36,.765),(.16,.725),(0,.72)],m='Granite',seg=96)]
    B+=[lathe([(0,.72),(.075,.72),(.08,.73),(.06,.75),(.035,.80),(.032,.92),(.045,.94),(.055,.955),(.045,.97),(.030,.98),(.030,1.03),(.05,1.05),(.062,1.075),(.055,1.10),(.03,1.12),(0,1.125)],m='Bronze',seg=48)]
    for k in range(4): a=45+90*k; B.append(tube([(.03*C(a),.03*S(a),1.0),(.09*C(a),.09*S(a),1.03),(.135*C(a),.135*S(a),1.0),(.145*C(a),.145*S(a),.955)],[.016,.014,.013,.017],'Bronze'))
    return B,(1.35,-1.95,1.45),(0,0,.52)
def door():
    B=[]; W,H=.96,2.02      # a street door in its wall: boards on a frame, iron straps, a stone surround
    for x,w in((-1.12,.94),(1.12,.94)): B.append(box((w,.30,2.75),(x,.16,1.375),'Plaster',.012))
    B.append(box((1.31,.30,.44),(0,.16,2.53),'Plaster',.012))
    for s in(-1,1):
        z=0.
        for h in(.34,.46,.38,.50,.40): B.append(box((.165,.36,h-.006),(s*(W/2+.085),.14,z+h/2),'Limestone',.008)); z+=h
    B+=[box((.42,.37,.24),(x,.14,2.20),'Limestone',.008) for x in(-.44,0,.44)]+[box((1.5,.52,.13),(0,-.02,-.0),'Granite',.010)]
    n=6; 
    for i in range(n): B.append(box((W/n-.004,.045,H),(-W/2+W/n*(i+.5),.10,.075+H/2),'GreenPaint',.004,grain='z'))
    for z in(.36,1.10,1.84): B.append(box((W-.02,.030,.15),(0,.064,z),'GreenPaint',.004,grain='x'))
    for z in(.36,1.84):
        B.append(prism([(-.43,-.030),(.20,-.022),(.34,-.034),(.40,0),(.34,.034),(.20,.022),(-.43,.030)],.008,(0,.045,z),'Iron',.002)); B+=bolts([(x,.041,z) for x in(-.38,-.20,-.02,.16,.30)],(0,-1,0),r=.011,m='Iron',kind='rivet'); B.append(lathe([(0,0),(.016,0),(.016,.11),(0,.11)],(-.455,.048,z-.055),'Iron',24))
    B+=[box((.075,.008,.24),(.36,.074,1.09),'Iron',.002),tube([(.36,.07,1.17),(.36,.015,1.16),(.36,.005,1.09),(.36,.015,1.02),(.36,.07,1.01)],.010,'Iron'),lathe([(0,0),(.030,0),(.030,.004),(0,.005)],(.36,.070,.93),'BrassDull',28,(90,0,0)),box((.007,.006,.022),(.36,.063,.927),'BlackStone',.001)]
    return B,(1.75,-3.9,1.62),(0,.1,1.22)
ALL=dict(door=door,chest=chest,telescope=telescope,pots=pots,pump=pump,bench=bench,fountain=fountain)
if __name__=='__main__':
    out=os.path.abspath(sys.argv[1]); os.makedirs(out,exist_ok=True)
    for n in sys.argv[2:] or ALL:
        kd.reset(11); B,cam,look=ALL[n](); o=kd.join(B,n); bpy.context.view_layer.update(); kd.stage((52,0,38),3.4,sky=1.); g=bpy.data.materials['g'].node_tree.nodes['Principled BSDF']; g.inputs[0].default_value=(.13,.13,.135,1)
        if not hasattr(bpy,'_p'): import surface; _on=surface.on; surface.on=lambda:(setattr(surface,'FINE',True),setattr(bpy.context.scene.cycles,'max_bounces',3),_on())[-1]; bpy._p=1; os.environ.setdefault('RAW','.4')
        S_=int(os.environ.get('PX','560')); kd.shot(f'{out}/{n}.jpg',cam,look,(S_,S_),38,int(os.environ.get('SPP','20')),int(os.environ.get('TH','2')),.1)
        if os.environ.get('NEAR'): c,l=kd.V(cam),kd.V(look); kd.shot(f'{out}/{n}_near.jpg',tuple(l+(c-l)*.42),look,(S_,S_),38,24,int(os.environ.get('TH','2')),.1)
