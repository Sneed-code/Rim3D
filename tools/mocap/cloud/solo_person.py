"""Cuts the red dummy out of a two-person video onto a plain floor, so the tracker follows that person alone
(with both in view it can lose the arms or follow the other one).
Usage: solo_person.py <in.mp4> <out.mp4> [seconds]"""
import subprocess, sys
import cv2, numpy as np
n, o = sys.argv[1:3]; secs = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
c=cv2.VideoCapture(n); fps=c.get(5)
p=subprocess.Popen(f'ffmpeg -v error -y -f rawvideo -pix_fmt bgr24 -s 1280x720 -r {fps} -i - -c:v libx264 -crf 12 -pix_fmt yuv420p {o}'.split(),stdin=subprocess.PIPE)
bg=np.full((720,1280,3),225,np.float32); bg[440:]=205; bg=cv2.GaussianBlur(bg,(0,0),25)
i=0
while i<fps*secs:
    ok,f=c.read()
    if not ok:break
    h=cv2.cvtColor(f,cv2.COLOR_BGR2HSV)
    r=cv2.inRange(h,(0,90,30),(12,255,255))|cv2.inRange(h,(166,90,30),(180,255,255))
    k=np.ones((3,3),np.uint8); r=cv2.morphologyEx(cv2.morphologyEx(r,cv2.MORPH_OPEN,k),cv2.MORPH_CLOSE,np.ones((7,7),np.uint8))
    nl,lab,st,_=cv2.connectedComponentsWithStats(r)
    for j in range(1,nl):
        if st[j,4]<150: r[lab==j]=0
    a=cv2.GaussianBlur((r>0).astype(np.float32),(0,0),.8)[...,None]
    v=(h[...,2].astype(np.float32)*.72+10)[...,None].repeat(3,2)
    f=np.clip(v*a+bg*(1-a),0,255).astype(np.uint8); p.stdin.write(f.tobytes())
    i+=1
p.stdin.close();p.wait()
