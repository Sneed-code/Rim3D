"""gate_mat.py: for gate.py, enrich.py and uvfix.py; the check itself is sheet_check.py (shared set of both games). Results per sheet are kept in log/gm/."""
from sheet_check import TILE as _T,bands,seen,limits,CAT
import os,re,json
R=os.environ.get('OUT') or (os.path.dirname(os.path.dirname(os.path.abspath(__file__))) if os.path.exists(os.path.dirname(os.path.abspath(__file__))+'/kd.py') else '/tmp'); SMOOTH=[k for k in CAT if limits(k)[0]<.04]
_k=os.path.dirname(os.path.abspath(__file__))+'/kd.py'; TILE={**(eval(re.search(r'TILE=(\{.*?\})',open(_k).read()).group(1)) if os.path.exists(_k) and re.search(r'TILE=(\{.*?\})',open(_k).read()) else {}),**_T}
def one(f):
    f=os.path.abspath(f) if os.path.exists(f) else f; s=os.stat(f); c=f'{R}/log/gm/{os.path.basename(f)}.json'; key=[s.st_mtime,s.st_size]
    try:
        d=json.load(open(c))
        if d['key']==key: return d['k'],d['o']
    except (OSError,ValueError): pass
    k,o=bands(f); os.makedirs(os.path.dirname(c),exist_ok=True); t=f'{c}.{os.getpid()}'; json.dump(dict(key=key,k=k,o=[[float(v) for v in x] for x in o]),open(t,'w')); os.replace(t,c); return k,o
