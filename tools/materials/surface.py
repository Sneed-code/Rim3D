"""surface.py: THE surface rule for every Karth piece (sneed 12-30: real grain, bumps and shine on everything, right the first time).
kd.shot() lays it over every KD_ material just for the picture and takes it off again, so exports stay clean; Unreal gets the same rule as one material function
(SURFACES.md). Five things, from small to big:
 1 grain    one of the 11 scanned grains (textures/T_KG_Grain_*: R height, G gloss, B tone), real size, from three sides
 2 grain x6 the same scan again, larger: dents and unevenness seen from 5 to 20 m
 3 stones   every loose stone, board or plate gets its own tone and gloss; big plain stone faces get fine block joints
 4 edges    raised edges are worn: lighter, smoother; metal bright
 WEAR IS A SEPARATE AMOUNT (sneed 12-30: not everything worn; assets/condition.json, condition.py). 1 to 3 are always on. 4 and 5, rust, chips, fading, hand and foot marks follow the object's own number "wear" (0 well kept .. 1 damaged, missing = 0); "wseed" gives every copy other shapes, "ground" is where splashes start.
 5 weather  broad stains, rain streaks down the faces, damp and darker near the ground, moss tint in the damp"""
import bpy,os,re,sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
ROOT=os.path.dirname(os.path.dirname(os.path.abspath(__file__))); WX=float(os.environ.get('SURF_WX','1'))   # gear and insides stay out of the rain: SURF_WX=.15
#        grain, metres, slope(bump mm), grain tone, gloss change, own tone per part, block joints, edge, weather, coat
CL=dict(
 stone =('stone',.6,5.,.60,.30,.30,1,.22,1.,0),
 paving=('stone',.6,4.,.50,.55,.22,0,.18,.7,0),
 rock  =('stone',.9,14.,.60,.30,.12,0,.20,1.,0),
 marble=('ceramic',.35,.07,.35,.60,.12,0,.10,.30,.25),
 basalt=('stone',.55,6.,.95,.40,.20,0,.75,.9,0),
 clay  =('stone',.35,2.5,.55,.35,.22,0,.20,.8,0),
 plaster=('stone',.5,2.5,.45,.30,.05,0,.12,1.,0),
 forged=('forged',.4,2.0,.70,.60,.12,0,.45,.4,0),
 cast  =('cast',.17,0.18,.60,.65,.10,0,.55,.35,0),
 copper=('sheet',.45,0.8,.70,.60,.16,0,.35,.8,0),
 patina=('sheet',.45,0.8,.70,.60,.16,0,.35,.8,0),
 sheet =('sheet',.45,0.25,.60,.60,.08,0,.45,.3,0),
 wood  =('wood',.5,0.9,.75,.50,.20,0,.25,.5,0),
 oak   =('wood',.5,0.5,.62,.50,.07,0,.22,.3,.05),
 polish=('wood',.5,0.2,.50,.50,.10,0,.15,.1,.4),
 paint =('painted',.16,0.15,.45,.50,.10,0,.45,.4,0),
 cloth =('finecloth',.62,1.15,2.2,.5,.05,0,.05,.5,0),
 canvas=('canvas',.14,0.35,.60,.25,.08,0,.05,.6,0),
 leather=('leather',.2,0.5,.60,.60,.10,0,.30,.2,0),
stone1=('stone',.6,2.5,.35,.30,.20,0,.22,.8,0),
 polstone=('ceramic',.35,.10,.25,.40,.12,0,.08,.20,.15),
 glazed=('ceramic',.25,.04,.10,.40,.05,0,.10,.15,.30),
 weave =('canvas',.14,0.12,.18,.20,.05,0,.04,.3,0),
 satin =('canvas',.14,0.05,.08,.30,.05,0,.04,.2,.35),
 velvet=('finecloth',.12,0.05,.10,.20,.05,0,.03,.2,0),
 pile  =('finecloth',.30,0.25,.35,.20,.05,0,.05,.3,0),
 hide  =('leather',.2,0.22,.30,.45,.08,0,.22,.2,0),
 soft  =('painted',.16,0.04,.10,.35,.05,0,.12,.15,0),
 bone  =('ceramic',.20,.06,.22,.40,.08,0,.18,.25,0),
 pot   =('stone',.20,.35,.25,.30,.12,0,.22,.35,0),
 concrete=('stone',.6,2.2,.35,.30,.10,0,.15,.9,0),
 thatch=('wood',.5,1.5,.45,.30,.15,0,.05,.7,0),
 liquid=('ceramic',.18,.02,.10,.20,.03,0,0,.05,.5),roast=('leather',.09,.12,.40,.35,.20,0,.10,0.,0))
OF=dict(Liquid='liquid',Roast='roast',PalStone='stone',PalGrey='stone',StoneCream='stone',StoneGrey='stone',RuinStone='stone',Mortar='stone',Plaster='plaster',DeckStone='paving',DeckStoneB='paving',PaveWarm='paving',CeilRock='rock',Sand='rock',
 Clay='clay',ClayPale='clay',Firebrick='clay',Marble='marble',MarbleRed='marble',BlackStone='basalt',Glaze='glazed',Iron='forged',IronWorn='forged',IronRust='patina',Blade='sheet',PlateDark='sheet',Walnut='oak',Ash='oak',Maple='oak',Teak='oak',Mahogany='polish',Rosewood='polish',BlackOak='oak',Cedar='wood',Driftwood='wood',Plywood='oak',Bamboo='oak',
 Granite='stone1',GraniteRed='stone1',Slate='stone1',Sandstone='stone',Limestone='stone',Basalt='stone1',Travertine='polstone',Concrete='concrete',ConcreteSmooth='concrete',MarbleGreen='marble',MarbleBlack='marble',MarbleBlue='marble',PaintedSteel='paint',PaintedWood='paint',PowderCoat='soft',Enamel='glazed',Porcelain='glazed',
 Cotton='weave',Linen='weave',SailCloth='weave',Wool='pile',Felt='pile',Knit='weave',Fleece='pile',Velvet='velvet',Silk='satin',Denim='weave',Twill='weave',Ballistic='weave',Quilt='weave',Cord='weave',Hide='hide',HideDark='hide',HideRed='hide',HideWorn='hide',Suede='hide',ScaleHide='hide',Rubber='soft',Plastic='soft',Cardboard='soft',Paper='soft',Wax='soft',Bone='bone',Horn='bone',Terracotta='pot',Pottery='pot',PotteryPale='pot',BrickRed='clay',RoofTile='clay',Thatch='thatch',Soil='rock',Mail='patina',Brass='cast',BrassDull='cast',Bronze='cast',Verdigris='patina',Steel='sheet',CastIron='cast',SteelBrushed='sheet',Plate='sheet',Galvanised='sheet',Aluminium='sheet',Titanium='sheet',Plasteel='sheet',Copper='sheet',Gold='sheet',Silver='sheet',Gilt='sheet',Lead='cast',Rust='patina',
 Timber='wood',TimberPale='wood',Cherry='polish',OakFine='oak',Lacquer='polish',GreenPaint='paint',RedPaint='paint',Cloth='cloth',Canvas='canvas',Hessian='canvas',Leather='leather')
RUSTS=dict(Iron=.35,IronWorn=1.,CastIron=.5,Steel=.15,PlateDark=.6)      # how readily it rusts
UNDER=dict(PaintedSteel='metal',RedPaint='metal',PowderCoat='metal',Enamel='metal',PaintedWood='wood',GreenPaint='wood',Lacquer='wood',Porcelain='clay',Glaze='clay',Plaster='render',Verdigris='copper')      # what shows where the coat is off; everything else shows itself, freshly broken and paler
#       chips: share, depth m; cracks: how many a metre (0 none)
CHIP=dict(patina=(.45,.0002,0),paint=(.62,.0006,0),glazed=(.62,.0008,7.),plaster=(.55,.007,1.3),stone=(.50,.007,1.),stone1=(.50,.007,1.),paving=(.45,.006,1.2),marble=(.45,.004,1.5),basalt=(.45,.005,1.),polstone=(.45,.005,1.2),concrete=(.60,.008,.9),clay=(.60,.006,1.3),pot=(.80,.002,7.),rock=(.3,.01,.6),wood=(.45,.003,0),oak=(.45,.0015,0),polish=(.50,.0010,0),bone=(.3,.001,6.),soft=(.35,.0005,0))
PALE={'PalStone','PalGrey','StoneCream','StoneGrey','RuinStone','Mortar','Plaster','Marble','DeckStone','DeckStoneB','PaveWarm','CeilRock'}      # pale quarry stone may differ in hue from block to block, strong colours hardly
CONT={'stone1','concrete','polstone','thatch','stone','paving','rock','plaster','basalt','marble','clay'}; shifted=[]
undo=[]; FINE=False; MC={}; world=[]
def mirror():
    """what shiny things reflect in a picture: a bright sky that pales to the horizon, a dark ground, soft dark shapes of houses. Only mirrored rays see it, so the light on everything else stays as it was"""
    w=bpy.context.scene.world
    if not w or not w.use_nodes or w.get('mirror'): return
    t=w.node_tree; o=next((n for n in t.nodes if n.type=='OUTPUT_WORLD'),None); b=next((n for n in t.nodes if n.type=='BACKGROUND'),None)
    if not o or not b or b.inputs[0].links or not o.inputs[0].links: return
    v=b.inputs[1].default_value; c0=b.inputs[0].default_value[:3]
    if v<=.05: return
    new=[]; L=t.links.new
    def N(ty): n=t.nodes.new(ty); new.append(n); return n
    tc=N('ShaderNodeTexCoord'); x=N('ShaderNodeSeparateXYZ'); L(tc.outputs['Generated'],x.inputs[0]); no=N('ShaderNodeTexNoise'); no.inputs['Scale'].default_value=2.6; no.inputs['Detail'].default_value=2.; mp=N('ShaderNodeMapping'); mp.inputs['Scale'].default_value=(1,1,.25); L(tc.outputs['Generated'],mp.inputs[0]); L(mp.outputs[0],no.inputs['Vector'])
    ad=N('ShaderNodeMath'); ad.operation='MULTIPLY_ADD'; L(no.outputs[0],ad.inputs[0]); ad.inputs[1].default_value=-.75; L(x.outputs[2],ad.inputs[2]); mr=N('ShaderNodeMath'); mr.operation='MULTIPLY_ADD'; L(ad.outputs[0],mr.inputs[0]); mr.inputs[1].default_value=.5; mr.inputs[2].default_value=.65
    r=N('ShaderNodeValToRGB'); L(mr.outputs[0],r.inputs[0]); e=r.color_ramp.elements; m=sum(c0)/3
    e[0].position=.30; e[0].color=(.10*m,.09*m,.08*m,1); e[1].position=.98; e[1].color=(c0[0]*.75,c0[1]*.8,c0[2]*.95,1)
    for p,c in((.44,(.22,.20,.18)),(.50,(1.9,1.8,1.6)),(.62,(1.5,1.5,1.5))): q=e.new(p); q.color=(c[0]*m,c[1]*m,c[2]*m,1)
    g=N('ShaderNodeBackground'); L(r.outputs[0],g.inputs[0]); g.inputs[1].default_value=v; lp=N('ShaderNodeLightPath'); mx=N('ShaderNodeMixShader'); L(lp.outputs['Is Glossy Ray'],mx.inputs[0]); L(b.outputs[0],mx.inputs[1]); L(g.outputs[0],mx.inputs[2]); L(mx.outputs[0],o.inputs[0]); w['mirror']=1; world.append((w,b,o,new))

def mean_col(im):
    import numpy as np
    if im.name not in MC:
        c=im.copy(); c.scale(32,32); a=np.array(c.pixels[:]).reshape(-1,im.channels)[:,:3]; bpy.data.images.remove(c); a=np.where(a<.04045,a/12.92,((a+.055)/1.055)**2.4); MC[im.name]=(*a.mean(0),1.)
    return MC[im.name]
def u_copper(k): return UNDER.get(k)=='copper'
def u_metal(k): return UNDER.get(k)=='metal'
def N_z(N,L,v): q=N('ShaderNodeSeparateXYZ'); L(v,q.inputs[0]); return q.outputs[2]
def _rot(N,L,v,r): m=N('ShaderNodeMapping'); m.inputs['Rotation'].default_value=r; L(v,m.inputs[0]); return m.outputs[0]
def lay(m):
    k=m.name.split('.')[0].replace('KD_','').replace('_scan',''); 
    if k not in OF or not m.use_nodes or m.get('surf'): return
    t=m.node_tree; b=next((n for n in t.nodes if n.type=='BSDF_PRINCIPLED'),None)
    for n in t.nodes:
        if n.type=='VERTEX_COLOR': n.layer_name=''      # whatever the piece calls its stain layer
    if not b or not b.inputs['Base Color'].links: return
    g,size,mm,gt,gg,own,joints,edge,wx,coat=CL[OF[k]]; wx*=WX; new=[]; L=t.links.new; metal=OF[k] in('forged','cast','copper','sheet')
    def N(ty,**kw):
        n=t.nodes.new(ty); new.append(n)
        for a,v in kw.items(): setattr(n,a,v)
        return n
    def math(op,a,b_=None,c=None,clamp=False):
        n=N('ShaderNodeMath',operation=op,use_clamp=clamp)
        for i,v in enumerate((a,b_,c)):
            if v is None: continue
            if isinstance(v,(int,float)): n.inputs[i].default_value=v
            else: L(v,n.inputs[i])
        return n.outputs[0]
    def ramp(v,a,b_,x=0.,y=1.): n=N('ShaderNodeMapRange',interpolation_type='SMOOTHSTEP'); L(v,n.inputs[0]); n.inputs[1].default_value=a; n.inputs[2].default_value=b_; n.inputs[3].default_value=x; n.inputs[4].default_value=y; return n.outputs[0]
    old={s:(b.inputs[s].links[0].from_socket if b.inputs[s].links else None,b.inputs[s].default_value if s not in('Normal','Base Color') else None) for s in('Base Color','Roughness','Normal','Coat Weight','Coat Roughness')}
    tc=N('ShaderNodeTexCoord').outputs['Object']; geo=N('ShaderNodeNewGeometry'); pos=geo.outputs['Position']; ia=N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='isl'); rnd=N('ShaderNodeObjectInfo').outputs['Random']; isl=math('FRACT',math('ADD',ia.outputs['Fac'],rnd)); img=bpy.data.images.load(f'{ROOT}/textures/T_KG_Grain_{g}.png',check_existing=True); img.colorspace_settings.name='Non-Color'
    def tex(s,rot=0.,wood=False,img=img):
        if wood or OF[k] in('wood','polish','oak'):      # wood: the fine grain runs with the board (texture V), never across it
            import kd as _kd; T=_kd._tile(k); img=bpy.data.images.load(f'{ROOT}/textures/T_KG_Grain_wood.png',check_existing=True) if wood else img; img.colorspace_settings.name='Non-Color'; a_=N('ShaderNodeSeparateXYZ'); L(N('ShaderNodeTexCoord').outputs['UV'],a_.inputs[0]); c_=N('ShaderNodeCombineXYZ'); L(math('MULTIPLY',a_.outputs[1],T/s*.6),c_.inputs[0]); L(math('MULTIPLY',a_.outputs[0],T/s*1.3),c_.inputs[1]); i=N('ShaderNodeTexImage',image=img); L(c_.outputs[0],i.inputs[0]); q=N('ShaderNodeSeparateColor'); L(i.outputs[0],q.inputs[0]); return q.outputs
        mp=N('ShaderNodeMapping'); mp.inputs['Scale'].default_value=(1/s,)*3; mp.inputs['Rotation'].default_value=(rot,rot*.7,rot); L(tc,mp.inputs[0]); i=N('ShaderNodeTexImage',image=img,projection='BOX',projection_blend=.25); L(mp.outputs[0],i.inputs[0]); q=N('ShaderNodeSeparateColor'); L(i.outputs[0],q.inputs[0]); return q.outputs
    if OF[k] not in CONT:      # every PLACED copy starts somewhere else on the sheet, so no two doors show the same knot (walls and floors run on from piece to piece and must not)
        uvs=[]
        for n in list(t.nodes):
            if n.type=='TEX_IMAGE' and n.image and 'T_KD_' in n.image.name and n not in new:
                if not uvs: ov=N('ShaderNodeCombineXYZ'); L(math('FRACT',math('MULTIPLY',rnd,37.7)),ov.inputs[0]); L(math('FRACT',math('MULTIPLY',rnd,91.3)),ov.inputs[1]); uvs.append(ov.outputs[0])
                vi=n.inputs['Vector']; frm=vi.links[0].from_socket if vi.links else N('ShaderNodeTexCoord').outputs['UV']; av=N('ShaderNodeVectorMath',operation='ADD'); L(frm,av.inputs[0]); L(uvs[0],av.inputs[1]); shifted.append((t,vi,vi.links[0].from_socket if vi.links else None)); L(av.outputs[0],vi)
    pr=N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='prop').outputs['Fac']      # 1 on hand-size props (CP_ pieces): bumps stay small
    A=tex(size); B=tex(size*(6 if not metal else 4.3),.35); sheen=None
    ob=lambda nm:N('ShaderNodeAttribute',attribute_type='INSTANCER',attribute_name=nm).outputs['Fac']
    wear=math('ADD',ob('wear'),0.,clamp=True); ws=ob('wseed'); W=lambda lo=0.:math('ADD',lo,math('MULTIPLY',ramp(wear,.06,.80),1.-lo)); zg=math('SUBTRACT',N_z(N,L,pos),ob('ground'))
    if OF[k] in CONT: wp=pos      # walls run on: the place in the world makes the marks, so no two walls share one and no seam shows
    else:
        o3=N('ShaderNodeCombineXYZ'); [L(math('MULTIPLY',math('FRACT',math('MULTIPLY',ws,f)),61.),o3.inputs[i]) for i,f in enumerate((917.,3571.,157.))]; wv=N('ShaderNodeVectorMath',operation='ADD'); L(tc,wv.inputs[0]); L(o3.outputs[0],wv.inputs[1]); wp=wv.outputs[0]
    def noise(s,d=3.,v=pos,sc=None):
        n=N('ShaderNodeTexNoise'); n.inputs['Scale'].default_value=s; n.inputs['Detail'].default_value=d
        if sc: mp=N('ShaderNodeMapping'); mp.inputs['Scale'].default_value=sc; L(v,mp.inputs[0]); v=mp.outputs[0]
        L(v,n.inputs['Vector']); return n.outputs[0]
    up=N('ShaderNodeSeparateXYZ'); L(geo.outputs['Normal'],up.inputs[0]); side=math('SUBTRACT',1.,math('ABSOLUTE',up.outputs[2]),clamp=True)
    # tone: grain, big grain, own tone of the part, broad stains, streaks
    h=lambda v,a:math('MULTIPLY',math('SUBTRACT',v,.5),a)
    if metal:      # metal reads by its SHINE: smooth where it is rubbed, dull and grained only where it is left alone. sheen = 0 rubbed .. 1 dull, other on every part
        op=N('ShaderNodeVectorMath',operation='ADD'); L(tc,op.inputs[0]); oc=N('ShaderNodeCombineXYZ'); L(math('MULTIPLY',isl,53.),oc.inputs[0]); L(math('MULTIPLY',isl,17.),oc.inputs[2]); L(oc.outputs[0],op.inputs[1]); op=op.outputs[0]
        sheen=ramp(math('ADD',math('MULTIPLY',noise(5.5,5.,op),.42),math('MULTIPLY',noise(.55,4.,op),.58)),.42,.60)      # small patches inside broad ones, so a large door is not dotted evenly; gt=gt*.22
    tone=math('ADD',1.,h(A[2],gt)); tone=math('ADD',tone,h(B[2],gt*.8));
    coat1=OF[k]=='plaster'      # one coat of plaster runs over many parts: no own tone per part, or a house front shows hard-edged blocks
    if not coat1: tone=math('ADD',tone,h(isl,own*2)); tone=math('ADD',tone,h(rnd,own))
    st=noise(.16,5.); tone=math('ADD',tone,math('MULTIPLY',h(st,.42*wx),W(.06 if coat1 else .25)))
    rain=math('MULTIPLY',ramp(noise(1.,4.,pos,(1.3,1.3,.045)),.50,.72),math('MULTIPLY',side,ramp(noise(.09,2.),.38,.62))); rain=math('MULTIPLY',rain,W()); tone=math('SUBTRACT',tone,math('MULTIPLY',rain,.34*wx))
    ed=ramp(geo.outputs['Pointiness'],.515,.60); hol=ramp(geo.outputs['Pointiness'],.485,.42)
    if FINE and (metal or OF[k] in('wood','oak','polish','paint')):      # close views: worn edges and dirty corners from the true shape, however coarse the mesh
        def ao(d,ins): n=N('ShaderNodeAmbientOcclusion',samples=4,inside=ins,only_local=False); n.inputs['Distance'].default_value=d; return n.outputs['AO']
        ed=math('MAXIMUM',ed,math('MULTIPLY',ramp(ao(.012,True),.93,.62),1.25)); hol=math('MAXIMUM',hol,ramp(ao(.045,False),.80,.35))
    ed=math('MULTIPLY',ed,ramp(A[2],.30,.62)); hol=math('MULTIPLY',hol,W(.45)); tone=math('ADD',tone,math('MULTIPLY',ed,math('MULTIPLY',W(.35),edge))); tone=math('SUBTRACT',tone,math('MULTIPLY',hol,.55 if OF[k] in('stone','marble','basalt') else .30))
    if metal:
        sheen=math('SUBTRACT',math('ADD',sheen,math('MULTIPLY',hol,1.1)),math('MULTIPLY',ed,1.2),clamp=True); tone=math('MULTIPLY',tone,math('SUBTRACT',1.08,math('MULTIPLY',sheen,.30))); tone=math('SUBTRACT',tone,math('MULTIPLY',hol,.25)); tone=math('ADD',tone,math('MULTIPLY',ed,.12))
    if OF[k]=='marble':      # veins and clouds through the block, every block cut from another place
        pv=N('ShaderNodeVectorMath',operation='ADD'); L(tc,pv.inputs[0]); cv0=N('ShaderNodeCombineXYZ'); L(math('MULTIPLY',isl,37.),cv0.inputs[0]); L(math('MULTIPLY',isl,91.),cv0.inputs[1]); L(cv0.outputs[0],pv.inputs[1]); pv=pv.outputs[0]
        rg=lambda sc,w:math('SUBTRACT',1.,ramp(math('ABSOLUTE',math('SUBTRACT',noise(sc,5.,pv),.5)),.0,w)); vein=math('ADD',math('MULTIPLY',rg(.9,.055),.55),math('MULTIPLY',rg(3.1,.035),.45),clamp=True); vein=math('MULTIPLY',vein,ramp(noise(.6,2.,pv),.35,.6)); cloud=noise(1.4,4.,pv); sg={'Marble':-1.,'MarbleRed':1.6,'x':0}.get(k,0.)
        tone=math('ADD',tone,math('MULTIPLY',vein,.80*sg)); tone=math('ADD',tone,h(cloud,.45)); tone=math('MULTIPLY',tone,.98 if k=='Marble' else 1.1)
    if metal: mm=mm*.30
    height=math('ADD',h(A[0],mm/1000),h(B[0],mm/1000*(.5 if OF[k] in('cloth','canvas') else 3.2)))
    if metal: height=math('MULTIPLY',height,math('ADD',.12,math('MULTIPLY',sheen,.88)))      # the grain lies in the dull ground, rubbed metal is smooth
    height=math('MULTIPLY',height,math('SUBTRACT',1.,math('MULTIPLY',pr,{'clay':.8,'stone':.45,'stone1':.3,'soil':.3,'leather':.55,'cloth':.4,'canvas':.35,'wood':.35,'thatch':.4,'forged':.5}.get(OF[k],0.))))
    if OF[k] in('cloth','canvas','leather'):      # soft creases, sun-bleached and handled patches
        w=noise(5.5,4.,tc,(1.6,1.6,.55)); height=math('ADD',height,math('MULTIPLY',h(w,.022),math('SUBTRACT',1.,math('MULTIPLY',pr,.93)))); tone=math('ADD',tone,math('MULTIPLY',h(w,.55),W(.55))); tone=math('ADD',tone,math('MULTIPLY',h(noise(1.1,3.,wp),.50),W(.2)))
    if joints:       # fine block joints, laid in courses in the world, only seen where a face is plain
        def course(vec):
            br=N('ShaderNodeTexBrick',offset=.5); L(vec,br.inputs['Vector']); br.inputs['Scale'].default_value=1.; br.inputs['Brick Width'].default_value=1.7; br.inputs['Row Height'].default_value=.78; br.inputs['Mortar Size'].default_value=.018; br.inputs['Mortar Smooth'].default_value=.6; br.inputs['Color1'].default_value=(0,0,0,1); br.inputs['Color2'].default_value=(1,1,1,1); br.inputs['Mortar'].default_value=(.5,.5,.5,1); return br.outputs
        xy=N('ShaderNodeSeparateXYZ'); L(tc,xy.inputs[0]); no=N('ShaderNodeSeparateXYZ'); L(N('ShaderNodeTexCoord').outputs['Normal'],no.inputs[0]); s1=math('GREATER_THAN',math('ABSOLUTE',no.outputs[0]),math('ABSOLUTE',no.outputs[1])); u=N('ShaderNodeMix'); L(s1,u.inputs[0]); L(xy.outputs[0],u.inputs[2]); L(xy.outputs[1],u.inputs[3]); cv=N('ShaderNodeCombineXYZ'); L(u.outputs[0],cv.inputs[0]); L(xy.outputs[2],cv.inputs[1]); o=course(cv.outputs[0]); up2=ramp(math('ABSOLUTE',no.outputs[2]),.75,.5)
        ja=N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='jt'); jl=math('MULTIPLY',o[1],math('MULTIPLY',up2,ja.outputs['Fac'])); tone=math('SUBTRACT',tone,math('MULTIPLY',jl,.60)); bl=N('ShaderNodeSeparateColor'); L(o[0],bl.inputs[0]); tone=math('ADD',tone,math('MULTIPLY',h(bl.outputs[0],.50),up2)); height=math('SUBTRACT',height,math('MULTIPLY',jl,.012))
    rowt=None
    if OF[k]=='stone' and k!='Mortar':      # big stone walls: the quarry changed as the wall grew. Every row of stones has its own tone and warmth, a few rows go together, and broad patches run across
        zr=N_z(N,L,pos); up3=ramp(math('ABSOLUTE',N_z(N,L,N('ShaderNodeNewGeometry').outputs['Normal'])),.6,.3); up3=math('MULTIPLY',up3,math('SUBTRACT',1.,pr)); up3=math('MULTIPLY',up3,math('SUBTRACT',1.,N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='onestone').outputs['Fac']))      # no rows on a thing hewn from one block
        def one(v,off): w1=N('ShaderNodeTexWhiteNoise',noise_dimensions='1D'); L(math('ADD',v,off),w1.inputs['W']); return w1.outputs['Value']
        zo=N_z(N,L,tc); base_=math('SUBTRACT',zr,math('MULTIPLY',math('FRACT',math('DIVIDE',zo,.78)),.78)); jt_=math('GREATER_THAN',N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='jt').outputs['Fac'],.5)      # where the joints are drawn (course(), .78 m), a row's tone ends AT the joint, never across a stone
        mixr=lambda a,b_:math('ADD',math('MULTIPLY',a,jt_),math('MULTIPLY',b_,math('SUBTRACT',1.,jt_)))
        r1=mixr(math('FLOOR',math('ADD',math('DIVIDE',base_,.26),.37)),math('FLOOR',math('DIVIDE',zr,.52))); r3=mixr(math('FLOOR',math('ADD',math('DIVIDE',base_,2.34),.123)),math('FLOOR',math('DIVIDE',math('ADD',zr,math('MULTIPLY',noise(.07,1.,pos),1.2)),2.3))); rowt=one(r1,7.3)
        tone=math('ADD',tone,math('MULTIPLY',up3,math('ADD',h(rowt,.17),math('ADD',h(one(r3,3.1),.22),h(ramp(noise(.13,3.,pos),.36,.64),.16))))); rowt=math('MULTIPLY',up3,math('ADD',h(one(r1,19.7),.42),h(one(r3,11.9),.50)))
    base=old['Base Color'][0]
    if OF[k] in('wood','oak','polish'):      # sawn ends: rings and drying cracks, darker because they drink more dirt and oil
        ge=N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name='eg'); gx=N('ShaderNodeSeparateXYZ'); L(ge.outputs['Vector'],gx.inputs[0]); eg=gx.outputs[2]
        ie=bpy.data.images.load(f'{ROOT}/textures/T_KG_EndGrain.png',check_existing=True); ie.colorspace_settings.name='Non-Color'; ce=N('ShaderNodeCombineXYZ'); L(math('ADD',math('DIVIDE',gx.outputs[0],.88),.5),ce.inputs[0]); L(math('ADD',math('DIVIDE',gx.outputs[1],.88),.5),ce.inputs[1]); te=N('ShaderNodeTexImage',image=ie); L(ce.outputs[0],te.inputs[0]); es=N('ShaderNodeSeparateColor'); L(te.outputs[0],es.inputs[0])
        bs=next((n_ for n_ in t.nodes if n_.type=='TEX_IMAGE' and n_.image and 'BaseColor' in n_.image.name),None)
        if bs:      # the long grain of the sheet must not run over a cut end: a blurred copy of the sheet instead
            fl=N('ShaderNodeRGB'); fl.outputs[0].default_value=mean_col(bs.image); dv=N('ShaderNodeMix',data_type='RGBA'); L(math('MULTIPLY',eg,.75),dv.inputs[0]); L(base,dv.inputs[6]); vc=next((n_ for n_ in t.nodes if n_.type=='VERTEX_COLOR'),None); mu_=N('ShaderNodeMix',data_type='RGBA',blend_type='MULTIPLY'); mu_.inputs[0].default_value=1. if vc else 0.; L(fl.outputs[0],mu_.inputs[6]); (L(vc.outputs[0],mu_.inputs[7]) if vc else None); L(mu_.outputs[2],dv.inputs[7]); base=dv.outputs[2]
        tone=math('MULTIPLY',tone,math('SUBTRACT',1.,math('MULTIPLY',eg,math('SUBTRACT',1.,math('ADD',.72,math('MULTIPLY',math('SUBTRACT',es.outputs[0],.5),2.6))))))
        height=math('ADD',height,math('MULTIPLY',eg,math('MULTIPLY',math('SUBTRACT',es.outputs[1],.5),.006)))
    if metal: tone=math('MINIMUM',tone,1.10)      # brighter than this and gold or copper turns white and grey
    vm=N('ShaderNodeVectorMath',operation='SCALE'); L(base,vm.inputs[0]); L(math('MAXIMUM',tone,.12),vm.inputs['Scale']); col=vm.outputs[0]
    # own hue of the part: a little warmer or greyer; damp greener
    hs=N('ShaderNodeHueSaturation'); L(col,hs.inputs['Color']); L(math('ADD',1. if rowt is None else math('ADD',1.,rowt),h(math('FRACT',.5 if coat1 else math('MULTIPLY',isl,7.3)),.08 if metal else .12 if OF[k]=='oak' else .25 if OF[k] in('wood','polish') else .5 if k in PALE else .18)),hs.inputs['Saturation']); L(math('ADD',.5,h(math('FRACT',.5 if coat1 else math('MULTIPLY',isl,13.7)),.004 if OF[k]=='oak' or metal else .018)),hs.inputs['Hue']); col=hs.outputs[0]
    if OF[k]=='plaster':
        pt=math('MULTIPLY',ramp(noise(.55,6.),.50,.60),math('MULTIPLY',.75,W(.04))); hp=N('ShaderNodeHueSaturation'); L(col,hp.inputs['Color']); hp.inputs['Saturation'].default_value=.55; hp.inputs['Value'].default_value=1.22; pm=N('ShaderNodeMix',data_type='RGBA'); L(pt,pm.inputs[0]); L(col,pm.inputs[6]); L(hp.outputs[0],pm.inputs[7])
        lo=math('MULTIPLY',ramp(noise(.9,6.,pos,(1,1,1.6)),.60,.68),math('MULTIPLY',.8,W())); lm=N('ShaderNodeMix',data_type='RGBA',blend_type='MULTIPLY'); L(lo,lm.inputs[0]); L(pm.outputs[2],lm.inputs[6]); lm.inputs[7].default_value=(.62,.58,.54,1); col=lm.outputs[2]; height=math('SUBTRACT',height,math('MULTIPLY',lo,.006))
    if OF[k]=='basalt':
        hb=N('ShaderNodeHueSaturation'); L(col,hb.inputs['Color']); hb.inputs['Saturation'].default_value=.45; hb.inputs['Value'].default_value=1.25; col=hb.outputs[0]
    rust=None
    if metal: gs=N('ShaderNodeHueSaturation'); L(col,gs.inputs['Color']); L(math('SUBTRACT',1.,math('MULTIPLY',hol,.40)),gs.inputs['Saturation']); col=gs.outputs[0]      # dirt in the corners is brown, not glowing red
    if k in RUSTS:      # iron rusts where water sits: corners, under heads and straps, a few open spots; never evenly
        rust=math('MULTIPLY',ramp(math('ADD',math('MULTIPLY',hol,.50),math('ADD',math('MULTIPLY',noise(11.,6.,wp),.75),math('ADD',math('MULTIPLY',rain,.12),math('MULTIPLY',math('SUBTRACT',wear,.45),.30)))),.60-.10*RUSTS[k],.74-.10*RUSTS[k]),math('MULTIPLY',ramp(wear,.12,.5),math('SUBTRACT',1.,ed,clamp=True))); rx=N('ShaderNodeMix',data_type='RGBA'); L(noise(60.,3.,op),rx.inputs[0]); rx.inputs[6].default_value=(.055,.018,.007,1); rx.inputs[7].default_value=(.20,.062,.018,1); rm=N('ShaderNodeMix',data_type='RGBA'); L(rust,rm.inputs[0]); L(col,rm.inputs[6]); L(rx.outputs[2],rm.inputs[7]); col=rm.outputs[2]
    if wx>=.6 and not metal:
        dm=N('ShaderNodeMix',data_type='RGBA',blend_type='MULTIPLY'); L(math('MULTIPLY',rain,ramp(st,.42,.62)),dm.inputs[0]); L(col,dm.inputs[6]); dm.inputs[7].default_value=(.62,.70,.50,1); col=dm.outputs[2]
    # what use and weather did, each where its cause is. Nothing of this on a well kept thing
    fam=OF[k]; dr=0.; chipm=None
    def tint(f,c,mode='MIX'):
        n=N('ShaderNodeMix',data_type='RGBA',blend_type=mode); L(f,n.inputs[0]); L(col,n.inputs[6]); (n.inputs[7].__setattr__('default_value',(*c,1)) if isinstance(c,tuple) else L(c,n.inputs[7])); return n.outputs[2]
    def hsv(sa,va): n=N('ShaderNodeHueSaturation'); L(col,n.inputs['Color']); n.inputs['Saturation'].default_value=sa; n.inputs['Value'].default_value=va; return n.outputs[0]
    if fam not in('liquid','roast','rock'):
        if fam in('wood','thatch','paint','cloth','canvas','weave','leather','pile','velvet','satin'):      # sun: grey wood, pale paint and cloth, more on one side than the other
            sun=math('MULTIPLY',ramp(math('ADD',noise(.8,4.,wp),math('MULTIPLY',math('SUBTRACT',wear,.5),.35)),.42,.66),math('MULTIPLY',W(),.35+.35*min(1,wx*2))); col=tint(sun,hsv(.45 if fam in('wood','thatch') else .68,1.18 if fam in('wood','thatch') else 1.22))
        low=math('MULTIPLY',ramp(math('ADD',zg,math('MULTIPLY',math('SUBTRACT',noise(2.6,5.,pos),.5),1.1)),.62,.02),math('MULTIPLY',W(),math('SUBTRACT',.72,math('MULTIPLY',pr,.45)))); low=math('MULTIPLY',low,math('SUBTRACT',1.,math('MULTIPLY',ed,.6))); col=tint(low,(.56,.47,.37),'MULTIPLY'); dr=math('MULTIPLY',low,.16)      # feet and splashes, from the ground up
        if fam in('wood','oak','polish','paint','plaster','leather','sheet','cast') :      # hands: at the height of a hand, darker and shinier
            zone=math('MULTIPLY',ramp(zg,.70,.95),ramp(zg,1.50,1.22)); hd=math('MULTIPLY',math('MULTIPLY',zone,side),math('MULTIPLY',ramp(noise(2.4,4.,wp),.52,.66),math('MULTIPLY',W(),.55 if fam!='plaster' else .35))); col=tint(hd,(.60,.54,.47),'MULTIPLY'); dr=math('SUBTRACT',dr,math('MULTIPLY',hd,.22))
        if fam in('paint','polish','oak','leather','hide','sheet','cast','forged','soft','glazed'):      # scratches: thin, in a few places, never evenly spread
            ln=lambda f,ro:ramp(noise(f,1.,_rot(N,L,wp,ro),(1.,1.,.035)),.655,.70); pt_=ramp(noise(1.7,3.,wp),.50,.64); sq_=math('MULTIPLY',math('MAXIMUM',ln(85.,(.3,.2,0.)),ln(70.,(1.2,.5,.4))),math('MULTIPLY',pt_,math('MULTIPLY',W(),.75))); col=tint(sq_,hsv(.6,1.7)); dr=math('ADD',dr,math('MULTIPLY',sq_,.10 if metal else .18)); height=math('SUBTRACT',height,math('MULTIPLY',sq_,.00025))
        if fam in('cloth','canvas','weave','pile','velvet','satin','soft','hide','leather'):      # spills and handling: few, with a darker rim
            sp=noise(2.2,3.,wp); sp=math('MULTIPLY',ramp(math('ADD',sp,math('MULTIPLY',math('SUBTRACT',wear,.6),.16)),.60,.625),math('MULTIPLY',W(),.45)); col=tint(sp,(.60,.50,.38),'MULTIPLY')
        if metal or u_metal(k):      # dents, where something hit it
            dn=math('MULTIPLY',ramp(noise(3.4,1.5,wp),.56,.74),ramp(wear,.74,.92)); height=math('SUBTRACT',height,math('MULTIPLY',dn,.030))
        if fam in('pot','clay','bone'):      # clay sweats lime where it stood wet, and is rubbed pale where it is held
            lm_=math('MULTIPLY',ramp(noise(3.2,5.,wp),.50,.63),math('MULTIPLY',W(),.50)); col=tint(lm_,hsv(.55,1.38)); dr=math('ADD',dr,math('MULTIPLY',lm_,.10))
        if fam=='glazed':      # the hairlines of the glaze: clean they hardly show, years of use stain them dark
            vg=N('ShaderNodeTexVoronoi',feature='DISTANCE_TO_EDGE'); vg.inputs['Scale'].default_value=62.; L(wp,vg.inputs['Vector']); col=tint(math('MULTIPLY',ramp(vg.outputs[0],.05,.012),math('MULTIPLY',ramp(wear,.35,.95),.45)),(.42,.33,.25),'MULTIPLY')
        if fam in CHIP and (fam!='patina' or u_copper(k)):
            sh,dp,cr=CHIP[fam]; fs=2.2 if fam in('pot','glazed','bone') else 1.; u=UNDER.get(k)
            if fs>1.: f=math('ADD',math('MULTIPLY',noise(8.5*fs,7.,wp),.66),math('MULTIPLY',noise(1.5*fs,3.,wp),.34)); f=math('ADD',math('ADD',f,math('MULTIPLY',ed,.20)),math('MULTIPLY',low,.05)); thr=math('SUBTRACT',.71,math('MULTIPLY',wear,.17))
            else:      # loss follows its cause and leaves the rest whole: blobs of one size spread evenly read as camouflage (12-31)
                if u=='wood' or fam in('wood','oak','polish'):      # flakes run long along the grain (texture V), other ones on every board
                    import kd as _kd; T_=_kd._tile(k); q=N('ShaderNodeSeparateXYZ'); L(N('ShaderNodeTexCoord').outputs['UV'],q.inputs[0]); gv=N('ShaderNodeCombineXYZ'); L(math('MULTIPLY',q.outputs[0],T_),gv.inputs[0]); L(math('MULTIPLY',q.outputs[1],T_*.11),gv.inputs[1]); L(math('ADD',math('MULTIPLY',isl,53.),math('MULTIPLY',ws,71.)),gv.inputs[2]); gv=gv.outputs[0]
                    f=math('ADD',math('MULTIPLY',noise(30.,5.,gv),.62),math('MULTIPLY',noise(9.,3.,wp),.38))
                else: f=math('ADD',math('MULTIPLY',noise(13.,8.,wp),.6),math('MULTIPLY',noise(3.2,4.,wp),.4))
                near=ed
                if FINE and fam in('paint','plaster'):      # how near a board edge or joint, and how near hinges, handle and whatever stands out and holds the water
                    def aw(d,ins,n_): n=N('ShaderNodeAmbientOcclusion',samples=n_,inside=ins,only_local=False); n.inputs['Distance'].default_value=d; return n.outputs['AO']
                    near=math('MAXIMUM',ed,math('MAXIMUM',ramp(aw(.035,True,12),.97,.66),math('MULTIPLY',ramp(aw(.07,False,12),.93,.55),.9)))
                spots=ramp(noise(1.25,3.,wp),.42,.62); foot=ramp(math('ADD',zg,math('MULTIPLY',math('SUBTRACT',noise(1.6,4.,wp),.5),1.3)),.62,.10); sunny=ramp(noise(.62,3.,wp),.57,.68)
                cause=math('MAXIMUM',math('MULTIPLY',near,math('ADD',.25,math('MULTIPLY',spots,.75))),math('MAXIMUM',math('MULTIPLY',foot,.95),math('MULTIPLY',sunny,.72)))
                thr=math('SUBTRACT',math('SUBTRACT',.80,math('MULTIPLY',wear,.05)),math('MULTIPLY',cause,math('ADD',.07,math('MULTIPLY',wear,.10+.37*sh))))
            d_=math('SUBTRACT',f,thr); chip=math('MULTIPLY',ramp(d_,0.,.005),ramp(wear,.08,.2))
            if cr:      # cracks: only where something really broke
                vo=N('ShaderNodeTexVoronoi',feature='DISTANCE_TO_EDGE'); vo.inputs['Scale'].default_value=cr; nv=N('ShaderNodeTexNoise'); nv.inputs['Scale'].default_value=cr*3; nv.inputs['Detail'].default_value=5.; L(wp,nv.inputs['Vector']); va=N('ShaderNodeVectorMath',operation='MULTIPLY_ADD'); L(nv.outputs['Color'],va.inputs[0]); va.inputs[1].default_value=(.55/cr,)*3; L(wp,va.inputs[2]); L(va.outputs[0],vo.inputs['Vector']); ck=math('MULTIPLY',ramp(math('DIVIDE',vo.outputs[0],cr),.0045 if fs==1. else .0014,.0008 if fs==1. else .0003),math('MULTIPLY',ramp(noise(.7*fs,3.,wp),.50,.60),ramp(wear,.76,.90)))
            if u:
                deep=ramp(d_,.012,.05); uc={'metal':(.20,.195,.19),'wood':(.21,.155,.105),'clay':(.42,.27,.17),'render':(.30,.245,.19),'copper':(.115,.055,.03)}[u]; b2=N('ShaderNodeVectorMath',operation='SCALE'); b2.inputs[0].default_value=uc; gw=tex(.45,0.,True) if u=='wood' else A; L(math('ADD',.62 if u!='wood' else .1,math('MULTIPLY',gw[2],.8 if u!='wood' else 1.9)),b2.inputs['Scale']); height=math('ADD',height,math('MULTIPLY',math('MULTIPLY',chip,h(gw[0],.0012)),1. if u=='wood' else 0.)); und=b2.outputs[0]
                if u=='metal': q=N('ShaderNodeMix',data_type='RGBA'); L(math('MULTIPLY',deep,ramp(noise(26.,4.,wp),.36,.52)),q.inputs[0]); L(und,q.inputs[6]); rq=N('ShaderNodeMix',data_type='RGBA'); L(noise(70.,3.,wp),rq.inputs[0]); rq.inputs[6].default_value=(.060,.020,.008,1); rq.inputs[7].default_value=(.22,.070,.020,1); L(rq.outputs[2],q.inputs[7]); und=q.outputs[2]
                rimc=math('MULTIPLY',ramp(d_,-.014,0.),math('MULTIPLY',ramp(wear,.3,.6),.30)); col=tint(rimc,(.62,.52,.42),'MULTIPLY'); col=tint(chip,und)
                if fam=='paint':      # a thin line of primer round every loss, and the paint stands up along it
                    prim=math('MULTIPLY',chip,ramp(d_,.016,.007)); col=tint(math('MULTIPLY',prim,.8),(.40,.385,.35) if u=='wood' else (.30,.29,.28)); height=math('ADD',height,math('MULTIPLY',math('MULTIPLY',ramp(d_,-.016,-.001),math('SUBTRACT',1.,chip)),math('MULTIPLY',ramp(wear,.1,.4),.0011)))
            else: col=tint(math('MULTIPLY',chip,.62),hsv(.80,1.42))      # freshly broken: the same stuff, cleaner and paler
            height=math('SUBTRACT',height,math('MULTIPLY',chip,math('MULTIPLY',dp,math('ADD',.6,math('MULTIPLY',A[0],.8))))); dr=math('ADD',dr,math('MULTIPLY',chip,.22 if u else .14))
            if fam=='plaster' and os.environ.get('PLASTER_LOSS'):      # Karth: wear.py lays real pieces instead. one or two real losses on a damaged wall: the whole coat is gone down to the bricks
                gone=math('ADD',math('ADD',math('MULTIPLY',noise(.62,2.,wp),.80),math('MULTIPLY',noise(5.,7.,wp),.20)),math('MULTIPLY',near,.025)); gd=math('SUBTRACT',gone,math('SUBTRACT',.98,math('MULTIPLY',wear,.382))); hole=ramp(gd,0.,.004)
                def bt(what,cs):
                    i_=bpy.data.images.load(f'{ROOT}/textures/T_KD_Firebrick_{what}.jpg',check_existing=True); i_.colorspace_settings.name=cs; mp_=N('ShaderNodeMapping'); mp_.inputs['Scale'].default_value=(.5,.5,.5); L(pos,mp_.inputs[0]); n=N('ShaderNodeTexImage',image=i_,projection='BOX',projection_blend=.1); L(mp_.outputs[0],n.inputs[0]); return n.outputs[0]
                br_=bt('BaseColor','sRGB'); bo=N('ShaderNodeSeparateColor'); L(bt('ORM','Non-Color'),bo.inputs[0]); shade=math('MULTIPLY',ramp(gd,.022,.003),.55); col=tint(math('MULTIPLY',ramp(gd,-.012,0.),math('SUBTRACT',1.,hole)),(.40,.34,.28)); col=tint(hole,br_); col=tint(math('MULTIPLY',hole,shade),(.42,.38,.34),'MULTIPLY')
                height=math('SUBTRACT',height,math('MULTIPLY',ramp(gd,-.012,0.),.006)); height=math('SUBTRACT',height,math('MULTIPLY',hole,math('ADD',.016,math('MULTIPLY',math('SUBTRACT',1.,bo.outputs[0]),.012)))); dr=math('ADD',dr,math('MULTIPLY',hole,.12))
            if cr: col=tint(math('MULTIPLY',ck,.85),(.10,.085,.07),'MULTIPLY'); height=math('SUBTRACT',height,math('MULTIPLY',ck,.010 if fs==1. else .003))
    th=None
    if OF[k]=='cloth': gm=N('ShaderNodeGamma'); L(col,gm.inputs[0]); gm.inputs[1].default_value=1.05; col=gm.outputs[0]      # deep dye: hard sun washes cloth out
    if OF[k] in('cloth','canvas'):      # 6 embroidery: border along the hem, scales over the field, one big piece in the middle (tools/embroid.py, sheets.py)
        def att(i): a=N('ShaderNodeAttribute',attribute_type='GEOMETRY',attribute_name=f'em{i}'); q=N('ShaderNodeSeparateXYZ'); L(a.outputs['Vector'],q.inputs[0]); return q.outputs
        def sheet(nm,x,y,ext='REPEAT'):
            i_=bpy.data.images.load(f'{ROOT}/textures/T_KG_Emb_{nm}.png',check_existing=True); i_.colorspace_settings.name='Non-Color'; cv_=N('ShaderNodeCombineXYZ'); L(x,cv_.inputs[0]); L(y,cv_.inputs[1]); i=N('ShaderNodeTexImage',image=i_,extension=ext); L(cv_.outputs[0],i.inputs[0]); q=N('ShaderNodeSeparateColor'); L(i.outputs[0],q.inputs[0]); return q.outputs
        def pick(f,a,b_): m_=N('ShaderNodeMix'); L(f,m_.inputs[0]); L(a,m_.inputs[2]) if not isinstance(a,(int,float)) else setattr(m_.inputs[2],'default_value',a); L(b_,m_.inputs[3]) if not isinstance(b_,(int,float)) else setattr(m_.inputs[3],'default_value',b_); return m_.outputs[0]
        e1,e2,e3,e4=att(1),att(2),att(3),att(4); bw=math('MAXIMUM',e1[2],.001); dx=math('MINIMUM',e2[0],e2[1]); dy=math('MINIMUM',e2[2],e3[0]); rnd=math('LESS_THAN',e3[0],-50.); dy=pick(rnd,dy,99.); dx=pick(rnd,dx,e2[0]); sd=math('LESS_THAN',dx,dy)
        al=pick(sd,e1[0],e1[1]); al=pick(rnd,al,math('MULTIPLY',math('ARCTAN2',e1[1],e1[0]),math('ADD',e2[0],math('SQRT',math('ADD',math('MULTIPLY',e1[0],e1[0]),math('MULTIPLY',e1[1],e1[1])))))); ds=math('MINIMUM',dx,dy)
        v_=math('SUBTRACT',math('DIVIDE',ds,bw),.10); inb=math('MULTIPLY',math('GREATER_THAN',v_,.02),math('LESS_THAN',v_,.98)); on_=math('GREATER_THAN',e3[1],.4); full=math('GREATER_THAN',e3[1],.9)
        Bo=sheet('Border',math('DIVIDE',al,math('MULTIPLY',bw,2.)),v_); fs=math('MULTIPLY',bw,2.6); Fi=sheet('Field',math('DIVIDE',e1[0],fs),math('DIVIDE',e1[1],fs)); cs=math('MAXIMUM',e4[0],.001); cx_=math('ADD',math('DIVIDE',e1[0],cs),.5); cy_=math('ADD',math('DIVIDE',e1[1],math('MULTIPLY',cs,1.5)),.5); Ce=sheet('Centre',cx_,cy_,'CLIP')
        ha=math('MULTIPLY',math('GREATER_THAN',e4[0],.01),full); ex=math('DIVIDE',math('SUBTRACT',cx_,.5),.50); ey=math('DIVIDE',math('SUBTRACT',cy_,.5),.52); inc=math('MULTIPLY',ha,math('LESS_THAN',math('ADD',math('MULTIPLY',ex,ex),math('MULTIPLY',ey,ey)),1.)); inf=math('MULTIPLY',full,math('MULTIPLY',math('GREATER_THAN',v_,1.12),math('SUBTRACT',1.,inc)))
        wb=math('MULTIPLY',inb,on_); wc=math('MULTIPLY',math('MULTIPLY',ha,math('GREATER_THAN',v_,1.)),1.)
        S=[math('MAXIMUM',math('MAXIMUM',math('MULTIPLY',Bo[i],wb),math('MULTIPLY',Fi[i],inf)),math('MULTIPLY',Ce[i],wc)) for i in range(3)]; th=S[0]
        c1,c2,c3=[N('ShaderNodeRGB').outputs[0] for _ in range(3)]; c1.default_value=(.55,.29,.03,1); c2.default_value=(.50,.37,.19,1)
        s2=N('ShaderNodeMix',data_type='RGBA'); L(math('LESS_THAN',math('ABSOLUTE',math('SUBTRACT',e3[2],1.)),.5),s2.inputs[0]); s2.inputs[6].default_value=(.27,.022,.03,1); s2.inputs[7].default_value=(.02,.15,.17,1)
        p2=N('ShaderNodeMix',data_type='RGBA'); L(math('GREATER_THAN',e3[2],1.5),p2.inputs[0]); L(c2,p2.inputs[6]); p2.inputs[7].default_value=(.02,.13,.15,1)
        q1=N('ShaderNodeMix',data_type='RGBA'); L(math('GREATER_THAN',S[2],.25),q1.inputs[0]); L(c1,q1.inputs[6]); L(p2.outputs[2],q1.inputs[7]); q2=N('ShaderNodeMix',data_type='RGBA'); L(math('GREATER_THAN',S[2],.75),q2.inputs[0]); L(q1.outputs[2],q2.inputs[6]); L(s2.outputs[2],q2.inputs[7])
        dk=N('ShaderNodeVectorMath',operation='SCALE'); L(q2.outputs[2],dk.inputs[0]); L(math('MULTIPLY',math('ADD',.38,math('MULTIPLY',S[1],.75)),math('ADD',1.,math('MULTIPLY',math('SUBTRACT',tone,1.),.45))),dk.inputs['Scale']); mt=N('ShaderNodeMix',data_type='RGBA'); L(th,mt.inputs[0]); L(col,mt.inputs[6]); L(dk.outputs[0],mt.inputs[7]); col=mt.outputs[2]; height=math('ADD',height,math('MULTIPLY',math('MULTIPLY',th,math('ADD',.35,S[1])),.0016)); gold=math('MULTIPLY',th,math('LESS_THAN',S[2],.25))
        old['Metallic']=(b.inputs['Metallic'].links[0].from_socket if b.inputs['Metallic'].links else None,b.inputs['Metallic'].default_value); L(math('MULTIPLY',gold,.35),b.inputs['Metallic'])
    L(col,b.inputs['Base Color'])
    # gloss: grain, patches of use, worn edges, wet streaks
    r0=old['Roughness'][0]
    if r0 is None: v=N('ShaderNodeValue'); v.outputs[0].default_value=old['Roughness'][1]; r0=v.outputs[0]
    if OF[k]=='basalt': r0=math('ADD',math('MULTIPLY',r0,.5),.46)
    gg0=gg
    if metal: gg=gg*.30
    use=ramp(noise(.55,4.),.40,.64); r=math('ADD',r0,h(A[1],gg*.7)); r=math('ADD',r,h(B[1],gg*.5)); r=math('ADD',r,0. if coat1 else h(isl,.12))
    if not isinstance(dr,float): r=math('ADD',r,dr)
    r=math('SUBTRACT',r,math('MULTIPLY',math('MULTIPLY',use,W(.5)),{'paving':.34,'marble':.10,'stone':.16,'rock':.10}.get(OF[k],.14))); r=math('SUBTRACT',r,math('MULTIPLY',ed,.22)); r=math('ADD',r,math('MULTIPLY',hol,.2)); r=math('SUBTRACT',r,math('MULTIPLY',rain,.12*wx))
    if metal:
        r=math('ADD',r,math('MULTIPLY',math('SUBTRACT',sheen,.45),.30)); r=math('ADD',r,math('MULTIPLY',h(A[1],gg0*.7),sheen))
        if rust is not None: r=math('ADD',r,math('MULTIPLY',rust,.5)); old['Metallic']=(b.inputs['Metallic'].links[0].from_socket if b.inputs['Metallic'].links else None,b.inputs['Metallic'].default_value); m0=old['Metallic'][0] or old['Metallic'][1]; L(math('MULTIPLY',m0,math('SUBTRACT',1.,rust,clamp=True)),b.inputs['Metallic'])
    if th is not None: r=math('SUBTRACT',math('MULTIPLY',r,math('SUBTRACT',1.,math('MULTIPLY',th,.35))),math('MULTIPLY',gold,.12))
    if OF[k]=='marble' and k!='Glaze': r=math('ADD',r,math('MULTIPLY',math('SUBTRACT',1.,ramp(up.outputs[2],.80,.97)),.27))      # carved marble is honed, only floors and tops are polished
    cl=N('ShaderNodeClamp'); L(r,cl.inputs[0]); cl.inputs[1].default_value=.06; cl.inputs[2].default_value=.97; L(cl.outputs[0],b.inputs['Roughness'])
    bp=N('ShaderNodeBump'); bp.inputs['Strength'].default_value=1.; bp.inputs['Distance'].default_value=1.; L(height,bp.inputs['Height']); 
    if old['Normal'][0]: L(old['Normal'][0],bp.inputs['Normal'])
    L(bp.outputs[0],b.inputs['Normal'])
    if coat and OF[k]=='marble': L(math('MULTIPLY',ramp(up.outputs[2],.80,.97),coat),b.inputs['Coat Weight']); b.inputs['Coat Roughness'].default_value=.08
    elif coat: b.inputs['Coat Weight'].default_value=coat; b.inputs['Coat Roughness'].default_value=.08
    if OF[k] in('cloth','canvas'): b.inputs['Sheen Weight'].default_value=.08; b.inputs['Sheen Roughness'].default_value=.4
    if OF[k] in('velvet','pile'): b.inputs['Sheen Weight'].default_value=.9 if OF[k]=='velvet' else .25; b.inputs['Sheen Roughness'].default_value=.35; sv_=N('ShaderNodeVectorMath',operation='SCALE'); L(col,sv_.inputs[0]); sv_.inputs['Scale'].default_value=2.5; L(sv_.outputs[0],b.inputs['Sheen Tint'])      # the rim takes the DYED colour: dyed by vertex stain, a pale rim greys dark cloth
    m['surf']=1; undo.append((m,b,old,new))
def nojoints(me,w,lab):
    import numpy as np
    """'jt' per corner: 0 on carved slabs, bars and small stones (one block each), 1 on plain faces that would really be laid in courses"""
    co=np.zeros(len(me.vertices)*3,'f4'); me.vertices.foreach_get('co',co); co=co.reshape(-1,3); li=np.zeros(len(me.loops),'i4'); me.loops.foreach_get('vertex_index',li); u,k=np.unique(lab[w],return_inverse=True); k=k.ravel(); lo=np.full((len(u),3),1e9,'f4'); hi=-lo; P=co[li]
    for a in range(3): np.minimum.at(lo[:,a],k,P[:,a]); np.maximum.at(hi[:,a],k,P[:,a])
    e=np.sort(hi-lo,1); n=np.bincount(k); j=((e[:,1]>.32)&~((n>5400)&(e[:,0]<.42))).astype('f4'); a=me.attributes.get('jt') or me.attributes.new('jt','FLOAT','CORNER'); a.data.foreach_set('value',j[k]); endgrain(me,k,P,len(u))
def endgrain(me,k,P,n):
    """'eg' per corner of a wooden part: where it was sawn across (x, y in metres round the heart of the log, z = 1). A part has an end when it is 2.2 times longer than it is wide"""
    import numpy as np
    if not any(m and OF.get(m.name.split('.')[0][3:].replace('_scan','')) in('wood','oak','polish') for m in me.materials): return
    c=np.bincount(k,minlength=n).astype('f8'); mu=np.stack([np.bincount(k,P[:,a],n) for a in range(3)],1)/c[:,None]; D=P-mu[k]
    C=np.zeros((n,3,3))
    for a in range(3):
        for b in range(a,3): C[:,a,b]=C[:,b,a]=np.bincount(k,D[:,a]*D[:,b],n)/c
    _,E=np.linalg.eigh(C); Q=np.einsum('ij,ijk->ik',D,E[k]); ext=np.zeros((n,3)); [np.maximum.at(ext[:,a],k,np.abs(Q[:,a])) for a in range(3)]
    lt=np.empty(len(me.polygons),'i4'); me.polygons.foreach_get('loop_total',lt); fn=np.empty(len(lt)*3,'f4'); me.polygons.foreach_get('normal',fn); fn=np.repeat(fn.reshape(-1,3),lt,0)
    end=(np.abs((fn*E[k][:,:,2]).sum(1))>.8)&(ext[k,2]>2.2*ext[k,1]); half=np.hypot(ext[:,0],ext[:,1]); sc=np.minimum(1.,.30/np.maximum(half,1e-3)); r=(np.arange(n)*2654435761%4294967296)/4294967296.; r2=(r*97.3)%1
    room=np.maximum(0,.33-half*sc); o=np.stack([Q[:,0]*sc[k]+(room*np.cos(r*6.283)*(.3+.7*r2))[k],Q[:,1]*sc[k]+(room*np.sin(r*6.283)*(.3+.7*r2))[k],end.astype('f4')],1).astype('f4')
    a=me.attributes.get('eg') or me.attributes.new('eg','FLOAT_VECTOR','CORNER'); a.data.foreach_set('vector',o.ravel())
def islands(me,w,lt):      # w = welded point of every corner. Same number for everything that hangs together: a stone, a board, a bar
    import numpy as np
    nw=int(w.max())+1; fi=np.repeat(np.arange(len(lt)),lt); lab=np.arange(nw); st=np.r_[0,np.cumsum(lt)[:-1]]
    for _ in range(400):
        m=np.minimum.reduceat(lab[w],st); new=lab.copy(); np.minimum.at(new,w,m[fi]); new=new[new]; new=new[new]
        if (new==lab).all(): break
        lab=new
    h=((lab*2654435761)%4294967296/4294967296.).astype('f4'); a=me.attributes.get('isl') or me.attributes.new('isl','FLOAT','CORNER'); a.data.foreach_set('value',h[w]); nojoints(me,w,lab); return lab
def smooth():      # carved round things must not show their flat faces; hard edges stay
    import time; t0=time.time(); add=0; ns=0
    for me in sorted(bpy.data.meshes,key=lambda m:m.get('lod',0)):
        if me.get('sm') or not me.materials or not any(m and m.name.startswith('KD_') for m in me.materials) or len(me.polygons)<1: continue
        me['sm']=1; lim=.15 if me.materials[0] and OF.get(me.materials[0].name.split('.')[0][3:].replace('_scan','')) in('cloth','canvas') else .62
        import numpy as np
        n=len(me.vertices); 
        if n<3: continue
        if not me.get('shape') and me.get('lod',0)<=1 and add<float(os.environ.get('SHAPE','3e6')):      # at most 3 million extra in one picture
            import shape; co=np.empty(n*3,'f4'); me.vertices.foreach_get('co',co); co=co.reshape(-1,3); vi=np.empty(len(me.loops),'i4'); me.loops.foreach_get('vertex_index',vi); lt=np.empty(len(me.polygons),'i4'); me.polygons.foreach_get('loop_total',lt); key=np.round(co*2000).astype('i8'); _,w=np.unique(key[:,0]*6364136223846793005+key[:,1]*1442695040888963407+key[:,2]*2862933555777941757,return_inverse=True); w=w[vi]
            if shape.work(me,w,lt,islands(me,w,lt),co,vi,me.get('lod',0)): n=len(me.vertices); add+=len(me.polygons)-len(lt); ns+=1
        co=np.empty(n*3,'f4'); me.vertices.foreach_get('co',co); co=co.reshape(-1,3); vi=np.empty(len(me.loops),'i4'); me.loops.foreach_get('vertex_index',vi); lt=np.empty(len(me.polygons),'i4'); me.polygons.foreach_get('loop_total',lt); fn=np.empty(len(me.polygons)*3,'f4'); me.polygons.foreach_get('normal',fn); fn=fn.reshape(-1,3); ar=np.empty(len(me.polygons),'f4'); me.polygons.foreach_get('area',ar); pi=np.repeat(np.arange(len(lt)),lt)
        key=np.round(co*2000).astype('i8'); _,w=np.unique(key[:,0]*6364136223846793005+key[:,1]*1442695040888963407+key[:,2]*2862933555777941757,return_inverse=True); w=w[vi]; o=np.argsort(w,kind='stable'); ws=w[o]; st=np.r_[0,np.flatnonzero(np.diff(ws))+1,len(ws)]; out=fn[pi].copy(); acc=np.zeros_like(out)
        L=np.diff(st); mx=min(int(L.max()),24); base=np.repeat(st[:-1],L); ln=np.repeat(L,L); pos=np.arange(len(ws))-base; fs=fn[pi[o]]; as_=ar[pi[o]]
        wa=fs*as_[:,None]; sel=np.arange(len(ws)); tie=[]
        for k in range(mx):
            sel=sel[ln[sel]>k]; j=base[sel]+(pos[sel]+k)%ln[sel]; fj=fs[j]; g_=fs[sel]; ok=(fj[:,0]*g_[:,0]+fj[:,1]*g_[:,1]+fj[:,2]*g_[:,2])>lim; q=sel[ok]; j=j[ok]; acc[q]+=wa[j]; tie.append((q,j))
        for ca in list(me.color_attributes)[:1]:
            if ca.domain!='CORNER': continue
            cc=np.empty(len(vi)*4,'f4'); ca.data.foreach_get('color',cc); cc=cc.reshape(-1,4); cs=cc[o]; sm_=np.zeros_like(cs); wt=np.zeros(len(cs),'f4')
            ca_=cs*as_[:,None]
            for q,j in tie: sm_[q]+=ca_[j]; wt[q]+=as_[j]
            cc[o]=sm_/np.maximum(wt,1e-12)[:,None]; ca.data.foreach_set('color',cc.ravel())
        acc/=np.linalg.norm(acc,axis=1)[:,None]+1e-12; out[o]=acc; me.normals_split_custom_set(out)
        lab=islands(me,w,lt)
        import glass; glass.sort(me,w,lt,lab,co,vi)
        if any(m and m.name.split('.')[0] in('KD_Cloth','KD_Canvas') for m in me.materials):
            import sheets; ca=(list(me.color_attributes)or[None])[0]; cc=None
            if ca and ca.domain=='CORNER': cc=np.empty(len(vi)*4,'f4'); ca.data.foreach_get('color',cc); cc=cc.reshape(-1,4)
            sheets.mark(me,w,lt,lab,co,vi,ar,me.materials,cc)
    import resource; print('SHAPED',ns,'meshes, +%.1fM triangles, %.0f s, %.1f GB'%(add/1e6,time.time()-t0,resource.getrusage(resource.RUSAGE_SELF).ru_maxrss/1e6),flush=True)
ONESTONE=('FS_GO_',)
def on():
    smooth()
    import numpy as np
    pm=set()
    for o in bpy.data.objects:
        if o.type!='MESH': continue
        q=o; 
        while q: 
            if q.name.startswith('CP_') or q.get('prop'): pm.add(o.data.name); break
            q=q.parent
        if any(c.name.startswith('CP_') for c in o.users_collection) or (os.environ.get('PROPS') and not o.name.lower().startswith(('floor','ground','wall','stage','pav','back'))): pm.add(o.data.name)
    for me in bpy.data.meshes:
        if me.name in pm: a=me.attributes.get('prop') or me.attributes.new('prop','FLOAT','CORNER'); a.data.foreach_set('value',np.ones(len(me.loops),'f4'))
    raw=set()      # hewn from ONE stone (golems, statues, quarry blocks): never the joints of a wall
    for o in bpy.data.objects:
        if o.type=='MESH' and (o.get('onestone') or o.name.startswith(ONESTONE) or any(c.name.startswith(ONESTONE) for c in o.users_collection)): raw.add(o.data.name)
    for me in bpy.data.meshes:
        if me.name in raw: a=me.attributes.get('jt') or me.attributes.new('jt','FLOAT','CORNER'); a.data.foreach_set('value',np.zeros(len(me.loops),'f4')); a=me.attributes.get('onestone') or me.attributes.new('onestone','FLOAT','CORNER'); a.data.foreach_set('value',np.ones(len(me.loops),'f4'))
    for me in bpy.data.meshes:      # the stain layer is always the one that is drawn
        ca=me.color_attributes
        if len(ca): i=max(ca.find('Col'),0); ca.active_color_index=i; ca.render_color_index=i
        if len(ca) and ca[i].name!='Col': ca[i].name='Col'
    for m in bpy.data.materials:      # imported materials ask for it by the name of the first piece
        if m.name.startswith(('KD_','GN_','PH_')) and m.use_nodes:
            for n in m.node_tree.nodes:
                if n.type=='ATTRIBUTE' and n.attribute_type=='GEOMETRY' and n.attribute_name not in('isl','jt','prop','gw','em1','em2','em3','em4','eg','onestone'): n.attribute_name='Col'
    [lay(m) for m in list(bpy.data.materials) if m.name.startswith('KD_')]; mirror()
def off():
    for t,vi,frm in shifted:
        for l in list(vi.links): t.links.remove(l)
        if frm: t.links.new(frm,vi)
    shifted.clear()
    for w,b,o,new in world: [w.node_tree.nodes.remove(n) for n in new]; w.node_tree.links.new(b.outputs[0],o.inputs[0]); del w['mirror']
    world.clear()
    for m,b,old,new in undo:
        t=m.node_tree
        for s,(lk,v) in old.items():
            for l in list(b.inputs[s].links): t.links.remove(l)
            if v is not None: b.inputs[s].default_value=v
            if lk: t.links.new(lk,b.inputs[s])
        for n in new: t.nodes.remove(n)
        del m['surf']
    undo.clear()
