import sys;sys.path.insert(0,'tests');from voices import *
import parselmouth
def score(N,b,tol=.05):
    hit=sum(any(abs(n[0]-s)<tol*1.6 and abs(n[2]-m)<.35 for n in N) for s,e,m in b);return hit,len(b),len(N)
print('NOTES  (found / true / returned)')
g=np.random.default_rng(5)
for vib in(.2,.4,.7,1.0):
    tot=np.zeros(3,int);err=[]
    for k in range(6):
        ns=[];p=60
        for _ in range(10):p+=g.choice([-4,-2,-1,1,2,3,5]);ns.append((p,g.choice([.2,.3,.45,.7,1.1])))
        c,b=melody(ns,vib=vib);P,N,o,t=run(synth(c));tot+=score(N,b)
        for n in N:
            m=[x for x in b if abs(n[0]-x[0])<.08 and abs(n[2]-x[2])<.35]
            if m:err.append(abs(n[2]-m[0][2])*100)
    print('  vibrato ±%.1f'%vib,tuple(int(x) for x in tot),'centre error cents median %.1f'%np.median(err))
print('CORRECTION')
def env(x):
    f,t,S=ss.stft(x,SR,nperseg=1024,noverlap=768);L=np.log(np.abs(S)+1e-6);C=np.fft.irfft(L,axis=0);C[28:-28]=0;return np.fft.rfft(C,axis=0).real*8.686
def hnr(x):
    h=parselmouth.Sound(x.astype(float),SR).to_harmonicity_cc(.01,75.0,.1,1.0).values;return np.mean(h[h>-100])
V=[]
c,b=melody([(57.35,.7),(59.7,.5),(62.25,.9),(60.4,.6),(57.7,.8)],vib=.35);V.append(('synthetic',synth(c)))
for f in('5703','198-'):V.append((f,np.load(f'/tmp/{f}.npy')))
for nm,x in V:
    P0,N0,_,_=run(x)
    for mode,amt in(('snap',0),('flat',0),('shift',2),('shift',-2),('shift',5),('shift',-5),('stretch',1.25)):
        P,N,o,t=run(x,mode,amt);o=o.astype(float);Q,M,_,_=run(o)
        r=dict(peak=round(np.abs(o).max(),2),rms_db=round(20*np.log10(o[:len(x)].std()/x.std()),2),hnr=(round(hnr(x),1),round(hnr(o),1)))
        # landing accuracy per note, in cents
        sc=amt if mode=='stretch' else 1;e=[];sp=[]
        for n in N:
            a,z=int((n[0]*sc+.05)/.005),int((n[1]*sc-.05)/.005);q=Q[a:z];q=q[q>0]
            if len(q)>8:
                tgt=n[3];
                if mode=='flat':e.append(np.median(q)-tgt);sp.append(q.std())
                elif mode!='stretch':
                    p=P[a:z];k=(Q[a:z]>0)&(p>0);d=(Q[a:z]-p)[k]-(n[3]-n[2]);e.append(np.median(d));sp.append(np.std(d))
                else:e.append(np.median(q)-n[2]);sp.append(0)
        r['land_cents']=round(np.median(np.abs(e))*100,2);r['worst']=round(np.max(np.abs(e))*100,1);r['wobble']=round(np.median(sp)*100,2)
        if mode in('shift',):
            A,B=env(x),env(o[:len(x)]);w=np.mean(np.abs(x[:len(x)//256*256].reshape(-1,256)),1);n=min(A.shape[1],B.shape[1],len(w));v=w[:n]>w.max()*.15;r['tone_diff_db']=round(np.abs((A-B)[4:200,:n][:,v]).mean(),2)
        print('  ',nm.ljust(10),mode,amt,r)
