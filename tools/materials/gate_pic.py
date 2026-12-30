"""gate_pic.py: every material once, as a bevelled slab with a step and a groove, seen from 0.5 m and 2 m with the surface rule. Then surf_check's plain-patch measure on each tile. Writes work_gate/<dist>_<material>.jpg and one sheet; exit 1 when a slab is over 5 % plain."""
import sys,os,glob,subprocess
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
os.makedirs('work_gate',exist_ok=True); M=sys.argv[1:] or [os.path.basename(f)[5:-14] for f in sorted(glob.glob('textures/T_KD_*_BaseColor.jpg'))]
import bpy,kd,math
for m in M+([] if sys.argv[1:] else ['GlassClear']):
    kd.reset(3); B=[kd.box((1.5,.12,1.1),(0,0,.55),m,.008,grain='z'),kd.box((1.5,.05,.22),(0,-.08,.30),m,.006,grain='x'),kd.box((.10,.06,1.1),(.42,-.085,.55),m,.006,grain='z')]; kd.join(B,'slab'); kd.stage((58,0,-38),3.6,ground=False,sky=1.2)
    for d,t in((.5,'05'),(2.,'2'))[:1 if os.environ.get('NEAR') else 2]: kd.shot(f'work_gate/{t}_{m}.jpg',(.10,-d-.1,.62),(.10,0,.55),(300,300),48 if d<1 else 32,16,3,.1)
