import sys;sys.path.insert(0,'tests');from voices import *
import pyworld as pw,parselmouth
for name,ns in (('low male',[(45,.6),(47,.5),(40,.7),(52,.4),(50,.8)]),('mid',[(57,.5),(60,.4),(62,.3),(64,.9),(60,.5)]),('high female',[(72,.5),(76,.4),(74,.6),(81,.8),(79,.4)])):
    c,b=melody(ns);x=synth(c);P,N,o,t=run(x);print(name,stats(P,c),'| identity err',np.abs(o[:len(x)]-x.astype('f4')).max());print('   notes',[(round(n[0],2),round(n[1],2),round(n[2],2)) for n in N],'true',[(round(a,2),m) for a,_,m in b]);print('  ',t)
# real voice singing a known melody
for f,base in(('5703-47212-0000.ogg',62),('198-209-0000.ogg',57)):
    y,sr=sf.read('/tmp/'+f);y=y if y.ndim==1 else y[:,0];y=ss.resample_poly(y,SR,sr)[:SR*12].astype(float)
    f0,tt=pw.harvest(y,SR,frame_period=5);f0=pw.stonemask(y,f0,tt,SR);sp=pw.cheaptrick(y,f0,tt,SR);ap=pw.d4c(y,f0,tt,SR)
    g=np.random.default_rng(1);ns=[];T=0
    while T<13:d=g.choice([.3,.45,.6,.9]);ns.append((base+g.choice([0,2,4,5,7,9,-3,12]),d));T+=d
    c,b=melody(ns,vib=.4);c=c[:len(f0)];true=np.where(f0>0,c,0);z=pw.synthesize(440*2**((true-69)/12)*(f0>0),sp,ap,SR,5.0);z=z/np.abs(z).max()*.6;np.save('/tmp/'+f[:4]+'.npy',z);np.save('/tmp/'+f[:4]+'_c.npy',true)
    P,N,o,t=run(z);n=min(len(P),len(true));print(f,stats(P,true),t)
    # compare with Praat
    pr=parselmouth.Sound(z,SR).to_pitch_ac(time_step=.005,pitch_floor=60,pitch_ceiling=1100);q=pr.selected_array['frequency'];q=np.interp(np.arange(len(true))*.005,pr.xs(),np.where(q>0,q,np.nan));print('   Praat',stats(np.nan_to_num(np.where(q>0,69+12*np.log2(q/440),0)),true))
