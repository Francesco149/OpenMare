"""sym.py VA..: the port function of a rhost.exe address, by the linker map / nm of this worktree's build"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import subprocess,sys,bisect
p=subprocess.run(['i686-w64-mingw32-nm','-n',ROOT+'/build/rhost/rhost.exe'],capture_output=True,text=True).stdout
t=[(int(l.split()[0],16),l.split()[2]) for l in p.splitlines() if len(l.split())==3 and l.split()[1] in 'tT']
A=[x[0] for x in t]
for a in sys.argv[1:]:
    v=int(a,16); i=bisect.bisect_right(A,v)-1; print(a,t[i][1] if i>=0 else '?','+%x'%(v-A[i]))
