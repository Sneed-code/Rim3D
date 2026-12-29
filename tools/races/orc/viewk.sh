# lay finished heads under one another: viewk.sh f0 f1
cd /home/user/orc; python3 - "$@" <<'P'
import sys; from PIL import Image
n=sys.argv[1:]; o=Image.new('RGB',(2000,410*len(n)))
for i,a in enumerate(n): o.paste(Image.open(f't_{a}.png').convert('RGB').resize((2000,412)),(0,410*i))
o.save('/tmp/a.png')
P
