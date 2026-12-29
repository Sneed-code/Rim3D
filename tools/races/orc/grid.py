from PIL import Image,ImageDraw,ImageFont,ImageEnhance
M='/mnt/user-data/uploads/d0840c54-image.png'; W='/mnt/user-data/uploads/4343316e-image.png'
SRC=dict(m0=(M,(165,110,415,395),(70,535,400,800)),m1=(M,(500,100,870,410),(485,530,850,810)),m2=(M,(935,110,1270,400),(935,535,1220,800)),m3=(M,(1340,100,1712,400),(1330,530,1700,810)),
 f0=(W,(75,120,435,330),(95,470,360,715)),f1=(W,(470,120,812,335),(485,470,745,715)),f2=(W,(840,120,1175,335),(835,470,1100,715)),f3=(W,(1190,120,1535,335),(1200,470,1475,715)),f4=(W,(1555,120,1915,335),(1600,470,1865,715)))
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',11)
def panel(im,b,k,step=10):
    c=im.crop(b).resize((int((b[2]-b[0])*k),int((b[3]-b[1])*k)),Image.LANCZOS); d=ImageDraw.Draw(c,'RGBA')
    for x in range(-(-b[0]//step)*step,b[2],step): X=(x-b[0])*k; d.line([(X,0),(X,c.height)],fill=(255,0,0,150 if x%50==0 else 60)); x%20==0 and d.text((X+1,1),str(x),fill=(0,0,200),font=f)
    for y in range(-(-b[1]//step)*step,b[3],step): Y=(y-b[1])*k; d.line([(0,Y),(c.width,Y)],fill=(255,0,0,150 if y%50==0 else 60)); y%20==0 and d.text((1,Y),str(y),fill=(0,0,200),font=f)
    return c
if __name__=='__main__':
    for n,(s,a,b) in SRC.items():
        im=Image.open(s).convert('RGB'); k=1150/(b[3]-b[1]); panel(im,a,min(5.4,1900/(a[2]-a[0]))).save(f'heads/{n}_f.png'); panel(im,b,min(5.4,1900/(b[2]-b[0]))).save(f'heads/{n}_s.png')
