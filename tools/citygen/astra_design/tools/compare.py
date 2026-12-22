from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
import sys
pas=sys.argv[1]
def sheet(rows,path,width,labels=None):
 h=round(width*9/16);gap=6
 canvas=Image.new('RGB',((width+gap)*len(rows[0])-gap,(h+gap)*len(rows)-gap),'#13191e')
 for j,row in enumerate(rows):
  for i,p in enumerate(row):
   f=Image.open(p).convert('RGB').resize((width,h),Image.Resampling.LANCZOS)
   if labels:
    d=ImageDraw.Draw(f);label=labels[j][i];font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',18)
    d.rectangle([0,0,28+font.getlength(label),42],fill='#101a22');d.text((14,10),label,fill='#ffedd1',font=font)
   canvas.paste(f,(i*(width+gap),j*(h+gap)))
 canvas.save(path,quality=95,subsampling=0)
ref=['reference/concepts/'+n+'.png' for n in ['A1_aerial','A2_core_street_full','A3_night_market_full']]
if pas in ['tiles','final']:
 if pas=='final':
  renders=['previews/'+n+'.png' for n in ['city','B3_street','market']]
  sheet([[ref[i],renders[i]] for i in (0,2)],'previews/concept_vs_render.jpg',1104)
 sheet([['previews/'+n+'_'+l+'.png' for n in ['B3','C3','C4']] for l in ['day','night']],'previews/tiles_side_by_side.jpg',864,[['B3   /   Palatine Gate','C3   /   Concord Core','C4   /   Harbourside'],['B3   /   Night','C3   /   Night','C4   /   Night']])
else:
 rows=[]
 for f,n in zip(ref,['city','core','market']):
  path=Path('build/'+pas+'/'+n+'.png')
  if path.exists():rows.append([f,path])
 sheet(rows,'compare_'+pas+'.png',800)
