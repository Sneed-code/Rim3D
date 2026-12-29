cd /home/user/orc; export SEX=f; L="$@"; set -- $L
while [ $# -gt 0 ]; do (for n in $1 $2; do python3 show4.py $n >/tmp/v_$n.log 2>&1 & done; wait); shift; shift; done
python3 - $L <<'P'
import sys; from PIL import Image
n=sys.argv[1:]; o=Image.new('RGB',(2000,410*len(n)))
for i,a in enumerate(n): o.paste(Image.open(f't_{a}.png').convert('RGB').resize((2000,412)),(0,410*i))
o.save('/tmp/a.png')
P
