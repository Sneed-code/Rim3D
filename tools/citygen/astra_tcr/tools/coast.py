"""Drowned Coast, viewed across the water from the south or west."""
from random import Random

concrete = []
for colour, source in [('bcb394','concrete_layers'),('968b73','chipped_concrete'),
                       ('889286','concrete_moss'),('9c9583','concrete_panels')]:
    finish = mat('Salt concrete', colour, .76)
    scan(finish, source, 8, .64)
    if shot=='city':
        # Cool light returned by the shallow lagoon onto the concrete edges.
        bs=mats[finish].node_tree.nodes.get('Principled BSDF')
        link(mats[finish].node_tree,bs.inputs[0].links[0].from_socket,bs.inputs['Emission Color'])
        value(bs,'Emission Strength',.52)
    concrete.append(finish)
salt = mat('Breaker', 'b6dbcf', .48, 0, .13)
wash = mat('Backwash', '589d96', .41, 0, .05)

def flooded_hotel(x, y, w, d, h, heading, seed):
    """Lean the complete frame, keeping column ends in the slab planes."""
    rng = Random(seed)
    pick_one = rng.choice
    tilt = rng.uniform(-.3, .3)
    roll = pick_one((-1, 1))*rng.uniform(.05, .28)*34/w
    material = pick_one(concrete)
    footing = -3.5 - abs(tilt)*d/2 - abs(roll)*w/2
    frame = (Matrix.Translation((x, y, footing)) @
             Matrix.Rotation(radians(heading), 4, 'Z') @
             Matrix.Rotation(tilt, 4, 'X') @ Matrix.Rotation(roll, 4, 'Y'))
    offset = frame.to_3x3() @ Vector((0, 0, h*.42))
    frame.translation -= Vector((offset.x,offset.y,0))
    faces = [(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(4,5,6,7),(3,2,1,0)]
    def part(u, v, z, width, depth, height, m):
        vertices = [frame @ Vector((u+dx*width*.5, v+dy*depth*.5, level))
                    for level in (z,z+height)
                    for dx,dy in ((-1,-1),(1,-1),(1,1),(-1,1))]
        geom(vertices, faces, m)
    # The lost balcony bays expose the corridor and stairwell.
    part(0,0,0,w-8,d-8,h-.2,dark)
    nx, ny = round(w/5), round(d/5)
    bx, by = w/nx, d/ny
    for floor in range(h//3):
        z = floor*3
        part(0,0,z,w-4,d-4,.39,material)
        for axis, count, step, width in ((0,nx,bx,d),(1,ny,by,w)):
            for side in (-1,1):
                def bay(u, v, base, width, depth, thick, m):
                    if axis:part(v,u,base,depth,width,thick,m)
                    else:part(u,v,base,width,depth,thick,m)
                for i in range(count):
                    along = (i+.5-count*.5)*step
                    depth = side*(width/2-1.)
                    face = side*(width/2-2.36)
                    damage = rng.random()
                    coating = material if rng.random()<.74 else pick_one(concrete)
                    # Inner columns continue through missing balconies.
                    bay(along-step*.43,face,z+.39,.55,.59,2.61,coating)
                    if damage < .15 + .24*(floor < 5):
                        if damage<.09:
                            bay(along,face,z+.39,step*.67,.41,.54,shore)
                        continue
                    span = step if axis==0 else step*(.59 if i in (0,count-1) else 1.)
                    bay(along,depth,z,span,2.06,.38,coating)
                    if damage < .61:
                        bay(along,side*(width/2-.11),z+.38,span*.93,.19,.61,coating)
                    if damage > .81:
                        centre = frame @ Vector((along,depth,z+.38) if not axis else (depth,along,z+.38))
                        bush(*centre,rng.uniform(1.,2.13),rng.uniform(1.3,3.8))
    part(0,0,h-.2,w-4,d-4,.39,material)
    part(0,0,h+.19,7,8,3.4,concrete[2])
    part(0,0,h+3.59,7.8,8.8,.49,material)
    for _ in range(19):
        u = rng.uniform(-w*.39,w*.39)
        v = rng.choice((-1,1))*rng.uniform(.23,.39)*d
        pt = frame @ Vector((u,v,h+.19))
        bush(*pt,rng.uniform(1.55,4.6))
    for i in range(nx):
        if rng.random()<.44:
            part((i+.5-nx*.5)*bx,d*.5-2.37,h+.19,.58,.58,rng.uniform(1.,4.),material)
    if shot=='city':
        # Local surf at the hard edge of the slumped reef.
        for i in range(89):
            phi = rng.uniform(-pi, pi)
            u = (w*.52+rng.uniform(1,10))*cos(phi)
            v = (d*.54+rng.uniform(1,10))*sin(phi)
            if abs(abs(u)-34)<2.5 and y<1000:continue
            xx, yy = place(x,y,heading,u,v)
            cyl(xx,yy,-2.32,rng.uniform(.85,2.6),rng.uniform(.43,1.58),shore,6,.57)
            if i%3:
                block(xx+1.5*cos(phi),yy+1.5*sin(phi),-2.11,2.7,1.2,.15,
                      salt if i%5 else wash,heading+degrees(phi)+90)
        for i in range(46):
            angle = i*tau/46
            u, v = (w*.53+6)*cos(angle),(d*.56+6)*sin(angle)
            xx, yy = place(x,y,heading,u,v)
            if rng.random()<.64:
                block(xx,yy,-2.13,1.1+rng.random()*3.6,.4+rng.random()*1.4,.19,
                      pick_one([wash,wash,salt]),heading+degrees(angle)+90)
            if rng.random()<.3:
                cyl(xx,yy,-2.28,rng.uniform(1.25,3.15),rng.uniform(1.3,4),shore,7,.78)

def boat_wake(x,y,heading,index):
    if index%4:return
    rng = Random(index+500)
    for side in (-1,1):
        for j in range(21):
            dx = -6-j*1.73
            dy = (1.3+.47*j+rng.uniform(-.6,.6))*side
            xx, yy = place(x,y,heading,dx,dy)
            if rng.random()>.38*j/20:
                block(xx,yy,-2.1,1.93,rng.uniform(.4,1.7),.13,
                      salt if j<8 or rng.random()<.13 else wash,heading-15*side)

if shot=='city':
    t = mats[water].node_tree
    b = t.nodes.get('Principled BSDF')
    pos = node(t,'NewGeometry').outputs['Position']
    orient = node(t,'VectorMath')
    orient.operation = 'MULTIPLY'
    value(orient,1,(.064,.275,.1))
    link(t,pos,orient.inputs[0])
    crest = node(t,'TexNoise')
    value(crest,'Scale',1)
    value(crest,'Detail',4.)
    value(crest,'Distortion',.24)
    link(t,orient.outputs[0],crest.inputs[0])
    breeze = crest.outputs['Fac']
    mixwater = node(t,'MixRGB')
    link(t,b.inputs[0].links[0].from_socket,mixwater.inputs[1])
    value(mixwater,2,(.24,.49,.48,1))
    link(t,ramp(t,breeze,[(.42,(0,)*3),(.65,(.082,)*3),(.76,(.38,)*3),(.82,(.68,)*3)]),mixwater.inputs[0])
    link(t,mixwater.outputs[0],b.inputs[0])
    value(b,'Roughness',.26)
    bump(t,b,breeze,.76,1.18)

# Sheet repairs, fishing decks and walkways. The frame remains inside the lot.
sheets = []
for source, colour, metal in [
    ('corrugated_iron','be997a',.42),
    ('box_profile_metal_sheet','a7b1b3',.58),
    ('corrugated_iron_03','b38561',.38),
    ('green_metal_rust','65928d',.45),
    ('corrugated_iron_02','bac1bc',.51),
    ('roof_planks','957461',0),
    ('blue_metal_plate','648093',.47),
    ('corrugated_iron','a7553c',.43),
]:
    material = mat('Salvaged sheeting',colour,.54,metal)
    scan(material,source,4,.64)
    sheets.append(material)
boards = mat('Landing boards','967357',.67)
scan(boards,'roof_planks',4,.62)
meshnet = mat('Net','45675b',.83,texture='Fibre')

def cluster_decks(x,y,w,d,a,seed):
    rng = Random(seed)
    def xy(u,v):
        return place(x,y,a,u,v)
    # One open cross-alley connects the pier to every shed.
    gap = rng.uniform(1.8,2.6)
    aisle = rng.uniform(-.13,.13)*d
    block(*xy(0,aisle),-.24,w,gap,.65,boards,a)
    for side in (-1,1):
        depth = d/2 - side*aisle - gap/2
        row = aisle + side*(gap+depth)*.5
        n = max(1,round(w/rng.uniform(7.3,13.1)))
        widths = [rng.uniform(.74,1.28) for _ in range(n)]
        left = -w/2
        for weight in widths:
            bay = weight*w/sum(widths)
            centre = left+bay/2
            left += bay
            X,Y = xy(centre,row)
            block(X,Y,-.22,bay-.05,depth,.63,boards,a)
            for i in (-1,1):
                u = centre+i*(bay*.5-.32)
                for j in (-1,1):
                    v = row+j*(depth*.5-.36)
                    pile = rng.uniform(2.76,3.81) if side==j else 2.5
                    cyl(*xy(u,v),-2.25,.22,pile,steel,7)
                block(*xy(u,row),-.49,.35,depth,.27,dark,a)
            if depth>6 and rng.random()<.13:
                # Split net racks on the open drying platforms.
                for offset in (-.23,.23):
                    xx,yy = xy(centre+bay*offset,row)
                    for end in (-1,1):
                        cyl(*place(xx,yy,a,0,end*depth*.25),.41,.11,1.8,steel,6)
                    block(xx,yy,1.67,bay*.28,depth*.5,.06,meshnet,a)
                    block(xx,yy,2.18,.13,depth*.51,.12,boards,a)
                continue
            # Leave a landing at the outer face and walk space at the front.
            length = depth*rng.uniform(.63,.83)
            half = (bay-.74)*.5
            centre_y = row-side*(depth-length)*.12
            height = .41+rng.uniform(2.73,4.98)
            if bay>8 and rng.random()<.2:height+=2.77
            ridge = rng.uniform(.59,1.54)
            roofing = rng.choice(sheets)
            body = rng.choice((boards,concrete[1],sheets[5],sheets[2],concrete[2]))
            front = -side*length/2
            def pt(u,v,z):
                return (*xy(centre+u,centre_y+v),z)
            block(*pt(0,0,.41),2*half,length,height-.41,body,a)
            # Gable ends, an open door with a shaded threshold and a work window.
            for sign in (-1,1):
                edge = sign*length/2
                geom([pt(-half,edge,height),pt(half,edge,height),pt(0,edge,height+ridge)],
                     [(0,1,2) if sign<0 else (2,1,0)],body)
                block(*pt(-half*.43,edge,.42),1.35,.12,2.35,dark,a)
                block(*pt(half*.38,edge,1.51),half*.79,.14,.84,
                      glow if (night or dusk) and rng.random()<.34 else dark,a)
            block(*pt(0,front-.4*side,2.92),half*1.69,1.15,.12,rng.choice(sheets),a)
            run = half+.26
            end = length/2+.32
            for sign in (-1,1):
                def skin(r0,r1,l0,l1,z,m):
                    points = [pt(sign*run*r,v,height+ridge*(1-r)+z)
                              for r,v in ((r0,l0),(r1,l0),(r1,l1),(r0,l1))]
                    geom(points,[(0,1,2,3) if sign>0 else (3,2,1,0)],m)
                skin(0,1,-end,end,0,roofing)
                if rng.random()<.72:
                    start = rng.uniform(-.92,.25)*end
                    skin(.08,.91,start,min(end,start+rng.uniform(1.3,3.6)),.037,rng.choice(sheets))
                block(*pt(sign*run,0,height-.095),.125,2*end,.21,steel,a)
            block(*pt(0,0,height+ridge-.06),.24,2*end,.18,steel,a)
            if rng.random()<.48:
                xx,yy = xy(centre+half*.4,centre_y+length*.22)
                cyl(xx,yy,height,.29,ridge+.89,steel,8)
                cyl(xx,yy,height+ridge+.89,.49,.26,roofing,8,.13)
            if rng.random()<.48:
                xx,yy = xy(centre,centre_y+side*(length*.5+.57))
                block(xx,yy,.41,2.28,.74,.71,rng.choice((rust,blue,steel)),a)
