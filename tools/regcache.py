# second pass over the lifted C: keeps guest registers in C locals inside each function and
# writes them back to the CPU struct only around calls and returns.
import re,sys,glob,os
src,dst=sys.argv[1],sys.argv[2]; os.makedirs(dst,exist_ok=True)
CALL=re.compile(r'\b(f_[0-9a-f]+|rt_icall|rt_trap|rt_cpuid|rep_movs|rep_stos)\((c[^;]*)\);( *return;)?')
st=[0,0,0]
def fn(head,body):
    t='\n'.join(body)
    if 'c->r[' in t: return head,body
    use=set(int(x) for x in re.findall(r'\bR\((\d)\)',t))|set(int(x) for x in re.findall(r'\bS(?:16|8L|8H)\((\d),',t))
    if 'PUSH(' in t: use.add(4)
    if 'rep_movs' in t: use|={1,6,7}
    if 'rep_stos' in t: use|={0,1,7}
    wr=set(int(x) for x in re.findall(r'\bR\((\d)\)(?:=(?!=)|\+=|-=)',t))|set(int(x) for x in re.findall(r'\bS(?:16|8L|8H)\((\d),',t))|(use if 'rep_' in t else set())
    if 'PUSH(' in t: wr.add(4)
    nc=len(CALL.findall(t)); nr=len(re.findall(r'\breturn;',t))
    xs=re.findall(r'\bc->x\[(\d)\]',t); xu=set(map(int,xs)); dyn='c->x[' in re.sub(r'\bc->x\[\d\]','',t)
    xok=bool(xu) and not dyn and len(xs)>=2*len(xu)*(nc+nr+1)
    sv=''.join(f'c->r[{i}]=g{i};' for i in sorted(wr)); ld=''.join(f'g{i}=c->r[{i}];' for i in sorted(use))
    if xok: sv+=''.join(f'c->x[{i}]=x{i};' for i in sorted(xu)); ld+=''.join(f'x{i}=c->x[{i}];' for i in sorted(xu)); t=re.sub(r'\bc->x\[(\d)\]',r'x\1',t); st[1]+=1
    st[0]+=1
    def call(m):
        a=f'{m[1]}({m[2]});'
        if m[3]: return '{'+sv+a+'RETN;}'
        return '{'+sv+a+ld+'}'
    t=CALL.sub(call,t); t=re.sub(r'\breturn;','{'+sv+'RETN;}',t); t=t.replace('RETN;','return;')
    t+='\n'+('' if t.rstrip().endswith('return;}') else sv)
    decl=('u32 '+','.join(f'g{i}=c->r[{i}]' for i in sorted(use))+';' if use else '')+('X '+','.join(f'x{i}=c->x[{i}]' for i in sorted(xu))+';' if xok else '')
    return head+decl,[t]
for f in sorted(glob.glob(src+'/*.[ch]')):
    b=os.path.basename(f); s=open(f).read()
    if not b.endswith('.c') or 'void f_' not in s: open(dst+'/'+b,'w').write(s); continue
    out=['#define REGC']; cur=None
    for l in s.split('\n'):
        if re.match(r'void f_[0-9a-f]+\(C\*restrict c\)\{',l): cur=(l,[]);continue
        if cur is None: out.append(l);continue
        if l=='}' :
            h,bd=fn(*cur); out.append(h); out+=bd; out.append('}'); cur=None; continue
        cur[1].append(l)
    out=[re.sub(r'\bf_6e04ef\(c\);','hk_picture(c);',re.sub(r'\bf_6e04a7\(c\);','hk_packet(c);',x)) for x in out] # video hooks, rt/vid.c
    assert cur is None
    open(dst+'/'+b,'w').write('\n'.join(out))
print(st)
