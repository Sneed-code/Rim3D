from sculpt import *
import sys,pickle
s=sys.argv[1]; G=sculpt(design(s),s); compare(G,s,f'scu_{s}.jpg'); G={k:v for k,v in G.items() if k not in('E','style','D')}; pickle.dump(G,open(f'/home/user/drac/w/G_{s}.pkl','wb'))
