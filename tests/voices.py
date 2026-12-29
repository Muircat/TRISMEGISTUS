import numpy as np,soundfile as sf,subprocess,sys,scipy.signal as ss
SR=int(__import__("os").environ.get("SR",44100));R=np.random.default_rng(3)
def melody(notes,vib=.35,rate=5.6,slide=.06,bpm=1.0,drift=.12):
    """notes: (midi,dur) ; returns 5ms midi curve + bounds"""
    H=.005;c=[];b=[];t=0
    for m,d in notes:
        n=int(d/H);k=np.arange(n)*H;v=vib*np.clip((k-.25)/.3,0,1)*np.sin(2*np.pi*rate*k);c.append(m+v+drift*np.sin(2*np.pi*k/max(d,.3)*.7));b.append((t,t+d,m));t+=d
    x=np.concatenate(c);w=int(slide/H)|1;return ss.convolve(np.pad(x,w//2,'edge'),ss.windows.hann(w+2)[1:-1]/ss.windows.hann(w+2).sum(),'valid')[:len(x)],b
def synth(curve,formants=((700,90),(1150,110),(2700,160),(3500,200)),breath=.004,jit=.002):
    n=int(len(curve)*.005*SR);f=440*2**((np.interp(np.arange(n)/SR,np.arange(len(curve))*.005,curve)-69)/12)
    ph=np.cumsum(f)/SR;p=ph%1;g=np.where(p<.6,.5*(1-np.cos(np.pi*p/.4))*(p<.4)+np.cos(np.pi*(p-.4)/.4)*(p>=.4),0);s=np.diff(g,prepend=0)
    # band-limit via 4x decimate omitted: use additive instead
    s=np.zeros(n)
    for h in range(1,120):
        a=np.where(f*h<18000,1/h**1.2,0)
        if not a.any():break
        s+=a*np.sin(2*np.pi*h*ph+.3*h)
    s+=breath*R.normal(size=n)*20*.05
    for F,B in formants:
        r=np.exp(-np.pi*B/SR);s=ss.lfilter([1-r],[1,-2*r*np.cos(2*np.pi*F/SR),r*r],s)
    return s/np.abs(s).max()*.5
def run(x,mode='none',amt=0,ch=1):
    np.asarray(x,'f4').tofile('/tmp/i.f32');o=subprocess.run(['./cli','/tmp/i.f32',str(SR),str(ch),'/tmp/o.f32',mode,str(amt)],capture_output=True,text=True)
    if o.returncode:raise SystemExit(o.stderr+str(o.returncode))
    L=o.stdout.split('\n');N=[list(map(float,l.split()[1:])) for l in L if l[:1]=='N'];P=np.array([float(l.split()[1]) for l in L if l[:1]=='P']);return P,N,np.fromfile('/tmp/o.f32','f4'),L[0]
def stats(P,true):
    n=min(len(P),len(true));P,t=P[:n],true[:n];v=(P>0)&(t>0);d=(P-t)[v]*100;return dict(voiced_found=round(((P>0)&(t>0)).sum()/(t>0).sum()*100,1),false_voiced=round(((P>0)&(t<=0)).sum()/max(1,(t<=0).sum())*100,1),within50=round((np.abs(d)<50).mean()*100,2),octave=round((np.abs(d)>600).mean()*100,2),median=round(np.median(np.abs(d)),2),bias=round(np.median(d),2))
