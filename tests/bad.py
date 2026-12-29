"""Very bad singing with a known right answer: real voices bent badly out of tune, then judged by Praat after tuning."""
from live import *
from parselmouth.praat import call
MAJ=(0,2,4,5,7,9,11)
OFF=[]
LEVELS={ # each note's error (semitones), always flat by, wobble, scoop, added breath
 'poor':(.3,0,.15,.6,0),'very bad':(.6,-.15,.3,1.3,.004),'terrible':(.9,-.3,.45,2.,.008),'flat':(.25,-.6,.2,.8,0)}
def intended(seed,mid,secs):
    g=np.random.default_rng(seed);key=int(g.integers(12));sc=[n for n in range(30,90) if (n-key)%12 in MAJ];i=int(np.argmin([abs(n-mid) for n in sc]));c=i;out=[];t=0
    while t<secs:
        d=float(g.choice([.25,.35,.5,.7,1.]));out.append((sc[i],d));t+=d
        i=int(np.clip(i+g.choice([-4,-2,-1,-1,1,1,2,3,0],),c-5,c+5))
    return key,out
def sing(x,seed,level):
    err,flat,wob,scoop,breath=LEVELS[level];g=np.random.default_rng(seed+99);snd=parselmouth.Sound(np.asarray(x,float),SR);p0=praat(x);mid=np.median(p0[p0>0]);key,ns=intended(seed,mid,len(x)/SR)
    H=.005;true=[];sung=[]
    for m,d in ns:
        n=int(d/H);k=np.arange(n)*H;e=np.clip(g.normal()*err,-2*err,2*err)+flat
        sung.append(m+e-abs(g.normal())*scoop*np.exp(-k/.07)+g.normal()*.35*err*np.linspace(-1,1,n)+wob*np.sin(2*np.pi*g.uniform(4,6.5)*k+g.uniform(0,6)));true.append(np.full(n,float(m)))
    n=int(len(x)/SR/H);true=np.concatenate(true)[:n];sung=np.concatenate(sung)[:n];q=ss.convolve(np.pad(g.normal(size=n),50,'edge'),np.ones(21)/21**.5,'same')[50:-50]
    sung=ss.convolve(np.pad(sung,6,'edge'),np.hanning(15)[1:-1]/np.hanning(15).sum(),'valid')+q*wob*.35
    man=call(snd,'To Manipulation',.01,60,900);t=call('Create PitchTier','p',0,snd.duration)
    for i in range(0,n,2):call(t,'Add point',i*H,440*2**((sung[i]-69)/12))
    call([man,t],'Replace pitch tier');y=call(man,'Get resynthesis (overlap-add)').values[0][:len(x)];y=np.pad(y,(0,len(x)-len(y)))
    y=y+breath*g.normal(size=len(y))*np.sqrt(ss.convolve(y**2,np.ones(800)/800,'same')+1e-12)/y.std()
    return y,true,sung,key,ns
def score(y,true,voiced,step=.005):
    o=praat(y);n=min(len(o),len(true),len(voiced));o,t,v=o[:n],true[:n],voiced[:n]
    edge=np.zeros(n,bool);j=np.flatnonzero(np.diff(t))
    for i in j:edge[max(0,i-6):i+14]=True                       # don't judge the moment of changing note
    k=v&(o>0)&~edge;d=o-t;return dict(right=(np.abs(d[k])<.5).mean()*100,tuned=(np.abs(d[k])<.2).mean()*100,typical=np.median(np.abs(d[k]))*100)
def scale(key):return ''.join('1' if (i-key)%12 in MAJ else '0' for i in range(12))
def cases(level,seeds=4):
    for f in('5703','198-'):
        for s in range(seeds):
            c=f'/tmp/bad_{f}_{level.replace(" ","")}_{s}.npz'
            if not os.path.exists(c):
                y,t,u,key,ns=sing(np.load(f'/tmp/{f}.npy'),s+(10 if f=='5703' else 0),level);np.savez(c,y=y,t=t,u=u,key=key,ns=np.array(ns),v=praat(y)>0)
            z=np.load(c);yield z['y'],z['t'],z['v'],int(z['key']),z['ns'],z['u']
def table(ways,levels=LEVELS):
    print(' '*26+''.join(l.rjust(24) for l in levels));print(' '*26+'   right / tuned / cents'*len(levels))
    for nm,fn in ways.items():
        row=nm.ljust(26)
        for l in levels:
            r=[score(fn(y,key,ns),t,v) for y,t,v,key,ns,u in cases(l)];row+='%11.0f%% %4.0f%% %5.0f'%tuple(np.mean([q[k] for q in r]) for k in('right','tuned','typical'))
        print(row,flush=True)
def tuned(**kw):
    def f(y,key,ns):
        if kw.get('twice'):
            n=len(y);o,i,p=live(np.r_[y,y],notes=scale(key),**{k:v for k,v in kw.items() if k!='twice'});OFF.append(i['off']);return np.r_[o[i['lat']:],np.zeros(i['lat'])][n:2*n]
        o,i,p=live(y,guide=[(m,d) for m,d in ns] if kw.get('roll') else None,notes=scale(key) if kw.get('scale',1) else '1'*12,**{k:v for k,v in kw.items() if k not in('scale','roll')});return o[i['lat']:]
    return f
if __name__=='__main__':
    table({'untouched':lambda y,k,n:y,'chromatic':tuned(speed=15,steady=.85,scale=0),'live, right key':tuned(speed=15,steady=.85),'look-ahead, right key':tuned(speed=15,steady=.85,ahead=.3),'live, piano roll':tuned(speed=15,steady=.85,roll=1),'look-ahead, piano roll':tuned(speed=15,steady=.85,ahead=.3,roll=1)})
