"""slots.py: which instructions write the stack slots battle_collide_ships reads unset, over every path from an ancestor.
abstract walk of retail's code: esp / ebp as offsets from the ancestor's entry esp (=0: its return address)"""
import os; ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import sys,struct,collections,csv
sys.path[:0]=__import__('glob').glob('/mnt/ephemeral/openmare/lockstep/venv/lib/python*/site-packages')
import capstone; from capstone import x86 as X
EXE='/mnt/ephemeral/gog/Patrician 3/Patrician3.exe'; b=open(EXE,'rb').read()
pe=struct.unpack_from('<I',b,0x3c)[0]; n=struct.unpack_from('<H',b,pe+6)[0]; o=pe+24+struct.unpack_from('<H',b,pe+20)[0]
SEC=[struct.unpack_from('<IIII',b,o+40*i+8) for i in range(n)]
def rd(va,k):
    r=va-0x400000
    for vs,rva,rs,ro in SEC:
        if rva<=r<rva+max(vs,rs): return b[ro+r-rva:ro+r-rva+k]
    return b''
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.detail=True
F={int(r['va'],16):(int(r['size']),r['name']) for r in csv.DictReader(open('/mnt/ephemeral/openmare/decompiled-ida/p3/functions_ida.tsv'),delimiter='\t')}
N={int(l.split('\t')[0],16):l.split('\t')[2] for l in open(ROOT+'/kb/names.tsv') if l.split('\t')[1:2]==['func'] }
nm=lambda v:N.get(v,F.get(v,(0,'?'))[1])
ins={}
def I(a):
    if a not in ins: ins[a]=next(md.disasm(rd(a,16),a,1),None)
    return ins[a]
pops={}
def popn(f):           # retn N
    if f in pops: return pops[f]
    pops[f]=0; e=f+F.get(f,(1,))[0]; a=f; seen=set(); st=[f]
    while st:
        a=st.pop()
        while a not in seen and f<=a<e:
            seen.add(a); i=I(a)
            if i is None: break
            if i.id==X.X86_INS_RET: pops[f]=i.operands[0].imm if i.operands else 0; return pops[f]
            if i.group(capstone.CS_GRP_JUMP) and i.operands[0].type==X.X86_OP_IMM: st.append(i.operands[0].imm)
            if i.id==X.X86_INS_JMP: break
            a+=i.size
    return pops[f]
hits=collections.defaultdict(set); leas=collections.defaultdict(set); unk=set(); done=set(); lost=set()
def walk(f,E,path,targets,lo):
    if (f,E) in done or E-4<lo or len(path)>9: return
    done.add((f,E)); size=F.get(f,(0,))[0]; st=[(f,E,None)]; seen=set(); cnt=collections.Counter()
    def w(off,sz,i):
        for t in targets:
            if off<=t<off+sz: hits[t].add((path+(f,),i.address,'%s %s'%(i.mnemonic,i.op_str)))
    while st:
        a,sp,bp=st.pop()
        while True:
            if (a,sp,bp) in seen or not f<=a<f+size: break
            if cnt[a]>=3 or not E-4000<sp<=E+4: lost.add(f); break
            cnt[a]+=1; seen.add((a,sp,bp)); i=I(a)
            if i is None: break
            ops=i.operands; nx=a+i.size
            def ea(m):
                if m.index: base=None
                if m.base==X.X86_REG_ESP: return sp+m.disp,bool(m.index)
                if m.base==X.X86_REG_EBP and bp is not None: return bp+m.disp,bool(m.index)
                return None,False
            for k,op in enumerate(ops):
                if op.type==X.X86_OP_MEM:
                    off,ix=ea(op.mem)
                    if off is None: continue
                    if i.id==X.X86_INS_LEA:
                        for t in targets:
                            if off<=t<off+64: leas[t].add((path+(f,),i.address,i.op_str))
                    elif op.access & capstone.CS_AC_WRITE: w(off,op.size if not ix else 64,i)
            if i.id==X.X86_INS_PUSH: sp-=4; w(sp,4,i)
            elif i.id==X.X86_INS_POP:
                if ops[0].type==X.X86_OP_REG and ops[0].reg==X.X86_REG_EBP: bp=None
                sp+=4
            elif i.id==X.X86_INS_LEAVE: sp=(bp if bp is not None else sp)+4; bp=None
            elif i.id in(X.X86_INS_SUB,X.X86_INS_ADD) and ops[0].type==X.X86_OP_REG and ops[0].reg==X.X86_REG_ESP and ops[1].type==X.X86_OP_IMM: sp+=ops[1].imm*(1 if i.id==X.X86_INS_ADD else -1)
            elif i.id==X.X86_INS_MOV and ops[0].type==X.X86_OP_REG and ops[1].type==X.X86_OP_REG and ops[0].reg==X.X86_REG_EBP: bp=sp if ops[1].reg==X.X86_REG_ESP else None
            elif i.id==X.X86_INS_MOV and ops[0].type==X.X86_OP_REG and ops[1].type==X.X86_OP_REG and ops[0].reg==X.X86_REG_ESP and ops[1].reg==X.X86_REG_EBP: sp=bp if bp is not None else sp
            elif i.id==X.X86_INS_CALL:
                w(sp-4,4,i)
                if ops[0].type==X.X86_OP_IMM:
                    g=ops[0].imm
                    if g in(0x639ef8,): pass
                    walk(g,sp-4,path+(f,),targets,lo); sp+=popn(g)
                else: unk.add((path+(f,),a,i.op_str,sp)); 
            if i.id==X.X86_INS_RET: break
            if i.group(capstone.CS_GRP_JUMP):
                if ops[0].type==X.X86_OP_IMM: st.append((ops[0].imm,sp,bp))
                elif ops[0].type==X.X86_OP_MEM and ops[0].mem.index and ops[0].mem.disp:
                    for k in range(64):
                        t=struct.unpack('<I',rd(ops[0].mem.disp+4*k,4) or b'\0'*4)[0]
                        if not f<=t<f+size: break
                        st.append((t,sp,bp))
                if i.id==X.X86_INS_JMP: break
            a=nx
if __name__=='__main__':
    anc=int(sys.argv[1],16); T=[int(x) for x in sys.argv[2].split(',')]
    walk(anc,0,(),T,min(T))
    for t in T:
        print('== slot',t); by=collections.defaultdict(list)
        for p,a,s in sorted(hits[t]): by[' > '.join('%x %s'%(q,nm(q)) for q in p[1:] or p)].append('%x %s'%(a,s))
        for k,v in by.items(): print('  ',k); print('      ',' ; '.join(v)[:420])
        for p,a,s in sorted(leas[t])[:12]: print('   lea in','%x'%p[-1],nm(p[-1]),'%x'%a,s)
    print('indirect calls:',[('%x'%u[0][-1],'%x'%u[1],u[3]) for u in unk][:20])
    print('esp not followed everywhere in:',['%x %s'%(f,nm(f)) for f in lost])
