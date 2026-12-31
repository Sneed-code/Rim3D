"""What the film needs that is not in Git, into LOOSE_WORK: scanned models and surfaces from Poly Haven (CC0)."""
import json,os,sys,urllib.request,concurrent.futures as cf
D=os.environ.get('LOOSE_WORK','/tmp/w/film')+'/a/'
H={'User-Agent':'asset-fetch/1.0'}
def j(u): return json.load(urllib.request.urlopen(urllib.request.Request(u,headers=H),timeout=60))
def g(u,p):
    os.makedirs(os.path.dirname(p),exist_ok=True)
    if not os.path.exists(p): open(p,'wb').write(urllib.request.urlopen(urllib.request.Request(u,headers=H),timeout=120).read())
jobs=[]
for m,r in(('bolt_action_rifle_7_62','2k'),('wooden_crate_02','2k'),('old_tyre','1k'),('rusted_wheel_rim_01','1k'),('concrete_road_barrier','1k')):
    f=j('https://api.polyhaven.com/files/'+m)['gltf'][r]['gltf']; jobs.append((f['url'],f'{D}{m}/{m}.gltf'))
    for k,v in f['include'].items(): jobs.append((v['url'],f'{D}{m}/{k}'))
def tex(t,r='2k'):
    f=j('https://api.polyhaven.com/files/'+t)
    for a,b in(('Diffuse','diff'),('nor_gl','nor'),('Rough','rough')):
        if a in f: jobs.append((f[a][r]['jpg']['url'],f'{D}tex/{t}_{b}.jpg'))
        else: print('no',a,t)
for t in('dirty_concrete','concrete_wall_008','green_metal_rust','asphalt_02'): 
    try: tex(t)
    except Exception as e: print(t,e)
f=j('https://api.polyhaven.com/files/kloofendal_48d_partly_cloudy_puresky'); jobs.append((f['hdri']['1k']['hdr']['url'],D+'sky.hdr'))
with cf.ThreadPoolExecutor(8) as p: list(p.map(lambda x:g(*x),jobs))
print(len(jobs))
