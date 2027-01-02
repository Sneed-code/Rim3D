cd /home/user/drac; . ./env.sh
for s in ${2:-m f}; do python3 rig.py $s out > w/g$s 2>&1; grep "Error" w/g$s; done
for s in ${3:-Man Woman}; do timeout 150 python3 seeglb.py out/Draconid_$s.glb w/glb_$s.jpg $1 pit mood full25 > w/sg$s 2>&1; grep -i "uncov\|NOT\|error" w/sg$s; grep "spot\|front" w/sg$s | sort -u | awk 'NR%40==1' | head -8; done
python3 -c "
from PIL import Image,sys
" 2>/dev/null; python3 -c "
from PIL import Image; import os
a=[Image.open(f'w/glb_{s}_$1.jpg') for s in ('Man','Woman') if os.path.exists(f'w/glb_{s}_$1.jpg')]
o=Image.new('RGB',(sum(i.width for i in a) or 9,a[0].height if a else 9)); x=0
for i in a: o.paste(i,(x,0)); x+=i.width
o.save('w/hem.jpg')"
