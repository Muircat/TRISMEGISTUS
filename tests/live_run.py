from live import *
V={};c,b=melody([(57.35,.7),(59.7,.5),(62.25,.9),(60.4,.6),(57.7,.8),(64.3,.5),(66.6,.9)],vib=.35);V['synthetic']=(synth(c),c,100)
for f,l in(('5703',100),('198-',100)):V[f]=(np.load(f'/tmp/{f}.npy'),np.load(f'/tmp/{f}_c.npy') if os.path.exists(f'/tmp/{f}_c.npy') else None,l)
for nm,(x,c,low) in V.items():
    y0,i,p=live(x,low,speed=0,strength=0);d=i['lat'];e=y0[d:].astype(float)-x[:len(x)-d];print(nm,'latency ms %.1f'%(d/SR*1000),'load %.2f%%'%(i['load']*100),'worst block %.0f%%'%(i['worst']*100),'| no correction: error dB %.1f'%(20*np.log10(e.std()/x.std()+1e-9)))
    y1,_,_=live(x,low,block=0,speed=15);y2,_,_=live(x,low,block=64,speed=15);print('   block size changes result by',np.abs(y1-y2).max())
    if c is not None:
        k=(np.arange(len(p))+1)*i['hop'];off=None
        ref=praat(x);best=min(((np.median(np.abs((p[:,0]-np.interp(k-s,np.arange(len(ref))*.005,ref))[(p[:,0]>0)&(np.interp(k-s,np.arange(len(ref))*.005,ref)>40)])),s) for s in np.arange(0,.05,.001)));s=best[1];t=np.interp(k-s,np.arange(len(c))*.005,c);v=(p[:,0]>0)&(t>40);q=(p[:,0]-t)[v]*100;print('   follows: lag ms',round(s*1000),'found %.1f%%'%(100*v.sum()/(t>40).sum()),'octave slips %.2f%%'%(100*(np.abs(q)>600).mean()),'median err',round(np.median(np.abs(q)),1),'within 50c %.1f%%'%(100*(np.abs(q)<50).mean()))
    for name,kw in(('robot',dict(speed=0)),('tight',dict(speed=15,steady=.9)),('natural',dict(speed=60,strength=.9,steady=.3))):
        y,i,p=live(x,low,**kw);o=praat(y);a=praat(x);n=min(len(o),len(a));sh=int(round(d/SR/.005));o=o[sh:];n=min(len(o),len(a));o,a=o[:n],a[:n];v=(o>0)&(a>0);ct=(o-np.round(o))[v]*100;ci=(a-np.round(a))[v]*100
        yy=y[d:];print('  ',name.ljust(8),'off-note before %.1f after %.1f cents (median)'%(np.median(np.abs(ci)),np.median(np.abs(ct))),'within 10c %.0f%%'%((np.abs(ct)<10).mean()*100),'hnr %.1f->%.1f'%(hnr(x),hnr(yy)),'level %.2f dB'%(20*np.log10(yy.std()/x[:len(yy)].std())),'octave slips %.2f%%'%(100*(np.abs(o-a)[v]>6).mean()),'peak jump %.3f vs %.3f'%(np.abs(np.diff(y)).max(),np.abs(np.diff(x)).max()))
