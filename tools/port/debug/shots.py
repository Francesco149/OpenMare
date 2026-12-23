"""shots.py SCEN FROM TO STEP: pictures of pure retail and the port; the first that differs, its box, a crop side by side (/tmp/eng_SCEN.png)"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,types,os,glob
sys.path.insert(0,ROOT+'/tools/rhost'); import rhost
from PIL import Image,ImageChops
sc=sys.argv[1]; a0,a1,st=map(int,sys.argv[2:5])
a=types.SimpleNamespace(target='bunker',headless=True,jobs=2,port=None,frames=a1+1,seed=None,hook=None,dump_at=None,shot_at=','.join(map(str,range(a0,a1+1,st))),shot_every=None,hash_every=None,log_every=None,fb_hash=False,show=False,extra=None,wine_timeout=0)
t,s=rhost.scenario_inputs(sc)
b,bd,res,out=rhost.run_batch(a,[('pure',t,s,'',''),('port',t,s,'',sys.argv[5] if len(sys.argv)>5 else 'replace:all')],'shots-'+sc,fetch=("rhost.log","shot_*.png"))
n=0
for p in sorted(glob.glob(bd+'/pure/shot_*.png')):
    q=p.replace('/pure/','/port/')
    if not os.path.exists(q): continue
    A,B=(Image.open(x).convert('RGB') for x in(p,q)); d=ImageChops.difference(A,B); bb=d.getbbox()
    if not bb: continue
    n+=1
    if n<=6: print(os.path.basename(p),bb,sum(1 for x in d.convert('L').getdata() if x),'px')
    if n==1:
        x0,y0=max(0,bb[0]-20),max(0,bb[1]-20); box=(x0,y0,min(A.width,max(bb[2]+20,x0+120)),min(A.height,max(bb[3]+20,y0+90)))
        w,h=box[2]-box[0],box[3]-box[1]; k=max(1,min(6,1500//(2*w+4))); im=Image.new('RGB',(2*w*k+8,h*k),(255,0,255))
        for i,X in enumerate((A,B)): im.paste(X.crop(box).resize((w*k,h*k),0),(i*(w*k+8),0))
        im.save('/tmp/eng_%s.png'%sc)
print(n,'differ',bd)
