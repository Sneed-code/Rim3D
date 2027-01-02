cd /home/user/drac; bash all.sh; python3 -c "
from PIL import Image
a=[Image.open(f'w/beside_{s}.jpg') for s in 'mf']; o=Image.new('RGB',(a[0].width+a[1].width,max(i.height for i in a)));o.paste(a[0],(0,0));o.paste(a[1],(a[0].width,0));o.save('w/bs.jpg')"
