"""fetch.py [-1] id ...: 2K (or 1K) CC0 scans into /home/user/astra/texlib/<id>/ (tile scans for forge.pottery: <id>_8k) : _Color _NormalGL _Roughness (_Displacement _Metalness _AO)"""
import sys,os,io,json,re,zipfile,urllib.request
from concurrent.futures import ThreadPoolExecutor as T
import os; L=os.environ.get('SCANS','/home/user/astra/texlib')+'/'
def op(u): return urllib.request.urlopen(urllib.request.Request(u,headers={'User-Agent':'game-textures'}),timeout=240).read()
def get(i):
    d=L+i
    if os.path.isdir(d) and len(os.listdir(d))>2: return i,'have'
    try:
        os.makedirs(d,exist_ok=True)
        if i[0].isupper():
            z=zipfile.ZipFile(io.BytesIO(op(f'https://ambientcg.com/get?file={i}_2K-JPG.zip')))
            for m in z.namelist():
                b=os.path.basename(m)
                if re.search(r'_(Color|NormalGL|Roughness|Displacement|Metalness|AmbientOcclusion|Opacity)\.jpg$',b): open(f'{d}/{b}','wb').write(z.read(m))
        else:
            q='8k' if i.endswith('_8k') else '2k'; i=i.removesuffix('_8k'); f=json.loads(op(f'https://api.polyhaven.com/files/{i}'))
            for k,n in(('Diffuse','Diffuse'),('nor_gl','nor_gl'),('Rough','Rough'),('Displacement','Displacement' if q=='8k' else 'disp'),('AO','AO')):
                if k in f: open(f'{d}/{i}_{n}.jpg','wb').write(op(f[k][q]['jpg']['url']))
        return i,'ok %d'%len(os.listdir(d))
    except Exception as e: return i,'ERR '+repr(e)[:150]
if __name__=='__main__':
    for r in T(8).map(get,sys.argv[1:]): print(*r)
