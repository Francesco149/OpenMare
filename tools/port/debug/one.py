"""one.py SCEN FRAMES 'extra rhost args' [portspec]: one run (pure retail by default) on bunker, prints its directory"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,types
sys.path.insert(0,ROOT+'/tools/rhost'); import rhost
sc,fr,ex=sys.argv[1:4]; spec=sys.argv[4] if len(sys.argv)>4 else ''
a=types.SimpleNamespace(target='bunker',headless=True,jobs=1,port=None,frames=int(fr),seed=None,hook=None,dump_at=None,shot_at=None,shot_every=None,hash_every=None,log_every=None,fb_hash=False,show=False,extra=ex,wine_timeout=0,need_funcs=True)
t,s=rhost.scenario_inputs(sc)
b,bd,res,out=rhost.run_batch(a,[('r',t,s,'',spec)],'one-'+sc,fetch=("ports.txt","rhost.log","probe.txt","allocs.txt"))
print(bd+'/r/rhost.log')
