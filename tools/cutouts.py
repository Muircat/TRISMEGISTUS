import cv2,numpy as np
S='/home/claude/az/ph/src/';O='/home/claude/az/cut/';import os;os.makedirs(O,exist_ok=True)
def save(n,im,a):
    a=np.clip(a,0,255).astype('u1');ys,xs=np.where(a>8);im=im[ys.min():ys.max()+1,xs.min():xs.max()+1];a=a[ys.min():ys.max()+1,xs.min():xs.max()+1];cv2.imwrite(O+n+'.png',np.dstack([im,a]));print(n,im.shape)
def big(m):
    n,l,s,_=cv2.connectedComponentsWithStats(m.astype('u1'));k=1+s[1:,4].argmax();return (l==k)
def fill(m):
    c,_=cv2.findContours(m.astype('u1'),cv2.RETR_EXTERNAL,cv2.CHAIN_APPROX_NONE);o=np.zeros(m.shape,'u1');cv2.drawContours(o,c,-1,1,-1);return o
def soft(m,r=2):return cv2.GaussianBlur(cv2.erode(m.astype('u1'),np.ones((3,3)))*255.,(0,0),r/1.6)
def grab(n,file,rect=None,fg=(),bg=(),it=6,poly=None):
    im=cv2.imread(S+file);h,w=im.shape[:2];m=np.full((h,w),cv2.GC_BGD if rect or poly is not None else cv2.GC_PR_BGD,'u1')
    if rect:x,y,a,b=rect;m[y:b,x:a]=cv2.GC_PR_FGD
    if poly is not None:cv2.fillPoly(m,[np.array(poly)],cv2.GC_PR_FGD)
    for x,y,r in fg:cv2.circle(m,(x,y),r,cv2.GC_FGD,-1)
    for x,y,r in bg:cv2.circle(m,(x,y),r,cv2.GC_BGD,-1)
    cv2.grabCut(im,m,None,np.zeros((1,65)),np.zeros((1,65)),it,cv2.GC_INIT_WITH_MASK);k=fill(big((m==1)|(m==3)));save(n,im,soft(k))
for n,f,t in(('skullA','skullA.jpg',26),('skullB','skullB.jpg',30)):
    im=cv2.imread(S+f);g=cv2.cvtColor(im,6);k=cv2.morphologyEx((cv2.GaussianBlur(g,(0,0),2)>t).astype('u1'),cv2.MORPH_CLOSE,np.ones((41,41)));save(n,im,soft(fill(big(k))))
im=cv2.imread(S+'skeletons.jpg');g=cv2.cvtColor(im,6).astype(float);a=np.clip((g-22)*6,0,255);b=im.copy();save('skelL',im[:,:470],a[:,:470]);save('skelR',im[:,480:],a[:,480:])
grab('maskL','masks.jpg',poly=[(0,60),(60,20),(200,10),(330,20),(430,120),(480,330),(470,520),(420,700),(330,860),(180,895),(90,800),(20,600),(0,400)],fg=[(200,300,120),(230,600,120),(120,420,60)])
grab('maskR','masks.jpg',poly=[(690,80),(820,20),(1000,40),(1150,120),(1199,300),(1199,560),(1160,735),(1060,700),(900,560),(760,400),(690,220)],fg=[(980,330,90),(1080,560,70),(860,160,50)])
grab('devil','devil.jpg',poly=[(420,60),(480,50),(560,130),(680,60),(690,110),(670,200),(670,330),(600,480),(540,490),(470,380),(420,250)],fg=[(560,270,60),(570,380,40)])
grab('tarantula','tarantula.jpg',rect=(190,40,1060,730),fg=[(630,300,60),(620,190,50),(600,400,40)])
grab('tent','tentacles.jpg',rect=(180,60,1090,700),fg=[(430,300,40),(420,430,40),(500,640,40),(900,500,30),(760,590,40),(330,250,30)],bg=[(560,560,60),(900,650,60),(1060,300,40)])
grab('redmask','redmask.jpg',poly=[(480,0),(1199,0),(1199,1799),(720,1799),(560,1600),(420,1250),(270,900),(380,420)],fg=[(850,500,250),(1000,1100,150),(700,1550,60)])
grab('beefcut','slab.jpg',rect=(40,50,1160,790),fg=[(600,420,250)])
grab('belly','belly.jpg',poly=[(60,480),(350,60),(560,20),(640,110),(560,330),(330,600),(300,680),(130,640)],fg=[(300,400,60),(420,200,50)])
grab('curl','tentacles.jpg',poly=[(270,250),(420,170),(560,200),(600,330),(540,420),(560,520),(470,600),(330,620),(290,480)],fg=[(430,300,45),(400,480,40),(340,560,25)])
