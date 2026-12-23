"""ddiff.py BATCHDIR FRAME [N]: rhs.diff of pure/ and port/ at FRAME"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,glob,os
sys.path.insert(0,ROOT+'/tools/rhost'); import rhs
d,f=sys.argv[1:3]
rhs.diff('%s/pure/state_f%06d.rhs'%(d,int(f)),'%s/port/state_f%06d.rhs'%(d,int(f)),show=int(sys.argv[3]) if len(sys.argv)>3 else 12)
