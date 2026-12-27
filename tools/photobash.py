import cv2,numpy as np
NX,NY=235,205;K=1.5;W,H=int(1180*K),int(740*K);C='/home/claude/az/cut/';S='/home/claude/az/ph/src/';O='/home/claude/az/plug/art/';R=np.random.default_rng(4)
def noise(h,w,s,seed):
    g=np.random.default_rng(seed);o=np.zeros((h,w),'f4');a=1
    for k in range(5):
        q=cv2.resize(g.normal(size=(max(2,int(h/s)),max(2,int(w/s)))).astype('f4'),(w,h),interpolation=cv2.INTER_CUBIC);o+=a*q;a*=.55;s/=2.1
    return o/o.std()
def tex(f,w,h,crop=None):
    im=cv2.imread(S+f);
    if crop:x,y,a,b=crop;im=im[y:b,x:a]
    k=max(w/im.shape[1],h/im.shape[0]);im=cv2.resize(im,None,fx=k,fy=k,interpolation=cv2.INTER_AREA if k<1 else cv2.INTER_CUBIC);y=(im.shape[0]-h)//2;x=(im.shape[1]-w)//2;return im[y:y+h,x:x+w].astype('f4')
def grade(im,con=1.1,sat=1.1,mul=(1,1,1),bright=0):
    g=im.mean(2,keepdims=True);im=g+(im-g)*sat;return np.clip((im-128)*con+128+bright,0,255)*np.array(mul,'f4')
def prop(n,height,flip=False,rot=0,**g):
    im=cv2.imread(C+n+'.png',-1);k=height*K/im.shape[0];im=cv2.resize(im,None,fx=k,fy=k,interpolation=cv2.INTER_AREA if k<1 else cv2.INTER_CUBIC)
    if flip:im=im[:,::-1]
    if rot:
        h,w=im.shape[:2];d=int(np.hypot(h,w));M=cv2.getRotationMatrix2D((w/2,h/2),rot,1);M[:,2]+=((d-w)/2,(d-h)/2);pm=im.astype('f4');pm[...,:3]*=pm[...,3:]/255;pm=cv2.warpAffine(pm,M,(d,d));a=np.maximum(pm[...,3:],1)/255;pm[...,:3]=pm[...,:3]/a;ys,xs=np.where(pm[...,3]>8);im=pm[ys.min():ys.max()+1,xs.min():xs.max()+1]
    im=im.astype('f4');im[...,:3]=grade(im[...,:3],**g) if g else im[...,:3];return im
def put(dst,im,x,y,shadow=(8,10,.6),alpha=1.):
    x,y=int(x*K),int(y*K);h,w=im.shape[:2];dh,dw=dst.shape[:2]
    def lay(col,a,x,y):
        x0,y0,x1,y1=max(0,x),max(0,y),min(dw,x+w),min(dh,y+h)
        if x1<=x0 or y1<=y0:return
        a=a[y0-y:y1-y,x0-x:x1-x,None];c=col[y0-y:y1-y,x0-x:x1-x];t=dst[y0:y1,x0:x1]
        if dst.shape[2]==4:
            A=t[...,3:]/255;n=a+A*(1-a);t[...,:3]=(c*a+t[...,:3]*A*(1-a))/np.maximum(n,1e-4);t[...,3:]=n*255
        else:t[:]=t*(1-a)+c*a
    A=im[...,3]/255*alpha
    if shadow:
        dx,dy,s=shadow;p=np.pad(A,24);b=cv2.GaussianBlur(p,(0,0),7);im2=np.zeros(b.shape+(3,),'f4');h0,w0=h,w;h,w=b.shape;lay(im2,b*s,x-24+int(dx*K),y-24+int(dy*K));h,w=h0,w0
    lay(im[...,:3],A,x,y)
# grey dialog, slightly dirty
face=np.ones((H,W,3),'f4')*np.array((200,208,212),'f4')
dirt=np.clip(noise(H,W,300,1)*.5+noise(H,W,40,2)*.35,-2,3);face-=np.clip(dirt-.6,0,2)[...,None]*np.array((26,24,14),'f4')
yy,xx=np.mgrid[0:H,0:W].astype('f4')/K
def tear(cx,cy,rx,ry,seed,rough=.23,power=2.6):
    d=(np.abs((xx-cx)/rx)**power+np.abs((yy-cy)/ry)**power)**(1/power);return 1-d+rough*.5*noise(H,W,70*K,seed)*.6+.05*noise(H,W,14*K,seed+9)
def rip(img,f,meat):
    """f>0 is the hole; the rim curls like torn vinyl"""
    hole=np.clip(f*K*60,0,1);rim=np.clip((f+.075+.03*noise(H,W,30*K,77))*K*50,0,1)
    n=noise(H,W,8*K,31)
    pale=np.ones((H,W,3),'f4')*np.array((226,232,236),'f4')+n[...,None]*5
    gy,gx=np.gradient(cv2.GaussianBlur(f,(0,0),3));l=np.clip((-gx-gy)*900,-60,60);pale+=l[...,None]
    blood=np.clip(1-np.abs(f+.01)/.05,0,1)*np.clip(.6+.5*noise(H,W,40*K,55),0,1);pale=pale*(1-blood[...,None]*.85)+np.array((14,10,96),'f4')*blood[...,None]*.85
    sh=cv2.GaussianBlur(rim,(0,0),9);sh=cv2.warpAffine(sh,np.float32([[1,0,4*K],[0,1,5*K]]),(W,H));img=img*(1-.5*(sh*(1-rim))[...,None])
    img=img*(1-rim[...,None])+pale*rim[...,None]
    inner=np.clip(cv2.GaussianBlur((1-hole),(0,0),16)*1.7,0,1);inner=cv2.warpAffine(inner,np.float32([[1,0,4*K],[0,1,5*K]]),(W,H),borderMode=cv2.BORDER_REPLICATE);m=meat*(1-.88*inner[...,None])
    return img*(1-hole[...,None])+m*hole[...,None]
def place(t,x,y):
    o=np.zeros((H,W,3),'f4');h,w=t.shape[:2];x,y=int(x*K),int(y*K);o[y:y+h,x:x+w]=t[:H-y,:W-x];return o
def meat(x,y,w,h,f,crop=None,**g):return place(grade(tex(f,int(w*K),int(h*K),crop),**g),x,y)
img=face
# right panel: torn open, devil bursting out
f=tear(1056,648,112,84,11,.2);img=rip(img,f,meat(930,500,250,240,'beef.jpg',(120,330,1100,880),con=1.25,sat=1.15,mul=(.75,.72,.95),bright=-18))
# toolbar right end and left margins
f2=tear(1090,70,120,46,21,.3);img=rip(img,f2,meat(930,0,250,160,'slab.jpg',(200,150,1050,700),con=1.2,sat=1.15,mul=(.8,.78,.95),bright=-14))
d=prop('devil',204,con=1.12,sat=1.08);put(img,d,972,533,(6,8,.75))
# drips from the big tear
def drip(im,x,y,l,w,seed):
    g=np.random.default_rng(seed);m=np.zeros((H,W),'f4');px=x
    for i in range(int(l*K)):
        px+=g.normal()*.12;r=w*(1-.55*i/(l*K))*K*.5;cv2.circle(m,(int(px*K),int(y*K)+i),max(1,int(r)),1,-1)
    cv2.circle(m,(int(px*K),int((y+l)*K)),max(2,int(w*.62*K)),1,-1);m=cv2.GaussianBlur(m,(0,0),1.1);gy,gx=np.gradient(cv2.GaussianBlur(m,(0,0),2.2));hl=np.clip((gx+gy)*5,0,1)
    im[:]=im*(1-m[...,None]*.93)+np.array((10,6,104),'f4')*m[...,None]*.93+hl[...,None]*m[...,None]*np.array((150,150,215),'f4')*.6
for a in((1004,108,18,7,1),(1030,106,34,10,2),(1068,112,13,6,5),(1119,108,24,8,3),(1141,106,40,9,6)):drip(img,*a)
cv2.imwrite(O+'base.jpg',np.clip(img,0,255).astype('u1'),[1,93])
# things that crawl over the controls
ov=np.zeros((H,W,4),'f4')
t=cv2.imread(C+'tent.png',-1)
def seg(x0,y0,x1,y1,name):
    im=cv2.imread(S+'tentacles.jpg');h,w=im.shape[:2];return im[y0:y1,x0:x1],name
sk=prop('skullB',92,rot=-14,con=1.12,sat=.95);put(ov,sk,1100,16,(5,6,.7))
cv2.imwrite(O+'over.png',np.clip(ov,0,255).astype('u1'))
# editor field and note textures
g=grade(tex('slab.jpg',1376,900,(150,180,1080,760)),con=1.15,sat=1.05,mul=(.30,.22,.33));cv2.imwrite(O+'field.jpg',np.clip(cv2.GaussianBlur(g,(0,0),1.2),0,255).astype('u1'),[1,88])
n=cv2.imread(S+'belly.jpg');M=cv2.getRotationMatrix2D((330,420),-44,1.25);n=cv2.warpAffine(n,M,(1200,803));cv2.imwrite('/home/claude/az/rot.png',n)
b=grade(tex('beef.jpg',900,300,(330,330,860,560)),con=1.2,sat=1.15,mul=(.85,.82,1.0));cv2.imwrite(O+'raw.jpg',np.clip(b,0,255).astype('u1'),[1,90])
bone=cv2.imread(C+'skullA.png')[60:200,110:290];bone=grade(cv2.resize(bone,(320,240)).astype('f4'),con=.8,sat=.3,mul=(.80,.93,1.0),bright=52);cv2.imwrite(O+'bone.jpg',np.clip(bone+noise(240,320,10,8)[...,None]*3,0,255).astype('u1'),[1,90])
ru=grade(tex('chain.jpg',240,120,(300,400,520,510)),con=1.15,sat=.6,mul=(.42,.40,.44),bright=-10);cv2.imwrite(O+'rust.jpg',np.clip(ru,0,255).astype('u1'),[1,90])

# opening scene
em=np.zeros((int(560*K),int(850*K),4),'f4');EH,EW=em.shape[:2]
def putE(im,x,y,sh=(7,9,.75)):put(em,im,x,y,sh)
def feather(im,side,px):
    w=im.shape[1];r=np.clip((np.arange(w) if side=='l' else w-1-np.arange(w))/(px*K),0,1);im[...,3]*=r[None]**1.5;return im
putE(prop('skelL',470,con=1.05,sat=.8),62,96);putE(prop('skelR',470,con=1.05,sat=.9),392,92)
putE(feather(prop('maskR',210,con=1.25,sat=1.1,bright=8),'r',40),586,352);putE(feather(prop('maskL',300,con=1.2,sat=1.15,bright=8),'l',30),258,258)
putE(prop('curl',150,con=1.15,sat=1.1),440,418);putE(prop('curl',120,flip=True,con=1.15,sat=1.1),170,446)
fade=np.clip((EH-np.arange(EH))/(26*K),0,1);em[...,3]*=fade[:,None];cv2.imwrite(O+'empty.png',np.clip(em,0,255).astype('u1'))
# toolbar icons, cut from the photos
def icon(n,f,x,y,s,cut=False,flip=False,**g):
    im=cv2.imread((C if cut else S)+f,-1);im=im[y:y+s,x:x+s].astype('f4')
    if im.shape[2]==3:im=np.dstack([im,np.full(im.shape[:2],255,'f4')])
    im[...,:3]*=im[...,3:]/255;im=cv2.resize(im,(96,96),interpolation=cv2.INTER_AREA if im.shape[0]>96 else cv2.INTER_CUBIC);im[...,:3]/=np.maximum(im[...,3:]/255,.004);im[...,:3]=grade(im[...,:3],**g)
    if flip:im=im[:,::-1]
    return np.clip(im,0,255)
I=[icon('open','skullA.png',0,20,382,True,con=1.15),icon('rec','maskL.jpg' if 0 else 'masks.jpg',120,470,300,con=1.3,sat=1.3,bright=16),icon('play','devil.jpg',500,320,150,con=1.15,sat=1.15),
 icon('undo','tentacles.jpg',620,470,250,con=1.2,sat=1.15),icon('redo','tentacles.jpg',620,470,250,flip=True,con=1.2,sat=1.15),
 icon('pitch','skelL.png',10,90,300,True,con=1.1),icon('time','chain.jpg',240,110,560,con=1.15),icon('cut','peel.jpg',540,40,420,con=1.15,sat=1.1),icon('drag','skelR.png',0,170,290,True,con=1.05)]
cv2.imwrite(O+'icons.png',np.hstack(I).astype('u1'))
r=cv2.imread('/home/claude/az/rot.png')
cv2.imwrite('/home/claude/az/note_src.png',r)
nt=r[NY:NY+150,NX:NX+420].astype('f4');nt=grade(nt,con=1.1,sat=1.15,mul=(.92,.92,1.0));nt=np.hstack([nt,nt[:,::-1]]);cv2.imwrite(O+'note.jpg',np.clip(nt,0,255).astype('u1'),[1,92])
