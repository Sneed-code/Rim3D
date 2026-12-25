import json
rules={'version':1,'districts':{},'hours':[19,13,10,9,8,12,19,9,4,3,2,2,2,2,3,4,8,28,67,95,100,88,57,31],'eraGain':dict(Fray=81,Lattice=65,Reach=100,Concord=122),'light':{},'crowns':['Lantern','Needle','Sail','Fork','Halo','Steps','Helix']}
def add(key,fill,era,lit,dirt,tints,props,choices):
 rules['districts'][key]=dict(fill=fill,era=era,lit=lit,dirt=dirt,tints=tints.split(),props=props.split(),mix=[(k,int(w),int(lo),int(hi)) for k,w,lo,hi in (v.split('/') for v in choices.split())])
add('PA',65,'Concord',57,9,'fff6da ebe6d7 fbeabb','CT_P_Banner CT_P_Statue TC_Hedge','Villa/3/2/3 Garrison/1/3/4 Park/4/0/0')
add('CC',86,'Reach',54,43,'a8b4b2 b9b39f 839494 beb8ac eadabd','UR_Pit UR_Trunk UR_Palm UR_Pillar','HighRise/6/12/53 Office/4/12/47 ShopRow/2/3/4 Yard/1/0/0 Arcology/2/21/40')
add('HA',91,'Fray',55,75,'bd997c 789590 d6bf93 b7a995 8a9b80','SR_CableRun UR_Laundry UR_AC CT_P_BladeSign','Tenement/6/5/14 ShopRow/3/3/4 CornerShop/2/3/5 Warehouse/1/2/3 HighRise/1/12/16')
add('NA',60,'Reach',33,56,'7c9998 bb7a54 859dad','TC_Crane TC_Box','ContainerYard/4/1/1 Warehouse/4/1/3 ColdStore/2/1/2 Factory/1/2/3')
add('HG',33,'Reach',48,18,'f1e3c4 aeb7ae c7af8b','TC_Hedge UR_Palm','Villa/6/2/4 Apartments/2/3/4 HighRise/1/10/30')
add('ST',76,'Fray',64,62,'baba98 94a08d cbb194 91a197','TC_Solar UR_Laundry','Megablock/3/15/40 VertFarm/1/18/38 Tenement/3/12/24 ShopRow/2/3/4 School/1/3/4')
add('FU',62,'Reach',28,81,'929790 b88364 898b86','TC_Rack TC_Stack','Factory/4/2/4 Warehouse/3/1/3 Refinery/2/2/4 PowerPlant/1/3/4 Substation/1/2/2')
add('DC',55,'Fray',30,92,'966b56 7c857b 8c9a9e','TC_Skiff CT_P_Standpipe','Stilt/6/1/1 Shack/4/1/1 Resort/1/10/25')
add('GB',54,'Fray',18,67,'97835d 93a974','UR_Pots','Plantation/4/1/1 Paddy/2/1/1 Hamlet/2/1/2 Camp/1/1/1')
for k,d,z,t,l in [('Boulevard',24,8,3700,8200),('Street',20,5,3200,3900),('Lane',16,4,2750,1750),('Boardwalk',28,3,2250,800),('Expressway',32,6,3900,12000),('Ramp',32,5,3600,6400),('Maglev',24,2,6700,2300),('Bank',32,3,2750,1200),('Barrier',48,4,4000,3000),('Wall',64,4,3600,3300),('Cable',80,0,1850,420)]:
 rules['light'][k]=dict(spacing=d,height=z,kelvin=t,lumens=l)
json.dump(rules,open('data/cities/rules.json','w'),indent=2)
layout=json.load(open('data/cities/thalassa.json'))
rules['types']={t:10 for t in [p['type'] for p in layout['plots'].values() if 'type' in p]+[v[0] for d in rules['districts'].values() for v in d['mix']]+['Plaza','Park','Yard']}
rules['types'].update(SuperTower=90,NightMarket=46,Commons=70,Palace=250,Sunhouse=200)
rules['sections']={key:dict(paving='TC_Plank' if key=='Boardwalk' else 'UR_Paver',asphalt='UR_Lane',edge='UR_Kerb',drain='UR_Channel',inlet='UR_Inlet',road=width,lamp='UR_Lamp',decalSpacing=17) for key,width in [('Boulevard',7),('Street',7),('Lane',4),('Boardwalk',0)]}
json.dump(rules,open('data/cities/rules.json','w'),indent=2)
exec(open('tools/catalog.py').read())
