"""dumps.py SCEN FRAMES F1,F2,.. [portspec]: pure retail beside the port, state dumps at frames; what differs that is no residue"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,types,collections,io,os
sys.path.insert(0,ROOT+'/tools/rhost'); import rhost,rhs
sc,fr,at=sys.argv[1:4]; spec=sys.argv[4] if len(sys.argv)>4 else 'replace:all'
a=types.SimpleNamespace(target='bunker',headless=True,jobs=2,port=None,frames=int(fr),seed=None,hook=None,dump_at=at,shot_at=None,shot_every=None,hash_every=None,log_every=None,fb_hash=False,show=False,extra=None,wine_timeout=0)
t,s=rhost.scenario_inputs(sc)
b,bd,res,out=rhost.run_batch(a,[('pure',t,s,'',''),('port',t,s,'',spec)],'dumps-'+sc,fetch=("rhost.log","state_*.rhs"))
print(bd); os.system('ls -la %s/pure | cut -c20-'%bd)
