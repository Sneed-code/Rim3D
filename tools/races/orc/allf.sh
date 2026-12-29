cd /home/user/orc; (for n in f0 f1 f2;do SEX=f python3 fitface.py $n& done; wait); (for n in f3 f4;do SEX=f python3 fitface.py $n& done; wait)
python3 -c "
from PIL import Image
o=Image.new('RGB',(2000,412*5))
for i in range(5): o.paste(Image.open(f'c_f{i}.png').convert('RGB').resize((2000,412)),(0,412*i))
o.save('/tmp/all.png')"
