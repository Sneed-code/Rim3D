"""Do rule-made clothes keep off an impid's skin? The orcs' own check (orc/cloth.py) on this race's shapes, usual build and kinds of body.
    SEX=m python3 cloth.py [garment ...]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ORC = os.path.join(HERE, '..', 'orc'); sys.path.insert(0, ORC)
os.makedirs('/home/user/tf/seat', exist_ok=True); os.chdir('/home/user/tf/seat')
import kinds as K
K.USUAL.update(m=dict(weight=0., muscle=.5, frame=0.), f=dict(weight=0., muscle=.2, frame=0.))
k = lambda w, m, f, h=1.: dict(weight=w, muscle=m, frame=f, height=h)
K.KINDS = dict(lean=k(-.4, -.25, -.3), stocky=k(.35, .1, .25), strong=k(.15, .45, .5)); K.KINDSF = dict(lean=k(-.4, -.2, -.3), full=k(.35, .05, .1), strong=k(.05, .35, .3))      # RaceFaces.json
exec(compile(open(os.path.join(ORC, 'cloth.py')).read().replace('_orc_', '_imp_').replace("['orc']", "['imp']"), 'cloth.py', 'exec'))
