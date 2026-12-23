"""stalecmp.py SCEN FRAMES [N] | --cmp PUREDIR PORTDIR: every call of battle_collide_ships: the two stale bytes it may read,
retail's (--probe) beside the port's p3_battle_stale (--trap). Build first (rhost.py build)."""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,re,subprocess,collections,os
W=ROOT+'/'; P=os.path.join(os.path.dirname(os.path.abspath(__file__)),'one.py')
if sys.argv[1]=='--cmp': A,B=sys.argv[2:4]; N=int(sys.argv[4]) if len(sys.argv)>4 else 25
else:
    sc,fr=sys.argv[1:3]; N=int(sys.argv[3]) if len(sys.argv)>3 else 25
    nm=subprocess.run(['i686-w64-mingw32-nm',W+'build/rhost/rhost.exe'],capture_output=True,text=True).stdout
    S={l.split()[2]:int(l.split()[0],16) for l in nm.splitlines() if len(l.split())==3 and l.split()[1] in 'TD'}
    f,m=S['_rhp_battle_collide_ships'],S['_p3_battle_stale']
    import time
    ps=[(time.sleep(2),subprocess.Popen([sys.executable,P,sc,fr]+x,stdout=subprocess.PIPE,text=True))[1] for x in
        (['--probe 608f70/8:0,4,8,-40,-32'],['--trap %08x --trap-max 900000 --trap-mem %08x'%(f,m),'replace:all'])]
    A,B=[os.path.dirname(p.communicate()[0].strip().split('\n')[-1]) for p in ps]
print(A,B)
r=[]
for l in open(A+'/probe.txt'):
    w=l.split(); f=int(w[1][1:]); ret,a2,a3,x,y=[int(v,16) for v in w[3:8]]; r.append((f,a2&0xffff,a3&0xffff,ret==0x609bbb,x&255,y&255))
q=[];cur=None
for l in open(B+'/rhost.log',errors='replace'):
    m=re.search(r'trap [0-9a-f]+ f(\d+) .*args ([0-9a-f]+) ([0-9a-f]+)',l)
    if m: cur=(int(m[1]),int(m[2],16)&0xffff,int(m[3],16)&0xffff); continue
    m=re.search(r'trap [0-9a-f]+ mem [0-9a-f]+: ([0-9a-f]+)',l)
    if m and cur: v=int(m[1],16); q.append(cur+(v,)); cur=None
print(len(r),'retail calls,',len(q),'port calls'); c=collections.Counter(); shown=0
for i,(x,y) in enumerate(zip(r,q)):
    if x[:3]!=y[:3]: print('order differs at call',i,x,y[:3],'%08x'%y[3]); break
    s=[y[3]>>8*k&255 for k in range(4)]; s=s[2:] if x[3] else s[:2]
    k=('deep ' if x[3] else 'direct ')+''.join('=' if a==b else 'X' for a,b in zip(x[4:],s)); c[k]+=1
    if 'X' in k and shown<N: shown+=1; print('call',i,'f%d'%x[0],x[1:3],k,'retail %02x %02x port %02x %02x'%(x[4],x[5],*s))
print(dict(c))
