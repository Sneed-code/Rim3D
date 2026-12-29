import sys; from PIL import Image
o=Image.new('RGB',(2000,667*len(sys.argv[1:])))
for i,n in enumerate(sys.argv[1:]): o.paste(Image.open(f'/tmp/z_{n}.png').convert('RGB'),(0,667*i))
o.save('/tmp/a.png')
