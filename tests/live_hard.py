from live import *
def flips(p):
    t=p[:,2];s=p[:,0]>0;return int(((np.diff(t)!=0)&s[1:]&s[:-1]&(t[1:]>0)&(t[:-1]>0)).sum())
print('SITTING BETWEEN TWO NOTES (note changes in 4 s; ideal 0 or 1)')
n=800;k=np.arange(n)*.005
for vib in(0,.15,.3,.5):
    c=60.5+.05*np.sin(2*np.pi*.6*k)+vib*np.sin(2*np.pi*5.5*k);x=synth(c);print('  vibrato',vib,{m:flips(live(x,speed=s,steady=.3 if s>50 else 1)[2]) for m,s in(('robot',0),('tight',20),('natural',80))})
print('CENTRED NOTE WITH VIBRATO (ideal 0)');
for vib in(.3,.6,.9):
    x=synth(60.1+vib*np.sin(2*np.pi*5.5*k));y,i,p=live(x,speed=80,steady=.3);o=praat(y)[60:-60];print('  vibrato',vib,'flips',{s:flips(live(x,speed=s)[2]) for s in(0,20,80)},'natural keeps vibrato %.2f of %.2f'%(np.ptp(o[o>0])/2,vib))
print('NOTE CHANGES: ms to settle within 15 cents after a sung jump of 4.3 semitones')
x=synth(np.r_[np.full(200,57.2),np.full(200,61.5-.2)])
for s in(0,20,80,200):
    y,i,p=live(x,speed=s);o=praat(y,.002)[int(i['lat']/SR/.002):];a=o[500:900];ok=np.abs(a-61)<.15;print('  speed',s,'ms ->',next((q*2 for q in range(len(a)-20) if ok[q:q+20].all()),None))
print('RANGES');
for nm,low,m in(('low 75 Hz',75,40),('low 75 Hz',75,50),('mid',100,46),('mid',100,72),('high',165,57),('high',165,79),('high',165,84)):
    c,_=melody([(m+.35,.5),(m+2.3,.5),(m-.3+4,.8)],vib=.3);x=synth(c);y,i,p=live(x,low,speed=0);o=praat(y,hi=1300);v=o>0;print('  ',nm,m,'latency %.1f ms'%(i['lat']/SR*1000),'after %.1f cents'%(np.median(np.abs(o-np.round(o))[v])*100),'octave slips %.1f%%'%(100*(np.abs(p[:,0]-np.median(p[p[:,0]>0,0]))[p[:,0]>0]>7).mean()))
print('NOISE added to a real voice');x=np.load('/tmp/5703.npy');cl=live(x)[2]
for db in(40,30,20,12):
    z=x+np.random.default_rng(0).normal(size=len(x))*x.std()*10**(-db/20);p=live(z)[2];v=(p[:,0]>0)&(cl[:,0]>0);d=np.abs(p[:,0]-cl[:,0])[v];print('  %d dB'%db,'still found %.0f%%'%(100*v.sum()/(cl[:,0]>0).sum()),'octave slips %.2f%%'%(100*(d>6).mean()),'noise taken for singing %.1f%%'%(100*((p[:,0]>0)&(cl[:,0]<=0)).sum()/(cl[:,0]<=0).sum()))
print('THROAT');c,_=melody([(57,.8),(60,.8)],vib=0);x=synth(c)
for t in(-6,-3,3,6):
    y,i,_=live(x,throat=t,speed=0);o=praat(y);f,P=ss.welch(y[8000:30000],SR,nperseg=4096);f,Q=ss.welch(x[8000:30000],SR,nperseg=4096);cen=lambda A:np.exp((np.log(f[8:350])*A[8:350]).sum()/A[8:350].sum());print('  ',t,'pitch off %.2f cents'%(np.median(np.abs(o-np.round(o))[o>0])*100),'brightness moved %.1f st'%(12*np.log2(cen(P)/cen(Q))),'level %.1f dB'%(20*np.log10(y[8000:60000].std()/x[8000:60000].std())))
print('KEY');
for key,mode,st in((2,0,[0,2,4,5,7,9,11]),(9,1,[0,2,3,5,7,8,10]),(6,1,[0,2,3,5,7,8,10])):
    g=np.random.default_rng(key);w=np.array([4,1.5,2.5,1.5,3,1.5,1]);ns=[(48+key+st[i]+.15*g.normal()+(12 if g.random()<.4 else 0),g.choice([.3,.5,.8])) for i in np.r_[0,g.choice(7,24,p=w/w.sum()),4,0]];_,i,_=live(synth(melody(ns,vib=.2)[0]));print('  true',(key,mode),'guess',i['key'])
print('ODD INPUT');r=np.random.default_rng(1)
sil=np.zeros(SR);bad=x.copy();bad[5000:5010]=np.nan;bad[9000]=np.inf
for nm,z in(('silence',sil),('noise',r.normal(size=SR)*.3),('huge',x*40),('dc',x+.5),('nan/inf',bad),('clicks',(r.random(SR)<.0005)*.9),('no notes on',x)):
    y,i,p=live(z,speed=0,notes='0'*12 if nm=='no notes on' else '1'*12);m=np.nanmax(np.abs(np.where(np.isfinite(z),z,0)));print('  ',nm,'finite',bool(np.isfinite(y).all()),'peak out/in %.2f'%(np.abs(y).max()/max(m,1e-9)),'sung %.1f%%'%(100*(p[:,0]>0).mean()))
