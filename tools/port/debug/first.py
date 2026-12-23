"""first.py SCEN PORTSPEC EVERY [FRAMES] [extra]: pure retail beside PORTSPEC with a hash every EVERY frames -> first difference per kind"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,types,re
sys.path.insert(0,ROOT+'/tools/rhost'); import rhost
sc,spec,ev=sys.argv[1:4]; fr=int(sys.argv[4]) if len(sys.argv)>4 and sys.argv[4]!='-' else None
a=types.SimpleNamespace(target='bunker',headless=True,jobs=2,port=None,frames=fr,seed=None,hook=None,dump_at=None,shot_at=sys.argv[5] if len(sys.argv)>5 else None,shot_every=None,hash_every=int(ev),log_every=None,fb_hash=True,show=False,extra=None,wine_timeout=0)
t,s=rhost.scenario_inputs(sc)
b,bd,res,out=rhost.run_batch(a,[('pure',t,s,'',''),('port',t,s,'',spec)],'first-'+sc,fetch=rhost.FETCH)
H=[{int(m[1]):dict(x.split('=',1) for x in m[2].split() if '=' in x) for m in re.finditer(r'^hash f(\d+) (.*)$',open(f'{bd}/{n}/rhost.log',errors='replace').read(),re.M)} for n in('pure','port')]
for k in('fb','cmp','sem','rng'):
    f=next((f for f in sorted(H[0]) if f in H[1] and H[0][f].get(k)!=H[1][f].get(k)),None); print(k,'first differs at',f)
print({n:(res[n].get('fb'),res[n].get('rng')) for n in('pure','port')},bd)
