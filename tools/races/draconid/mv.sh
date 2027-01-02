cd /home/user/drac; . ./env.sh; rm -f w/mv_*; for s in m f; do timeout 110 python3 moves.py $s "$@" 2>&1 | grep -A3 Error & done; wait; python3 -c "
from PIL import Image
b=[Image.open(f'w/mv_{s}.jpg') for s in 'mf']; o=Image.new('RGB',(b[0].width,1000)); o.paste(b[0],(0,0)); o.paste(b[1],(0,500)); o.save('w/mv.jpg')"
