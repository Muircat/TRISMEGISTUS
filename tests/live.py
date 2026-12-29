"""Accuracy tests for the live engine. Judges the output with Praat, a separate pitch tracker."""
import sys,os;sys.path.insert(0,os.path.dirname(__file__));from voices import *
import parselmouth
def live(x,low=100,block=512,speed=20,strength=1,human=0,throat=0,notes='1'*12,cli='/tmp/live_cli'):
    x=np.asarray(x,'f4');x.tofile('/tmp/li.f32');o=subprocess.run([cli,'/tmp/li.f32',str(SR),'1',str(low),'/tmp/lo.f32',str(block),str(speed),str(strength),str(human),str(throat),notes],capture_output=True,text=True)
    if o.returncode:raise SystemExit('crash '+str(o.returncode)+o.stderr)
    L=o.stdout.split('\n');I=L[0].split();return np.fromfile('/tmp/lo.f32','f4'),dict(lat=int(I[2]),load=float(I[4]),worst=float(I[6]),hop=float(I[8]),key=(int(I[10]),int(I[11]),float(I[12]))),np.array([[float(q) for q in l.split()[1:]] for l in L if l[:1]=='P'])
def praat(x,step=.005,lo=60,hi=1000):
    p=parselmouth.Sound(np.asarray(x,float),SR).to_pitch_ac(time_step=step,pitch_floor=lo,pitch_ceiling=hi);f=p.selected_array['frequency'];n=int(len(x)/SR/step);g=np.interp(np.arange(n)*step,p.xs(),np.where(f>0,f,np.nan));return np.where(g>0,69+12*np.log2(np.where(g>0,g,1)/440),0)
def hnr(x):
    h=parselmouth.Sound(np.asarray(x,float),SR).to_harmonicity_cc(.01,75.0,.1,1.0).values;return np.mean(h[h>-100])
