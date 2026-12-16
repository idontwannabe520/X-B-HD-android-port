# Function discovery for xblades.exe: code traversal seeded by the PE relocation table.
import pefile,struct,pickle,collections,os
# module being converted: file, load address, output prefix
MOD=os.environ.get('XBM','exe'); FILE,NB,PRE={'exe':('game/xblades.exe',0x400000,''),'fx':('game/fx.dll',0x01000000,'fx_'),'fe':('game/fmod_event.dll',0x02000000,'fe_')}[MOD]
from capstone import *; from capstone.x86 import *
pe=pefile.PE(FILE)
if NB!=pe.OPTIONAL_HEADER.ImageBase: pe.relocate_image(NB)
B=NB; img=bytearray(pe.get_memory_mapped_image()); img+=bytes(max(0,pe.OPTIONAL_HEADER.SizeOfImage-len(img)))
tx=[s for s in pe.sections if s.Name.startswith(b'.text')][0]; T0=B+tx.VirtualAddress; T1=T0+tx.Misc_VirtualSize
md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True
rel=[B+e.rva for d in pe.DIRECTORY_ENTRY_BASERELOC for e in d.entries if e.type==3]; relset=set(rel)
rd=lambda a:struct.unpack_from('<I',img,a-B)[0]
intext=lambda a:T0<=a<T1
ins={}   # addr -> (size,mnem,ops...) cached capstone object
def dis(a):
    i=ins.get(a)
    if i is None:
        i=next(md.disasm(bytes(img[a-B:a-B+16]),a,1),None); ins[a]=i
    return i
tables={}   # jmp addr -> list of targets
def jumptable(i):
    o=i.operands[0]
    if o.type!=X86_OP_MEM or o.mem.scale!=4 or o.mem.base or not intext(o.mem.disp&0xffffffff): return None
    t=o.mem.disp&0xffffffff; return tslots(t) or None
def tslots(t):
    ok=lambda k:t+4*k in relset and intext(rd(t+4*k)); r={}; k=0
    while k<1024 and (ok(k) or k==0) and not (k and t+4*k in tbase):
        if ok(k): r[k]=rd(t+4*k)
        k+=1
    if len(r)<=1 or 0 not in r:
        k=-1
        while k>-16 and ok(k): r[k]=rd(t+4*k); k-=1
    return r
tbase=set(); import sys
def trace(entry,funcs):
    """return (block-ordered instr addr list, call targets, jump targets outside)"""
    seen=set(); w=[entry]; calls=set(); tails=set(); bad=None
    while w:
        a=w.pop()
        while a not in seen:
            if not intext(a): bad=a; break
            if a!=entry and a in funcs: tails.add(a); break
            i=dis(a)
            if i is None: bad=a; break
            seen.add(a); g=i.groups; m=i.mnemonic
            if m=='int3' : break
            if m in('ret','retf','iretd','hlt','ud2'): break
            if m=='call':
                if i.operands[0].type==X86_OP_IMM: calls.add(i.operands[0].imm&0xffffffff)
            elif m=='jmp':
                o=i.operands[0]
                if o.type==X86_OP_IMM: a=o.imm&0xffffffff; continue
                t=jumptable(i)
                if t: tables[a]=t; w+=t.values()
                break
            elif X86_GRP_JUMP in g: w.append(i.operands[0].imm&0xffffffff)
            a+=i.size
    return seen,calls,tails,bad
def main():
    entry=B+pe.OPTIONAL_HEADER.AddressOfEntryPoint
    # pass 1: linear reach from entry + reloc'd code pointers that are not jump-table slots
    for k in rel:
        v=rd(k)
    # jump table slots: reloc entries located inside .text whose neighbours form tables
    import re
    for m in re.finditer(rb'\xff\x24[\x85\x8d\x95\x9d\xad\xb5\xbd]',bytes(img[T0-B:T1-B])):
        t=rd(T0+m.start()+3)
        if T0+m.start()+3 in relset and intext(t): tbase.add(t)
    slots=set()
    for t in tbase: slots|={t+4*k for k in tslots(t)}
    ptr={rd(k) for k in rel if intext(rd(k)) and k not in slots}-tbase
    # byte index tables for two-level switches also live in .text: drop targets that are read as data
    datarefs=set()
    funcs={entry}|{a for a in ptr}
    if MOD!='exe': funcs|={B+e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if intext(B+e.address)}
    done={}; w=collections.deque(sorted(funcs)); bads={}
    while w:
        f=w.popleft()
        if f in done: continue
        s,c,t,b=trace(f,funcs); done[f]=s
        if b: bads[f]=b
        for x in c:
            if intext(x) and x not in funcs: funcs.add(x); w.append(x)
    # re-trace now that all entries are known, so shared tails split consistently
    done={f:trace(f,funcs) for f in funcs}
    cov=set().union(*(v[0] for v in done.values()))
    return entry,funcs,done,ptr,bads,cov
if __name__=='__main__':
    entry,funcs,done,ptr,bads,cov=main(); import time
    print('relocs',len(rel),'jump tables',len(tbase),'code pointers',len(ptr),'functions',len(funcs),'bad',len([f for f in done if done[f][3]]))
    byt=sum(ins[a].size for a in cov); pad=0
    c=bytearray(T1-T0)
    for a in cov: c[a-T0:a-T0+ins[a].size]=b'\1'*ins[a].size
    for t in tbase:
        k=t
        while k in relset and intext(rd(k)): c[k-T0:k-T0+4]=b'\1'*4; k+=4
    un=[];i=0
    while i<len(c):
        if not c[i]:
            j=i
            while j<len(c) and not c[j]: j+=1
            g=bytes(img[T0-B+i:T0-B+j])
            if g.strip(b'\xcc\x90\0'): un.append((j-i,T0+i))
            i=j
        else: i+=1
    print('code bytes',byt,'of',T1-T0,'unexplained gaps',len(un),sum(u[0] for u in un)); print([ (n,hex(a)) for n,a in sorted(un)[::-1][:12]])
    print('bad',[(hex(f),hex(done[f][3])) for f in done if done[f][3]][:10])
    mn=collections.Counter(ins[a].mnemonic for a in cov); print(len(mn),mn.most_common(400))
    pickle.dump(dict(entry=entry,funcs=sorted(funcs),body={f:sorted(v[0]) for f,v in done.items()},tables=tables,ptr=sorted(ptr)),open(f'gen/{PRE}disc.pkl','wb'))
