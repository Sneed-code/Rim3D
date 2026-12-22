"""Compact view layer from the runtime recipes. Preserve full records for interaction via CLI."""
import glob,json,subprocess,collections
from pathlib import Path
catalog=json.load(open('data/cities/modules.json'))
observed=collections.Counter()
for f in sorted(glob.glob('tiles/??.json')):
 tile=json.load(open(f));extra={}
 for group in ('streets','routes'):
  for run in tile[group].values():
   observed.update(r[0] for r in run['fixtures'])
 for uid,p in tile['plots'].items():
  if p['type'] not in ['SuperTower','Palace','Chapel','Megablock','Arcology','VertFarm','Checkpoint','NightMarket','Commons','Hospital','Relay','Garrison','TitheCourt','FishMarket','Bazaar'] and p['roof']!='CT_P_WaterTower':continue
  rows=json.loads(subprocess.check_output(['build/city','pieces',uid[:2],p['block']]))[uid]
  out=[]
  for i,r in enumerate(rows):
   assert -1<=r[6]<i and 0<=r[5]<=r[7]
   n=r[0]
   if n in catalog:observed[n]+=1
   if n in catalog or (p['type']=='NightMarket' and (n=='UR_Counter' or n.startswith('SR_'))):
    if n=='CT_F_Mosaic' and r[2]>6:continue
    if n.startswith('CT_W') and r[2]>1:continue
    if r[5]:out.append([*r[:5],*r[9:]])
  extra[uid]=out
 target=Path(f.replace('.json','.layers.json'))
 encoded=json.dumps(extra,separators=(',',':'))
 if not target.exists() or target.read_text()!=encoded:
  target.write_text(encoded)
print('Resolved',len(set(catalog)&observed.keys()),'of',len(catalog))
for n in sorted(catalog):print(n,observed[n])
assert all(observed[n] for n in catalog)
