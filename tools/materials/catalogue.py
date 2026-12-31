"""catalogue.py: writes assets/materials.json, the ONE list of materials of both games (docs/design/materials.md).
One row = one exact material: its own scan, how large that scan is in life, colour, gloss, and how it ages. Add a row here, run forge.py NAME, then check_surfaces.py --sheets."""
import json,os
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
# karth: sheets that existed before this list; built by the recipe of the same name in mats.py ('scan' says whose marks they carry)
KARTH=dict(
 OakFine=('wood',2.,'oak (planed)'),Timber=('wood',2.,'rough_wood'),TimberPale=('wood',2.,'coated_pine'),Cherry=('wood',2.,'lacquered_cherry_wood'),
 PalStone=('stone',4.,'worn_rock_natural_01'),PalGrey=('stone',4.,'worn_rock_natural_01'),StoneCream=('stone',2.,'Rock042S'),StoneGrey=('stone',2.,'rock_boulder_dry'),RuinStone=('stone',2.,'rock_face_03'),Mortar=('stone',2.,'rock_3'),
 DeckStone=('stone',2.,'Rock030'),DeckStoneB=('stone',2.,'Rock060'),PaveWarm=('stone',2.,'rock_surface'),CeilRock=('stone',4.,'rock_face_04'),Sand=('ground',3.,'coast_sand_01'),Coal=('stone',1.,'gray_rocks'),
 Marble=('marble',3.,'Marble012'),MarbleRed=('marble',3.,'Marble016'),BlackStone=('stone',3.,'dark_rock_02'),
 Clay=('clay',2.,'Clay002'),ClayPale=('clay',2.,'Clay005'),Firebrick=('clay',2.,'factory_brick'),Plaster=('plaster',3.,'rough_plaster_03'),Glaze=('glaze',2.,'crackle'),Liquid=('glaze',1.,'none: bubbles, eyes of fat and film are drawn'),Paper=('paper',.4,'Paper001'),Wax=('wax',0.5,'none: drawn'),Roast=('food',.25,'none: drawn'),
 IronRust=('metal',2.,'rusty_metal_04'),Verdigris=('metal',2.,'Metal018'),
 Lacquer=('glaze',2.,'crackle'),Cloth=('cloth',.8,'Fabric036'),Hessian=('cloth',.5,'hessian_230'),Leather=('leather',.5,'brown_leather'))
W=lambda scan,m,c,turn=1,**k:dict(family='wood',scan=scan,metres=m,color=c,turn=turn,**k)
S=lambda scan,m,c,**k:{'family':'stone','scan':scan,'metres':m,'color':c,**k}
M=lambda scan,m,c,t,rough,tarnish,scratch,**k:dict(family='metal',scan=scan,metres=m,color=c,tarnishColor=t,rough=rough,tarnish=tarnish,scratch=scratch,**k)
P=lambda scan,m,c,under,**k:{'family':'paint','scan':scan,'metres':m,'color':c,'under':under,**k}
C=lambda scan,m,c,**k:{'family':'cloth','scan':scan,'metres':m,'color':c,**k}
L=lambda scan,m,c,**k:{'family':'leather','scan':scan,'metres':m,'color':c,**k}
NEW=dict(
 Walnut=W('walnut_veneer_02',.6,(.31,.205,.14),tone=.20,rough=.42),
 Ash=W('Wood061',.6,(.62,.51,.385),rough=.5),
 Maple=W('white_maple_veneer',1.2,(.74,.62,.465),tone=.085,rough=.4),
 Teak=W('Wood066',.9,(.45,.295,.17),tone=.17,rough=.46),
 Mahogany=W('Wood060',.9,(.29,.125,.075),tone=.2,rough=.36),
 Rosewood=W('rosewood_veneer1',1.2,(.24,.085,.05),0,tone=.24,rough=.32,bump=.03,relief=.25),
 BlackOak=W('black_oak_veneer',1.2,(.105,.092,.083),tone=.24,rough=.5),
 Cedar=W('Wood063',.9,(.50,.28,.155),tone=.17,rough=.58),
 Driftwood=W('Wood086',.9,(.50,.48,.44),tone=.16,rough=.82,bump=.24,hue=.15),
 Plywood=W('plywood',1.2,(.62,.475,.32),tone=.12,rough=.6),
 Bamboo=W('Bamboo001B',1.3,(.60,.485,.27),0,tone=.15,rough=.42,bump=.2,hue=.35),
 Granite=S('Granite005B',.9,(.47,.46,.455),tone=.24,bump=.10,rough=.62),
 Basalt=S('Rock041',1.2,(.20,.195,.19),tone=.2,bump=.18,rough=.8),
 GraniteRed=S('Granite001A',.9,(.47,.31,.255),tone=.24,bump=.10,rough=.6),
 Slate=S('Rock018',1.2,(.205,.225,.25),tone=.17,bump=.20,rough=.6,hue=.3),
 Sandstone=S('Rock004',1.4,(.66,.49,.325),tone=.13,bump=.2,rough=.85),
 Limestone=S('rock_01',1.2,(.70,.65,.555),tone=.12,bump=.17,rough=.8,hue=.35),
 Travertine=S('Travertine001',1.2,(.70,.62,.50),tone=.11,bump=.1,rough=.45,hue=.35),
 Concrete=S('Concrete044D',1.4,(.47,.465,.45),tone=.13,bump=.13,rough=.85),
 ConcreteSmooth=S('Concrete047A',1.6,(.58,.575,.555),tone=.10,bump=.09,rough=.7),
 MarbleGreen=S('Marble009',1.5,(.085,.15,.115),family='marble',tone=.42,bump=.05,rough=.2,hue=.6),
 MarbleBlack=S('Marble006',1.5,(.12,.115,.112),family='marble',tone=.55,bump=.05,rough=.18,hue=.5),
 MarbleBlue=S('Marble023',1.5,(.15,.19,.24),family='marble',tone=.42,bump=.05,rough=.2),
 # metal: colour where it is rubbed, colour where it is tarnished, gloss where rubbed, share tarnished, scratches
 Iron=M('Metal003',2.,(.335,.335,.34),(.205,.20,.197),.285,.70,.30,patch=.6,soft=2.2,hammer=60,beat=.3,dull=.57,rust=.008),
 IronWorn=M('Metal054A',2.,(.42,.415,.41),(.275,.265,.257),.30,.60,.45,patch=.45,soft=2.2,hammer=60,beat=.35,dull=.58,turn=1),
 CastIron=M('Metal041A',.8,(.40,.397,.39),(.25,.243,.237),.34,.55,.15,cast=.13,dull=.64),
 Steel=M('Metal002',1.,(.74,.735,.725),(.52,.51,.495),.22,.32,.45,patch=.5,soft=2.,dull=.52,brush=.5,turn=2),
 SteelBrushed=M('Metal009',.6,(.73,.735,.74),(.52,.52,.525),.27,.18,.2,brush=1.6),
 Plate=M('Metal015',.5,(.72,.72,.72),(.43,.42,.41),.20,.30,.5,hammer=26,turn=1),
 Galvanised=M('Metal040',1.,(.66,.675,.685),(.50,.52,.53),.33,.22,.2,spangle=.075),
 Aluminium=M('Metal050B',1.,(.80,.805,.81),(.60,.60,.605),.28,.28,.55,brush=.5,turn=2),
 Titanium=M('Metal059A',1.,(.60,.575,.545),(.40,.38,.36),.30,.32,.3,brush=.7,turn=3),
 Plasteel=M('Metal061B',1.,(.50,.565,.605),(.34,.39,.42),.26,.28,.3,brush=.25),
 Brass=M('Metal057C',1.,(.83,.67,.39),(.715,.565,.325),.20,.30,.4,brush=.35),
 BrassDull=M('Metal047B',1.,(.66,.51,.295),(.48,.37,.215),.27,.58,.35,turn=1,dull=.58,skin=.014,speck=.12),
 Bronze=M('Metal017',1.,(.68,.47,.28),(.585,.40,.24),.24,.55,.3,cast=.09,green=.10,turn=2,dull=.55),
 Copper=M('Metal058A',.8,(.78,.49,.35),(.665,.41,.29),.22,.38,.35,hammer=24,turn=1),
 Gold=M('Metal048C',.8,(.95,.75,.37),(.86,.66,.32),.17,.24,.25,turn=2,dull=.48),
 Silver=M('Metal049C',.8,(.87,.855,.825),(.74,.72,.69),.17,.27,.3,turn=3,dull=.46),
 Gilt=M('Metal042A',.35,(.88,.68,.34),(.77,.58,.285),.22,.33,.2,turn=3,dull=.55),
 Lead=M('Metal063',.8,(.46,.47,.49),(.30,.305,.315),.42,.45,.45,cast=.12,dull=.66),
 Blade=M('Metal049A',.35,(.80,.80,.795),(.56,.55,.53),.15,.20,.5,brush=.5,dull=.42),
 PlateDark=M('Metal062A',.5,(.25,.26,.285),(.195,.20,.215),.24,.13,.4,brush=.2,dull=.5),
 Rust=S('Rust007',1.,(.36,.185,.10),family='rust',tone=.20,bump=.2,rough=.88,hue=.5),
 # paint comes whole: chips, rust and fading are wear and are laid by surface.py (docs/design/condition.md), never painted into a sheet
 PaintedSteel=P('Plastic013A',.6,(.60,.61,.60),None,bump=.12,rough=.36),
 PaintedWood=P('Wood059',1.,(.66,.65,.62),None,bare='wood',turn=1,bump=.10,rough=.48),
 GreenPaint=P('Wood076',1.,(.125,.205,.16),None,bare='wood',turn=1,bump=.10,rough=.44),
 RedPaint=P('Paint001',.8,(.36,.085,.06),None,bump=.20,rough=.34),
 PowderCoat=P('Metal027',.6,(.23,.235,.24),None,rough=.5),
 Enamel=P('Paint004',.6,(.82,.82,.79),None,rough=.20,craze=.5,lines=.25),
 Cotton=C('Fabric082A',.45,(.74,.73,.70)),
 Linen=C('rough_linen',.3,(.66,.60,.49)),
 Canvas=C('Fabric066',.8,(.50,.455,.37),rep=2,tone=.15),
 SailCloth=C('Fabric044',.5,(.70,.65,.55),threads=1.0),
 Wool=C('caban',.35,(.635,.612,.576),rough=.92),
 Felt=C('Fabric086',.3,(.42,.41,.40),rough=.95),
 Knit=C('Fabric019',.5,(.62,.59,.54),tone=.16,bump=.34),
 Fleece=C('polar_fleece',.4,(.55,.53,.50),rough=.95),
 # cloth is undyed here: the colour comes from the stain on the piece (kd.stain), or every dyed seat turns the sheet's colour
 Velvet=C('velour_velvet',.3,(.553,.541,.529),rough=.8,tone=.045,bump=.10),
 Silk=C('Fabric035',.35,(.72,.66,.54),rough=.27,bump=.10,gloss=1),
 Denim=C('Fabric069',.5,(.17,.235,.36),tone=.2),
 Twill=C('Fabric077',.22,(.36,.36,.31)),
 Ballistic=C('Fabric061',.4,(.21,.215,.19),tone=.16),
 Mail=C('Chainmail001',.75,(.36,.36,.36),family='mail',tone=.35,bump=.5,rough=.4,metal=1),
 Cord=C('Rope001',.12,(.55,.45,.30),tone=.22,bump=.45,rough=.88),
 Hide=L('Leather030',.4,(.33,.205,.12)),
 HideDark=L('Leather032',.35,(.125,.10,.085),tone=.22),
 HideRed=L('Leather033A',.35,(.27,.075,.045),tone=.2),
 HideWorn=L('Leather028',.5,(.24,.15,.10),tone=.22,rough=.6),
 Suede=L('scuba_suede',.4,(.47,.34,.22),even=1,tone=.10,rough=.93),
 ScaleHide=L('Leather008',.35,(.16,.15,.12),tone=.3,bump=.4),
 Horn=L('Wood040',.4,(.30,.215,.145),family='bone',tone=.13,bump=.05,rough=.26,turn=1),
 Quilt=C('Fabric081A',.35,(.60,.55,.46),quilt=7),
 Soil=S('farm_soil',1.,(.25,.18,.125),family='ground',tone=.3,bump=.4,rough=.95,flat=0,hue=.6),
 Rubber=L('Rubber004',.5,(.11,.11,.113),family='rubber',tone=.18,bump=.12,rough=.78),
 Plastic=L('Plastic018B',.5,(.30,.305,.31),family='plastic',tone=.025,bump=.06,rough=.38),
 Cardboard=L('Paper006',.5,(.56,.43,.29),family='paper',tone=.10,bump=.1,rough=.9),
 Bone=L('Ivory001B',.4,(.76,.69,.545),family='bone',tone=.03,bump=.05,rough=.36,pores=1.),
 Porcelain=P('Porcelain002',.6,(.84,.835,.81),None,family='glaze',rough=.14,craze=.8),
 Terracotta=S('patio_tiles',.5,(.555,.30,.20),family='clay',recipe='pottery',tone=.085,bump=.10,rough=.82,burn=.22,hue=.3),
 Pottery=S('terracotta_floor_tiles',.5,(.47,.26,.18),family='clay',recipe='pottery',tone=.09,bump=.09,rough=.72,burn=.45,hue=.3),
 PotteryPale=S('brown_floor_tiles',.5,(.66,.545,.41),family='clay',recipe='pottery',tone=.085,bump=.09,rough=.78,burn=.25,hue=.5),
 BrickRed=S('medieval_red_brick',2.,(.41,.25,.195),family='clay',tone=.24,bump=.35,rough=.88,flat=0,hue=.8),
 RoofTile=S('clay_roof_tiles_03',2.,(.50,.255,.17),family='clay',tone=.24,bump=.4,rough=.85,flat=0,hue=.8),
 Thatch=S('thatch_roof_angled',1.6,(.44,.37,.26),family='thatch',tone=.35,bump=.5,rough=.95,flat=0,hue=.4))
SAME={'Quilt':'Quilt','PalGrey':'PalStone, quarried greyer: one stone in two tones, as real quarries give'}
def rows():
    out=[dict(name=k,family=f,metres=m,scan=s,recipe='mats',**({'turn':1} if k in('Cherry','TimberPale') else {})) for k,(f,m,s) in KARTH.items()]+[dict(name=k,**v) for k,v in NEW.items()]
    for r in out: r.get('color') and r.update(color=list(r['color'])); [r.update({q:list(r[q])}) for q in('tarnishColor','under') if r.get(q)]
    return sorted(out,key=lambda r:(r['family'],r['name']))
if __name__=='__main__':
    txt='{\n "comment": "The one material list of both games, written by tools/materials/catalogue.py: change it there. metres: how much one sheet covers in life.",\n "sameStuff": '+json.dumps(SAME)+',\n "materials": [\n'+',\n'.join('  '+json.dumps(r) for r in rows())+'\n ]\n}\n'
    (ROOT/'assets'/'materials.json').write_text(txt); print(len(rows()),'materials')
