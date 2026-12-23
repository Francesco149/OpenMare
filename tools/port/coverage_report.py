#!/usr/bin/env python3
"""coverage_report.py — union of the newest `rhost.py coverage` batch: engine bytes reached, unreached per module → $EPHE/coverage_union.json, coverage_modules.tsv"""
import glob,json,collections,csv,os,sys
EPHE=os.environ.get('OPENMARE_EPHE','/mnt/ephemeral/openmare')
b=sorted(glob.glob(EPHE+'/rhost-runs/*-coverage*'))[-1]
hit=collections.defaultdict(set)
for p in glob.glob(b+'/*/coverage.txt'):
    n=p.split('/')[-2]
    for l in open(p): hit[int(l.split()[0],16)].add(n)
F={}
for l in open(EPHE+'/decompiled-ida/p3/functions_ida.tsv'):
    c=l.split('\t')
    if c[0]=='va': continue
    F[int(c[0],16)]=(int(c[1]),c[3]=='1')
eng={v:s for v,(s,lib) in F.items() if v<0x638a16 and not lib}
r={v for v in eng if v in hit}
print('scenarios',len(glob.glob(b+'/*/coverage.txt')),'engine fns',len(eng),'reached',len(r),'bytes %.1f%%'%(100*sum(eng[v] for v in r)/sum(eng.values())))
mods=[l.rstrip('\n').split('\t') for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../kb/modules.tsv'))][1:]
out=[]
for m in mods:
    lo,hi=int(m[0],16),int(m[1],16)
    a=[v for v in eng if lo<=v<hi]; 
    if a: out.append((sum(eng[v] for v in a if v not in hit),sum(eng[v] for v in a),m[2],len([v for v in a if v not in hit]),len(a)))
out.sort(reverse=True)
json.dump({'%x'%v:sorted(s) for v,s in hit.items()},open(EPHE+'/coverage_union.json','w'))
with open(EPHE+'/coverage_modules.tsv','w') as f:
    f.write('module\tunreached_bytes\tbytes\tunreached_fns\tfns\n')
    for u,t,n,x,y in out: f.write(f'{n}\t{u}\t{t}\t{x}\t{y}\n')
for u,t,n,x,y in out[:28]: print(f'{n:28s} unreached {u:6d} of {t:6d} B  {x}/{y} fns')
