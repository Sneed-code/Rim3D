"""Run the actual CLI with disposable copies. Draw the edit and freeze proof from exported records."""
import json,subprocess,os,shutil,math,sys
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path('build/proof');root.mkdir(parents=True,exist_ok=True)
(root/'tiles').mkdir(exist_ok=True)
shutil.copytree('data',root/'data',dirs_exist_ok=True)
def run(*args,seed=6650):
 return subprocess.check_output([Path('build/city').resolve(),*args],cwd=root,env={**os.environ,'CITY_SEED':str(seed)},text=True)
def load(n):return json.load(open(root/'tiles'/f'{n}.json'))
def save(n,t):json.dump(t,open(root/(n+'.json'),'w'))
def edit(op):
 save('edit',op);run('apply','edit.json')
id='B3.CC.b22-27.p1'
run('tile','B3');a=load('B3');save('before',a)
edit({'op':'set','id':id,'storeys':57,'type':'HighRise','tint':'edbb74'})
run('tile','B3');b=load('B3');save('after',b)
changes=run('diff','before.json','after.json').strip()
assert changes=='plots '+id,changes
run('lock','HA');run('tile','C4');c=load('C4')
rule=json.load(open(root/'data/cities/rules.json'));rule['version']=2;rule['districts']['HA']['fill']=0
json.dump(rule,open(root/'data/cities/rules.json','w'))
run('tile','C4',seed=9001);d=load('C4')
def district(tile,k):return {n:p for n,p in tile[k].items() if p['district']=='HA'}
for k in ('streets','plots'):assert district(c,k)==district(d,k)
assert c['plots']!=d['plots']
save('lockedA',c);save('lockedB',d)
run('unlock','HA');run('tile','C4',seed=9001);assert district(load('C4'),'plots')!=district(c,'plots')
print(changes,len(district(c,'plots')),len(district(c,'streets')))
W,H=1920,1390;image=Image.new('RGB',(W,H),'#0e1c26');pen=ImageDraw.Draw(image)
def caption(x,y,text,size=22,colour='#eef3ee'):
 font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',size);pen.text((x,y),text,fill=colour,font=font)
def panel(tile,left,top,wide,title):
 cap=Image.new('RGB',(1840,1000),'#172936');draw=ImageDraw.Draw(cap)
 X,Y,scale=(2500,3500,1.56) if wide else (1418.501,2072.738,3.78)
 def pt(x,y,z=0):
  u,v=x-X,y-Y;return 920+scale*(u*.8-v*.6),(620 if wide else 744)-scale*(.52*(u*.6+v*.8)+.865*z)
 for rd in tile['streets'].values():
  draw.line([pt(x,y) for x,y in rd['points']],fill='#3b4c54',width=int(rd['width']*scale))
 for p in tile['routes'].values():
  draw.line([pt(x,y,p['z']) for x,y in p['points']],fill='#705344',width=int(p['width']*scale))
 for n,p in sorted(tile['plots'].items(),key=lambda e:-(e[1]['x']*.6+e[1]['y']*.8)):
  x,y,z=p['x'],p['y'],p['storeys']*3
  a=math.radians(p['yaw']);co,si=math.cos(a),math.sin(a)
  def ring(h):return [pt(x+u*co-v*si,y+u*si+v*co,h) for u,v in [(-p['w']/2,-p['d']/2),(p['w']/2,-p['d']/2),(p['w']/2,p['d']/2),(-p['w']/2,p['d']/2)]]
  base=ring(0);roof=ring(z)
  tint=[int(p['tint'][j:j+2],16) for j in (0,2,4)]
  if n==id:tint=[255,175,69]
  if wide and p['district']=='HA':tint=[56+z,154+z,161+z]
  def ink(f):return tuple(min(255,int(k*f)) for k in tint)
  for j in range(4):
   k=(j+1)%4
   if (base[k][0]-base[j][0])>0:draw.polygon([base[j],base[k],roof[k],roof[j]],ink(.47+j*.1),'#17252a')
  draw.polygon(roof,ink(1) if z else '#305649',outline='#142630')
  if n==id:draw.line(roof+roof[:1],fill='#ffe7a1',width=5)
 image.paste(cap.resize((920,500),Image.Resampling.LANCZOS),(left,top+51))
 caption(left+2,top+7,title,24,'#f5c184' if not wide else '#8ce1df')
caption(36,24,'THALASSA    /    Change record',39)
caption(36,90,id+'   ·   1 plot changed. All other B3 records match.',23)
panel(a,32,138,False,'01     Original   /   Arcology   ·   32 floors')
panel(b,968,138,False,'02     Edited   /   High-rise   ·   57 floors')
caption(36,735,f"Harbourside in C4   ·   {len(district(c,'plots'))} plots and {len(district(c,'streets'))} streets match exactly. Adjacent districts rerolled.",23)
panel(c,32,780,True,'03     District locked   /   Seed 6650   ·   Rules 1')
panel(d,968,780,True,'04     Same lock   /   Seed 9001   ·   Rules 2, fill set to zero')
image.save('previews/edit_proof.jpg',quality=96,subsampling=0)
