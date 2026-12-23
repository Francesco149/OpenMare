"""next.py [BUDGET_S]: what the shadow has not judged clean on the present C → /tmp/rest.txt (a @FILE for --port shadow:@FILE), and the cheapest scenarios reaching it.
A function counts as done when its evidence row (shadow = clean) has the key of the present C."""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import json,re,glob,os,sys,csv
R=ROOT+'/'; sys.path[:0]=[R+'tools/port',R+'tools']
import keys as K
KEY={}
for m in ('p3','sgl','archiver','aim','vto','schnell'):
    if os.path.isdir(R+'src/'+m): KEY.update(K.keys(R+'src/'+m))
E={int(r['va'],16):r for r in csv.DictReader(open(R+'docs/port-evidence.tsv'),delimiter='\t')}
C={int(k,16):v for k,v in json.load(open('/mnt/ephemeral/openmare/coverage_union.json')).items()}
done={v for v,r in E.items() if r['shadow'] in('clean',) and r['shadow_key']==KEY.get(v)}
odd={v for v,r in E.items() if r['shadow']=='diverged' and r['shadow_key']==KEY.get(v)}
rest=[v for v in KEY if v not in done]
open('/tmp/rest.txt','w').write('\n'.join('%x'%v for v in rest if v not in odd)+'\n')
T={int(l.split('\t')[0],16) for l in open('/tmp/tried.txt') if len(l.split('\t'))>1 and l.split('\t')[1].strip()} if os.path.exists('/tmp/tried.txt') else set()
need={v for v in C if v in KEY and v not in done|odd|T}; print('tried, an effect that must not happen twice:',len(T-done))
sec={}
for p in sorted(glob.glob(os.path.expanduser('~/.cache/work-jobs/*/log')),key=os.path.getmtime):
    for m in re.finditer(r'\[bunker\] (r[dh]-[\w-]+) done in ([\d.]+)s',open(p,errors='replace').read()): sec.setdefault(m[1],float(m[2]))
S={}
for v in need:
    for s in C[v]: S.setdefault(s,set()).add(v)
print('ported',len(KEY),'clean',len(done),'diverged',len(odd),'| reached and open',len(need),'(exe %d)'%sum(v<0x700000 for v in need))
B=float(sys.argv[1]) if len(sys.argv)>1 else 1e9; tot=0; pick=[]; left=set(need)
while left and tot<B:
    s=max(S,key=lambda s:len(S[s]&left)/(sec.get(s,600)+20)); g=len(S[s]&left)
    if not g: break
    left-=S[s]; tot+=sec.get(s,600); pick.append(s); print('  %-32s +%4d left %5d %5.0f s'%(s,g,len(left),sec.get(s,600)))
print(' '.join(pick))
if '--list' in sys.argv:
    for v in sorted(need): print('%x'%v,E.get(v,{}).get('name','-'),E.get(v,{}).get('shadow','-'),len(C[v]))
