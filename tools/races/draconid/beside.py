
import sys,pickle,numpy as np,rend; from PIL import Image,ImageDraw,ImageFont
sex=sys.argv[1]; F=pickle.load(open(f'w/F_{sex}.pkl','rb')); z=F['z0']; S=255. if sex=='m' else 289.; k=2; o=[]
B=dict(m=((100,0,480,522),(540,0,990,522),(1010,0,1390,522)),f=((100,522,480,1024),(540,522,990,1024),(1010,522,1390,1024)))[sex]; cx=dict(m=(288.5,None,1198),f=(293.5,None,1201))[sex]; fl=513 if sex=='m' else 1012
R=Image.open('/mnt/user-data/uploads/8b45dbbc-image.png').convert('RGBA'); q=F['P']; heel=q[(q[:,2]<z+.05)&(q[:,1]<.35),1].max(); top=[];bot=[]
for (a,b,c,d),c0,y in zip(B,cx,(0,90,180)):
    w,h=c-a,d-b; m=(a+c)/2; x=(m-c0)/S if c0 else 0; at=[x if y==0 else 0,(m-668)/S+heel if y==90 else 0,z+(fl-(b+d)/2)/S]
    if y==180: at[0]=-x
    top.append(np.asarray(R.crop((a,b,c,d)).resize((w*k,h*k),3))); bot.append(rend.render(F['P'],F['T'],F['col'],F['rough'],at,y,2,w/S,(w*k,h*k),ao=10,sun=4,ground=z))
g=np.hstack(top).astype(float); al=np.clip((g[...,3:]-200)/50,0,1); ref=(g[...,:3]*al+190*(1-al)).astype('u1'); im=Image.fromarray(np.vstack([ref,np.hstack(bot)])); D=ImageDraw.Draw(im); f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',34); D.text((16,12),'Reference sheet',(40,40,40),f); D.text((16,ref.shape[0]+12),'Ours so far (ROUGH)',(40,40,40),f); im.save(f'w/beside_{sex}.jpg',quality=90); print(im.size)
