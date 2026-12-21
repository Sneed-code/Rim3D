from pathlib import Path
import json
def read(p):return json.loads(Path(p).read_text())
def write(p,j):Path(p).write_text(json.dumps(j,indent=2)+'\n')
base='data/cities/'
r=read(base+'rules.json')
r.update(version=2,recipe=2,commons=read('../TC_5/square.json')['instances'],
         install={'roadBearing':1.85,'platformOffset':4.854,'trackDrop':.78,'trainGap':.03,'canopySeat':.96,'gangwayPitch':10.117256})
kits={}
for f in sorted(Path('..').glob('*_*/pieces.json')):
 for m in read(f):
  file=f.parent/'pieces'/(m['name']+'.glb')
  assert file.exists()
  kits[m['name']]=dict(source=str(file),manifest=str(f),**{k:m[k] for k in ('bounds','size','tris','parts','sockets','layout') if k in m})
assert len(kits)==80
r['catalog']='data/cities/modules.json'
write(r['catalog'],kits)
write(base+'rules.json',r)
# Migrate the example snapshot in place without rerolling a single locked site.
e=read(base+'thalassa_edits.json')
for tile in e['locks']['PA'].values():
 for p in tile['plots'].values():
  if p.get('recipe')==1:
   assert not e['damage']
   p['recipe']=2
   if p['type'] in ['Palace','Chapel']:p['assemblies']=['TC_Drum','TC_Dome','TC_Finial','TC_Apse','TC_PalaceRoof']+(['TC_Shield'] if p['type']=='Palace' else [])
 for street in tile['streets'].values():
  for row in street['fixtures']:
   if row[0]=='CT_P_Banner' and len(row)==8:row[3]-=2;row.append(0)
write(base+'thalassa_edits.json',e)
