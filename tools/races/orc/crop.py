from PIL import Image
A=Image.open('/mnt/user-data/uploads/2a7d3214-image.png'); print(A.mode,A.size)
B=Image.open('/mnt/user-data/uploads/580b04f9-image.png').convert('RGB'); print(B.size)
if A.mode=='RGBA':
    w=Image.new('RGBA',A.size,(255,255,255,255)); a=A.split()[3].point(lambda v:255 if v>200 else 0); w.paste(A,(0,0),a); A=w
A=A.convert('RGB'); A.save('refF.png'); B.save('refS.png')
f=A.crop((320,0,550,270)).resize((920,1080),3); s=B.crop((90,0,310,250)).resize((950,1080),3)
W=Image.new('RGB',(1880,1080)); W.paste(f,(0,0)); W.paste(s,(925,0)); W.save('face_ref.png')
f=A.crop((930,80,1160,320)).resize((1035,1080),3); s=B.crop((890,90,1080,290)).resize((1026,1080),3)
W=Image.new('RGB',(2070,1080)); W.paste(f,(0,0)); W.paste(s,(1040,0)); W.save('face_refw.png')
