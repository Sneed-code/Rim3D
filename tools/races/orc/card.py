import sys
from PIL import Image,ImageDraw,ImageFont
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',26)
def label(im,t,y=0):
    d=ImageDraw.Draw(im); w=d.textlength(t,font=F); d.rectangle([8,y+8,24+w,y+46],fill=(25,25,25)); d.text((16,y+12),t,fill=(255,255,255),font=F); return im
def pad(im,t):
    o=Image.new('RGB',(im.width,im.height+50),(255,255,255)); o.paste(im,(0,50)); return label(o,t)
def main(out,ours='Ours, rough'):
    s=Image.open('s2.png'); h=Image.open('h2.png'); W=s.width; ws=[]
    a,b,c=(int((r[2]-r[0])*1000/(r[3]-r[1])) for r in((120,0,760,1254),(60,0,330,1024),(330,0,830,1024))); x=0; T=[]
    for w in(a,a,b,b,c,c): T.append(s.crop((x,0,x+w,1000))); x+=w
    hd=[h.crop(q) for q in((0,0,920,1080),(0,1080,920,2160),(920,0,1870,1080),(920,1080,1870,2160))]; hd=[t.resize((int(t.width*680/1080),680)) for t in hd]
    names=['Your picture',ours]*2; top=[pad(t,n) for t,n in zip(T[:4],names)]; bot=[label(t,n) for t,n in zip(hd,names)]
    w1=sum(t.width for t in top); w2=sum(t.width for t in bot); w=max(w1,w2); o=Image.new('RGB',(w,1050+20+680),(255,255,255)); x=(w-w1)//2
    for t in top: o.paste(t,(x,0)); x+=t.width
    x=(w-w2)//2
    for t in bot: o.paste(t,(x,1070)); x+=t.width
    o.save(out,quality=88)
if __name__=='__main__': main(*sys.argv[1:])
