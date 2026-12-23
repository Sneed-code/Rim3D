import sys
from PIL import Image
out,cols,*f=sys.argv[1:]; cols=int(cols)
I=[Image.open(x).convert('RGB') for x in f]; w,h=I[0].size
im=Image.new('RGB',(w*cols,h*((len(I)+cols-1)//cols)))
for i,x in enumerate(I): im.paste(x,((i%cols)*w,(i//cols)*h))
im.save(out,quality=88)
