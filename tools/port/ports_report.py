#!/usr/bin/env python3
"""ports_report.py BATCHDIR [N] — summarise the ports.txt of every run of a `rhost.py verify --port shadow:all` batch: how many port functions ran, were compared, are clean; the diverging ones by kind."""
import glob,sys,re,collections
b=sys.argv[1]; n=int(sys.argv[2]) if len(sys.argv)>2 else 25
R={}
for f in glob.glob(b+'/*/ports.txt'):
    sc=f.split('/')[-2]
    L=[l.rstrip('\n') for l in open(f,errors='replace')]
    h=None
    for l in L:
        c=l.split('\t') if '\t' in l else l.split()
        if h is None: h=c; continue
        r=dict(zip(h,c)); v=r.get('va'); q=R.setdefault(v,[r.get('name'),0,0,0,'',''])
        q[1]+=int(r.get('calls',0)); q[2]+=int(r.get('compared',0)); q[3]+=int(r.get('diverged',0))
        fd=r.get('first') or (c[-1] if len(c)>=len(h) else '')
        if int(r.get('diverged',0)) and not q[4]: q[4]=fd; q[5]=sc
cm=[v for v in R.values() if v[2]]; dv={k:v for k,v in R.items() if v[3]}
print('functions',len(R),'called',sum(v[1]>0 for v in R.values()),'compared',len(cm),'clean',len(cm)-len(dv),'diverged',len(dv))
g=collections.defaultdict(list)
for k,v in dv.items(): g['fault' if 'fault' in v[4] else 'hang' if re.search('hang|budget|too long',v[4]) else 'ret' if re.search(r'\bret(urn)? ',v[4]) else 'state'].append((k,v))
for q,x in g.items():
    print('##',q,len(x))
    for k,v in x[:n]: print('  ',k,v[0],'%d/%d'%(v[3],v[2]),v[5],v[4][:190])
