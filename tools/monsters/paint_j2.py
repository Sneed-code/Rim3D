"""Bakeable stone, foundry glass and trapped metal."""
import os

LOOK = os.getenv('LOOK','')


def metal(lead=False):
    from stuff import S
    n=S("lead" if lead else "pin")
    oxidation=n.ramp(n.noise(38,5),(.39,.05),(.59,.94))
    c=n.mix(oxidation,(.085,.093,.105),(.34,.385,.39) if lead else (.32,.078,.016))
    scan=n.tex('rusty_metal_04','Diffuse',1.15)
    c=n.mix(.36,c,n.tone(scan,sat=.12 if lead else .94))
    h=n.bump(n.tex('rusty_metal_04','Disp',1.15),.017,.75)
    return n.set(Base_Color=c,Metallic=n.ramp(oxidation,(0,.93),(1,.27)),
                 Roughness=n.ramp(oxidation,(0,.25),(1,.73)),Normal=n.bump(n.noise(360),.001,.6,h))


def masonry(part="skin"):
    from stuff import S
    n=S(part)
    mul=lambda x,y:n.math("MULTIPLY",x,y)
    add=lambda x,y:n.math("ADD",x,y)
    marble=LOOK=="marble"
    basalt=LOOK=="basalt"
    fine=n.noise(210,3)
    clouds=n.noise(7,5)
    scan="marble_cliff_01" if marble else "dark_rock" if basalt else "sandstone_cracks"
    patch=n.ramp(clouds,(.39,.04),(.63,.8))
    albedo=n.mix(patch,n.tex(scan,"Diffuse",1.85),n.tex("rock_face_03","Diffuse",1.6))
    light=n.grey(albedo)
    if basalt:
        c=n.ramp(light,(.005,(.012,.014,.018)),(.18,(.105,.109,.115)))
    elif marble:
        c=n.ramp(light,(.02,(.33,.344,.36)),(.34,(.86,.842,.78)))
        vein=n.noise(3,6,.56,(1,1,3))
        c=n.mix(n.ramp(vein,(.478,0),(.49,.8),(.509,0)),c,(.12,.135,.16))
    else:
        c=n.ramp(light,(.045,(.142,.114,.083)),(.41,(.61,.542,.418)))
    h=n.bump(n.mix(patch,n.tex(scan,"Disp",1.85),n.tex("rock_face_03","Disp",1.6)),.026,.78)
    pits=n.ramp(n.cells(85 if basalt else 140,"F1"),(.08,0),(.29 if basalt else .19,1))
    h=n.bump(pits,.0035,.78,h)
    c=n.mix(.46,c,pits,"MULTIPLY")
    up=n.up()
    nook=n.nook(.057)
    nook.node.inputs[1].links[0].from_node.samples=4
    shelter=n.attr("M_shelter")
    side=n.ramp(up,(.04,1),(.8,0))
    # Parallel comb teeth, curved round changes of plane, broken into short strokes
    row=add(mul(n.high(),1140),mul(n.noise(6,2),86))
    teeth=n.math("SINE",row)
    comb=mul(mul(side,n.ramp(n.noise(26,3),(.472,0),(.624,1))),teeth)
    pick=mul(nook,n.cells(78,'F1'))
    h=n.bump(add(mul(comb,.152),pick),.0024,.77,h)
    rain=n.noise(29,4,.59,(1,1,.073))
    streak=mul(mul(side,add(.24,mul(shelter,.74))),n.ramp(rain,(.46,0),(.624,.42 if marble else .49 if basalt else .7)))
    c=n.mix(streak,c,(.16,.155,.127) if not basalt else (.42,.415,.38),"MULTIPLY" if not basalt else "MIX")
    crust=n.ramp(add(add(mul(nook,1.22),mul(n.math("MAXIMUM",0,mul(up,-1)),.44)),
                     add(mul(shelter,.15),mul(n.noise(44,4),.67))),(.71,0),(.99,.94))
    c=n.mix(crust,c,(.014,.013,.012))
    h=n.bump(mul(crust,n.cells(125,'F1')),.004,.83,h)
    moss=mul(n.ramp(add(nook,mul(clouds,.91)),(.74,0),(1.06,.91)),n.ramp(fine,(.31,.3),(.55,1)))
    if not marble:
        c=n.mix(moss,c,(.073,.084,.025))
        h=n.bump(mul(moss,fine),.008,.73,h)
        colony=n.ramp(add(n.cells(21,'F1'),mul(n.noise(140),.32)),(.24,.42),(.36,1),(.413,0))
        lichen=mul(colony,n.ramp(n.noise(9,5),(.493,0),(.62,1)))
        c=n.mix(lichen,c,(.69,.181,.015) if basalt else (.405,.436,.235))
        h=n.bump(lichen,.003,.81,h)
    c=n.mix(n.ramp(n.attr("M_rust"),(.19,0),(.68,.71)),c,(.29,.066,.013))
    c=n.mix(n.ramp(n.attr("M_fresh"),(.37,0),(.75,.95)),c,(.31,.30,.28) if basalt else (.79,.72,.59))
    lime=n.ramp(add(n.attr("M_lime"),mul(n.noise(69),.74)),(.72,0),(.95,.97))
    c=n.mix(lime,c,(.87,.839,.743))
    h=n.bump(lime,.002,.7,h)
    gild=0.
    if marble:
        gild=mul(1 if part=='nail' else n.attr("M_gilt"),n.ramp(n.noise(52,5),(.38,0),(.51,1)))
        c=n.mix(gild,c,n.ramp(nook,(0,(.79,.441,.097)),(.5,(.104,.048,.009))))
    return n.set(Base_Color=n.mix(.34,c,fine,"MULTIPLY"),Metallic=gild,
                 Roughness=n.math("SUBTRACT",add(.52,mul(fine,.38)),mul(gild,.4)),
                 Normal=n.bump(fine,.00145,.74,h))


SKIN={'Gutterfiend':masonry}
HARD={'ivory':lambda:masonry('ivory'),'lead':lambda:metal(True),'pin':metal,
      'nail':lambda:masonry('nail'),'tooth':lambda:masonry('tooth')}
EYE={}


def clinker():
    from stuff import S
    n=S("slag")
    mul=lambda x,y:n.math("MULTIPLY",x,y)
    add=lambda x,y:n.math("ADD",x,y)
    char=LOOK=='charcoal'
    glass=LOOK=='obsidian'
    n.each(.29)
    ash=n.noise(11,5)
    grain=n.noise(165,4,.61,(1,1,.22) if char else None)
    rock='tree_bark_03' if char else 'dark_rock'
    patch=n.ramp(ash,(.41,0),(.62,.92))
    scan=n.mix(patch,n.tex(rock,'Diffuse',1.48),n.tex('rock_face_03','Diffuse',1.9))
    c=n.ramp(n.grey(scan),(.004,(.006,.007,.009)),(.175,(.083,.075,.067)))
    h=n.bump(n.mix(patch,n.tex(rock,'Disp',1.48),n.tex('rock_face_03','Disp',1.9)),.006 if glass else .031,.81)
    if glass:
        c=n.times(c,(.27,.38,.55))
        rough=n.ramp(ash,(.3,.074),(.68,.257))
    elif char:
        edge=n.ramp(add(mul(n.attr("M_edge"),.57),mul(grain,.71)),(.66,.01),(.90,.94))
        c=n.mix(edge,c,(.68,.65,.62))
        h=n.bump(n.cells(29),.009,.8,h)
        rough=n.ramp(grain,(.32,.51),(.66,.92))
    else:
        foam=n.ramp(n.cells(52,"F1"),(.135,0),(.263,.98),(.34,.73))
        h=n.bump(foam,.006,.87,h)
        c=n.mix(foam,(.006,.004,.004),c)
        rust=mul(n.ramp(n.cells(79,'F1'),(.13,1),(.255,0)),patch)
        c=n.mix(rust,c,(.46,.094,.011))
        h=n.bump(rust,.002,.7,h)
        rough=n.ramp(ash,(.38,.165),(.62,.79))
    # Warp the fracture network before computing distance to the edge.
    noise=n.new("ShaderNodeTexNoise",Vector=n.at,Scale=19,Detail=4).outputs["Color"]
    offset=n.new("ShaderNodeVectorMath")
    offset.operation="SCALE"
    n.t.links.new(noise,offset.inputs[0])
    offset.inputs["Scale"].default_value=.018 if glass else .049
    warp=n.new("ShaderNodeVectorMath")
    n.t.links.new(n.at,warp.inputs[0])
    n.t.links.new(offset.outputs[0],warp.inputs[1])
    n.at=warp.outputs[0]
    if char:
        n.at=n.new("ShaderNodeMapping",Vector=n.at,Scale=(1,1,.54)).outputs[0]
    fissure=n.ramp(n.cells(19 if char else 5 if glass else 8),(0,1),(.036 if char else .027,0))
    crack=mul(fissure,n.ramp(n.noise(6,4),(.54 if glass else .36,.0),(.68 if glass else .54,.94)))
    h=n.bump(n.math('SUBTRACT',1,fissure),.005,.88,h)
    h=n.bump(grain,.00042 if glass else .0018,.65,h)
    hot=n.attr("M_hot")
    # Pockets of hotter material remain at depth under a mottled cooling film.
    depth=n.ramp(add(mul(ash,.64),mul(grain,.36)),(.33,.32),(.57,.68),(.716,1))
    inner=mul(n.ramp(hot,(.25,0),(.86,.87),(.99,1)),depth)
    eyes=n.ramp(hot,(.91,0),(.99,.97))
    fissure_heat=mul(crack,add(.22 if char else .33,mul(.49 if char else .75,ash)))
    heat=n.math("MAXIMUM",fissure_heat,n.math("MAXIMUM",inner,eyes))
    glow=n.ramp(heat,(0,(0,0,0)),(.116,(.055,.001,0)),(.35,(.28,.011,.0004)),
                (.64,(1,.132,.004)),(.89,(1,.53,.055)),(1,(1,.874,.48)))
    return n.set(Base_Color=c,Roughness=rough,Metallic=.05 if char else .26,
                 Normal=h,Emission_Color=glow,Emission_Strength=n.math("ADD",3.8,mul(.2,grain)))


HARD['slag']=clinker
