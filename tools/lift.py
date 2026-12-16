# x86 -> C lifter. Every guest function becomes void f_<addr>(C*c).
import sys,pickle,struct,re; sys.path.insert(0,'tools')
import disc; from disc import *
D=pickle.load(open(f'gen/{PRE}disc.pkl','rb')); FN=set(D['funcs']); TB=D['tables']
RI={n:i for i,n in enumerate('eax ecx edx ebx esp ebp esi edi'.split())}; R16={n:i for i,n in enumerate('ax cx dx bx sp bp si di'.split())}; RL={n:i for i,n in enumerate('al cl dl bl'.split())}; RH={n:i for i,n in enumerate('ah ch dh bh'.split())}
CFG,OFG,ZF,SF,PF=1,2,4,8,16; ALL=31
CC={'o':('of',2),'no':('!of',2),'b':('cf',1),'ae':('!cf',1),'e':('zf',4),'ne':('!zf',4),'be':('(cf|zf)',5),'a':('!(cf|zf)',5),'s':('sf',8),'ns':('!sf',8),'p':('pf',16),'np':('!pf',16),'l':('(sf!=of)',10),'ge':('(sf==of)',10),'le':('(zf|(sf!=of))',14),'g':('!(zf|(sf!=of))',14)}
ARITH={'add','sub','cmp','and','or','xor','test','neg'}; SHIFT={'shl','shr','sar','rol','ror','rcl','rcr','shld','shrd'}
def ud(i):
    """flags (use, kill, maydef)"""
    m=i.mnemonic
    if m.startswith('lock '): m=m[5:]
    if m in ARITH or m in('xadd','cmpxchg','sahf','popfd','comiss','ucomiss','comisd','ucomisd','fcomi','fcompi','fucomi','fucompi'): return 0,ALL,ALL
    if m in('adc','sbb'): return 1,ALL,ALL
    if m in('inc','dec'): return 0,ALL&~1,ALL&~1
    if m in('mul','imul'): return 0,ALL,ALL
    if m in SHIFT: return (1 if m in('rcl','rcr') else 0),0,ALL
    if m[0]=='j' and m[1:] in CC: return CC[m[1:]][1],0,0
    if m[:3]=='set' and m[3:] in CC: return CC[m[3:]][1],0,0
    if m[:4]=='cmov' and m[4:] in CC: return CC[m[4:]][1],0,0
    if m in('lahf','pushfd'): return ALL,0,0
    if m=='salc' or m=='cmc': return 1,0,1
    if m in('clc','stc'): return 0,1,1
    if m in('bt','bts','btr','btc'): return 0,1,1
    if m in('bsr','bsf'): return 0,4,4
    if 'cmps' in m and m[:2]!='cm' or 'scas' in m: return 0,0,ALL
    return 0,0,0
class L:
    def __init__(s,f,body): s.f=f; s.b=body; s.bs=set(body); s.o=[]; s.lab=set(); s.unk=set()
    def ea(s,o):
        m=o.mem; p=[]
        if m.segment==X86_REG_FS: p.append('c->fs')
        if m.base: p.append(f'R({RI[ins0.reg_name(m.base)]})')
        if m.index: p.append(f'R({RI[ins0.reg_name(m.index)]})'+(f'*{m.scale}' if m.scale>1 else ''))
        d=m.disp&0xffffffff
        if d or not p: p.append(f'0x{d:x}u')
        return '('+'+'.join(p)+')'
    def rd(s,o,z=None):
        z=z or o.size
        if o.type==X86_OP_IMM: return f'0x{o.imm&((1<<(8*z))-1):x}u'
        if o.type==X86_OP_MEM: return {1:'M8',2:'M16',4:'M32'}[z]+s.ea(o)
        n=ins0.reg_name(o.reg)
        if n in RI: return f'R({RI[n]})'
        if n in R16: return f'(u16)R({R16[n]})'
        if n in RL: return f'(u8)R({RL[n]})'
        if n in RH: return f'(u8)(R({RH[n]})>>8)'
        raise KeyError(n)
    def wr(s,o,v,z=None):
        z=z or o.size
        if o.type==X86_OP_MEM: return {1:'M8',2:'M16',4:'M32'}[z]+s.ea(o)+f'={v};'
        n=ins0.reg_name(o.reg)
        if n in RI: return f'R({RI[n]})={v};'
        if n in R16: return f'S16({R16[n]},{v});'
        if n in RL: return f'S8L({RL[n]},{v});'
        if n in RH: return f'S8H({RH[n]},{v});'
        raise KeyError(n)
    def fl(s,need,z,r='r',cf=None,of=None):
        n=8*z; o=''
        if need&1 and cf is not None: o+=f'cf={cf};'
        if need&2 and of is not None: o+=f'of={of};'
        if need&4: o+=f'zf={r}==0;'
        if need&8: o+=f'sf=({r}>>{n-1})&1;'
        if need&16: o+=f'pf=PAR({r});'
        return o
    # xmm/mmx operand helpers
    def xr(s,o):
        n=ins0.reg_name(o.reg); return (f'c->x[{n[3:]}]',16) if n.startswith('xmm') else (f'c->m[{n[2:]}]',8)
    def xv(s,o,sz=16):
        if o.type==X86_OP_REG: return s.xr(o)[0]
        return {16:'ldx',8:'ldq',4:'ldd'}[sz]+s.ea(o)
    def fs(s,o,d=0):   # scalar float/double source
        if o.type==X86_OP_REG: return s.xr(o)[0]+('.d[0]' if d else '.f[0]')
        return ('MD' if d else 'MF')+s.ea(o)
    def goto(s,a):
        if a in s.bs and a!=s.f or a==s.f and a in s.bs: s.lab.add(a); return f'goto L{a:x};'
        if a in FN: return f'{{f_{a:x}(c);return;}}'
        return f'{{rt_icall(c,0x{a:x}u,0x{a:x}u);return;}}'
    def run(s):
        global ins0
        b=s.b; N={}; suc={}
        for a in b:
            i=dis(a); m=i.mnemonic; g=i.groups; x=[]
            if m in('ret','retf','iretd','hlt','ud2','int3','repz ret'): pass
            elif m=='jmp':
                if i.operands[0].type==X86_OP_IMM: x=[i.operands[0].imm&0xffffffff]
                elif a in TB: x=list(TB[a].values())
            else:
                x=[a+i.size]
                if X86_GRP_JUMP in g: x.append(i.operands[0].imm&0xffffffff)
            suc[a]=[y for y in x if y in s.bs]
        live={a:0 for a in b}; ch=True; info={a:ud(dis(a)) for a in b}; iscall={a:dis(a).mnemonic=='call' for a in b}; outl={}
        while ch:
            ch=False
            for a in reversed(b):
                o=0
                for y in suc[a]: o|=live[y]
                outl[a]=o; u,k,_=info[a]; v=0 if iscall[a] else (o&~k)|u
                if v!=live[a]: live[a]=v; ch=True
        lines=[]
        for j,a in enumerate(b):
            i=ins0=dis(a); t=None; need=outl[a]
            try: t=s.one(i,need)
            except (KeyError,IndexError) as e: t=None
            if t is None: s.unk.add(i.mnemonic); t=f'rt_trap(c,0x{a:x}u,"{i.mnemonic}");'
            m=i.mnemonic
            if m not in('ret','retf','iretd','hlt','ud2','int3','jmp','repz ret'):
                nx=a+i.size
                if j+1>=len(b) or b[j+1]!=nx: t+=s.goto(nx)
            lines.append((a,t))
        return 'void f_%x%s(C*restrict c){u32 cf=0,of=0,zf=0,sf=0,pf=0;(void)cf;(void)of;(void)zf;(void)sf;(void)pf;FH(0x%xu)\n'%(s.f,'_guest' if s.f in OVR else '',s.f)+(f'goto L{s.f:x};\n' if b[0]!=s.f and not s.lab.add(s.f) else '')+'\n'.join((f'L{a:x}:;' if a in s.lab else '')+t for a,t in lines)+'\n}\n'
    def one(s,i,need):
        m=i.mnemonic; o=i.operands; a=i.address
        if m.startswith('lock '):
            m=m[5:]; e=s.ea(o[0])
            if m=='xadd': v=s.rd(o[1]); return f'{{u32 b={v},a=__atomic_fetch_add((u32*)P{e},b,5),r=a+b;{s.wr(o[1],"a")}{s.fl(need,4,cf="r<a",of="((a^r)&(b^r))>>31")}}}'
            if m=='cmpxchg': return f'{{u32 a=R(0),n={s.rd(o[1])};u32 x=a;__atomic_compare_exchange_n((u32*)P{e},&x,n,0,5,5);u32 r=a-x;R(0)=x;{s.fl(need,4,cf="a<x",of="((a^x)&(a^r))>>31")}}}'
            if m in('inc','dec'): k='add' if m=='inc' else 'sub'; return f'{{u32 a=__atomic_fetch_{k}((u32*)P{e},1,5),r=a{"+" if m=="inc" else "-"}1;{s.fl(need&~1,4,of="r==0x80000000u" if m=="inc" else "a==0x80000000u")}}}'
        if m in('nop','wait','prefetchnta','prefetcht0','prefetcht1','prefetcht2','emms','sfence','mfence','lfence','pause','cli','fnclex') : return ';' if m!='fnclex' else 'c->fsw&=0x7f00;'
        if m=='mov': return s.wr(o[0],s.rd(o[1],o[0].size)) if not any(x.type==X86_OP_REG and ins0.reg_name(x.reg) in('es','ds','fs','gs','ss','cs') for x in o[:2]) else (';' if o[0].type==X86_OP_REG and ins0.reg_name(o[0].reg) in('es','ds','fs','gs','ss') else s.wr(o[0],'0x23u'))
        if m=='lea': return s.wr(o[0],s.ea(o[1]))
        if m=='push':
            if o[0].size==2 and (o[0].type!=X86_OP_IMM or 0x66 in i.prefix):
                if o[0].type==X86_OP_REG and ins0.reg_name(o[0].reg) not in R16: return f'PUSH(0x23u);' if 0x66 not in i.prefix else 'R(4)-=2;M16(R(4))=0x23;'
                return f'{{u16 v={s.rd(o[0],2)};R(4)-=2;M16(R(4))=v;}}'
            return f'PUSH({s.rd(o[0],4)});'
        if m=='pop' and o[0].size==2:
            if o[0].type==X86_OP_REG and ins0.reg_name(o[0].reg) not in R16: return f'R(4)+={2 if 0x66 in i.prefix else 4};'
            return f'{{u16 v=M16(R(4));R(4)+=2;{s.wr(o[0],"v")}}}'
        if m=='pushaw': return '{u32 e=R(4);u32 k=e;'+''.join(f'k-=2;M16(k)={"e" if r==4 else f"R({r})"};' for r in range(8))+'R(4)=k;}'
        if m=='popaw': return '{u32 k=R(4);'+''.join((f'S16({r},M16(k));' if r!=4 else '')+'k+=2;' for r in range(7,-1,-1))+'R(4)=k;}'
        if m=='pop': return f'{{u32 v=M32(R(4));R(4)+=4;{s.wr(o[0],"v")}}}'
        if m=='pushal': return '{u32 e=R(4);PUSH(R(0));PUSH(R(1));PUSH(R(2));PUSH(R(3));PUSH(e);PUSH(R(5));PUSH(R(6));PUSH(R(7));}'
        if m=='popal': return '{u32 e=R(4);R(7)=M32(e);R(6)=M32(e+4);R(5)=M32(e+8);R(3)=M32(e+16);R(2)=M32(e+20);R(1)=M32(e+24);R(0)=M32(e+28);R(4)=e+32;}'
        if m=='pushfd': return 'PUSH(0x202u|cf|pf<<2|zf<<6|sf<<7|c->df<<10|of<<11);'
        if m=='popfd': return '{u32 v=M32(R(4));R(4)+=4;cf=v&1;pf=v>>2&1;zf=v>>6&1;sf=v>>7&1;c->df=v>>10&1;of=v>>11&1;}'
        if m=='leave': return 'R(4)=R(5)+4;R(5)=M32(R(4)-4);'
        z=o[0].size if o else 4; T={1:'u8',2:'u16',4:'u32'}.get(z,'u32'); n=8*z; ST_={1:'s8',2:'s16',4:'s32'}.get(z,'s32')
        if m in('add','sub','cmp','and','or','xor','test'):
            x,y=s.rd(o[0]),s.rd(o[1],z); w='' if m in('cmp','test') else s.wr(o[0],'r')
            if m in('xor','sub') and o[0].type==X86_OP_REG and o[1].type==X86_OP_REG and o[0].reg==o[1].reg: return s.wr(o[0],'0u')+''.join(f for k,f in ((1,'cf=0;'),(2,'of=0;'),(4,'zf=1;'),(8,'sf=0;'),(16,'pf=1;')) if need&k)
            if m=='cmp' and need and not need&~5: return '{'+f'{T} a={x},b={y};'+('cf=a<b;' if need&1 else '')+('zf=a==b;' if need&4 else '')+'}'
            op={'add':'+','sub':'-','cmp':'-'}.get(m) or {'and':'&','test':'&','or':'|','xor':'^'}[m]
            if not need and w: return f'{{{T} r={x}{op}({y});{w}}}'
            if not need: return ';'
            if m=='add': cf,of='r<a','(((a^r)&(b^r))>>%d)&1'%(n-1)
            elif m in('sub','cmp'): cf,of='a<b','(((a^b)&(a^r))>>%d)&1'%(n-1)
            else: cf=of='0'
            return f'{{{T} a={x},b={y},r=a{op}b;(void)b;{s.fl(need,z,cf=cf,of=of)}{w}}}'
        if m in('adc','sbb'):
            x,y=s.rd(o[0]),s.rd(o[1],z); p='+' if m=='adc' else '-'
            cf='((u64)a+b+cf)>>%d'%n if m=='adc' else '(u64)a<(u64)b+cf'; of='(((a^r)&(b^r))>>%d)&1'%(n-1) if m=='adc' else '(((a^b)&(a^r))>>%d)&1'%(n-1)
            return f'{{{T} a={x},b={y},r=a{p}b{p}cf;'+(f'u32 k=({cf})&1;' if need&1 else '')+s.fl(need,z,cf='k',of=of)+s.wr(o[0],'r')+'}'
        if m in('inc','dec'): return f'{{{T} r={s.rd(o[0])}{"+" if m=="inc" else "-"}1;{s.fl(need&~1,z,of="r==("+T+")(1u<<%d)"%(n-1) if m=="inc" else "r==("+T+")((1u<<%d)-1)"%(n-1))}{s.wr(o[0],"r")}}}'
        if m=='neg': return f'{{{T} a={s.rd(o[0])},r=0u-a;{s.fl(need,z,cf="a!=0",of="a==("+T+")(1u<<%d)"%(n-1))}{s.wr(o[0],"r")}}}'
        if m=='not': return s.wr(o[0],f'~{s.rd(o[0])}')
        if m in('shl','sal','shr','sar'):
            k=s.rd(o[1],1) if len(o)>1 else '1u'; x=s.rd(o[0])
            con=len(o)<2 or o[1].type==X86_OP_IMM; kk=(1 if len(o)<2 else o[1].imm&31) if con else None
            if kk==0: return ';'
            e={'shl':f'({T})((u32)a<<k)','sal':f'({T})((u32)a<<k)','shr':f'({T})((u32)a>>k)','sar':f'({T})(({ST_})a>>k)'}[m]
            cf={'shl':f'k<={n}?((u32)a>>({n}-k))&1:0','sal':f'k<={n}?((u32)a>>({n}-k))&1:0','shr':'((u32)a>>(k-1))&1','sar':f'(({ST_})a>>(k-1))&1'}[m]; of={'shl':f'((r>>{n-1})&1)^cf','sal':f'((r>>{n-1})&1)^cf','shr':f'(a>>{n-1})&1','sar':'0'}[m]
            nd=need|1 if need&2 and m in('shl','sal') else need
            return f'{{u32 k={kk if con else "("+k+")&31"};{T} a={x},r={e};'+('' if con else 'if(k){')+s.fl(nd,z,cf=cf,of=of)+('' if con else '}')+s.wr(o[0],'r')+'}'
        if m in('rol','ror'):
            k=s.rd(o[1],1) if len(o)>1 else '1u'; l,r_=('<<','>>') if m=='rol' else ('>>','<<')
            return f'{{u32 k=({k})&31;{T} a={s.rd(o[0])},r=a;u32 j=k%{n};if(j)r=({T})(((u32)a{l}j)|((u32)a{r_}({n}-j)));if(k){{cf={"r&1" if m=="rol" else f"(r>>{n-1})&1"};of={f"((r>>{n-1})&1)^cf" if m=="rol" else f"((r>>{n-1})^(r>>{n-2}))&1"};}}{s.wr(o[0],"r")}}}'
        if m in('rcl','rcr'):
            k=s.rd(o[1],1) if len(o)>1 else '1u'
            st=f'u32 t=(r>>{n-1})&1;r=({T})(r<<1|cf);cf=t;' if m=='rcl' else f'u32 t=r&1;r=({T})((u32)r>>1|cf<<{n-1});cf=t;'
            return f'{{u32 k=({k})&31;{T} r={s.rd(o[0])};while(k--){{{st}}}{s.wr(o[0],"r")}}}'
        if m in('shld','shrd') and z==4:
            k=s.rd(o[2],1); e='a<<k|b>>(32-k)' if m=='shld' else 'a>>k|b<<(32-k)'; cf='(a>>(32-k))&1' if m=='shld' else '(a>>(k-1))&1'
            return f'{{u32 k=({k})&31,a={s.rd(o[0])},b={s.rd(o[1])};if(k){{u32 r={e};{s.fl(need,4,cf=cf,of="(a^r)>>31")}{s.wr(o[0],"r")}}}}}'
        if m in('imul','mul'):
            if len(o)>1:
                x,y=(s.rd(o[0]),s.rd(o[1])) if len(o)==2 else (s.rd(o[1]),s.rd(o[2],z))
                return f'{{s64 p=(s64)({ST_})({x})*({ST_})({y});{T} r=({T})p;{s.fl(need,z,cf=f"p!=({ST_})r",of=f"p!=({ST_})r")}{s.wr(o[0],"r")}}}'
            x=s.rd(o[0]); sg=m=='imul'
            if z==4: return f'{{{"s64 p=(s64)(s32)R(0)*(s32)"+x if sg else "u64 p=(u64)R(0)*"+x};u32 r=(u32)p;R(0)=r;R(2)=(u32)((u64)p>>32);{s.fl(need,4,cf="R(2)!="+("(u32)((s32)r>>31)" if sg else "0"),of="R(2)!="+("(u32)((s32)r>>31)" if sg else "0"))}}}'
            if z==1: return f'{{u32 r={"(u16)((s8)R(0)*(s8)"+x+")" if sg else "(u8)R(0)*(u32)"+x};S16(0,r);{s.fl(need,1,r="(u8)r",cf="(r>>8)!=0",of="(r>>8)!=0")}}}'
            if z==2: return f'{{u32 r={"(u32)((s16)R(0)*(s16)"+x+")" if sg else "(u32)(u16)R(0)*(u32)"+x};S16(0,r);S16(2,r>>16);{s.fl(need,2,r="(u16)r",cf="(r>>16)!=0",of="(r>>16)!=0")}}}'
        if m=='div' and z==4: return f'{{u64 a=(u64)R(2)<<32|R(0);u32 d={s.rd(o[0])};if(!d||R(2)>=d)rt_trap(c,0x{a:x}u,"div");else{{R(0)=(u32)(a/d);R(2)=(u32)(a%d);}}}}'
        if m=='idiv' and z==4: return f'{{s64 a=(s64)((u64)R(2)<<32|R(0));s32 d=(s32){s.rd(o[0])};if(!d)rt_trap(c,0x{a:x}u,"idiv");else{{R(0)=(u32)(a/d);R(2)=(u32)(a%d);}}}}'
        if m in('div','idiv') and z==2:
            t='s' if m=='idiv' else 'u'; return f'{{{t}32 a=({t}32)((u32)(u16)R(2)<<16|(u16)R(0)),d=({t}16){s.rd(o[0])};if(!d)rt_trap(c,0x{a:x}u,"div16");else{{S16(0,a/d);S16(2,a%d);}}}}'
        if m in('div','idiv') and z==1:
            t='s' if m=='idiv' else 'u'; return f'{{{t}32 a=({t}16)R(0),d=({t}8){s.rd(o[0])};if(!d)rt_trap(c,0x{a:x}u,"div8");else{{S8L(0,a/d);S8H(0,a%d);}}}}'
        if m=='cdq': return 'R(2)=(u32)((s32)R(0)>>31);'
        if m=='cwde': return 'R(0)=(u32)(s32)(s16)R(0);'
        if m=='cbw': return 'S16(0,(s8)R(0));'
        if m=='cwd': return 'S16(2,(s16)R(0)>>15);'
        if m=='movzx': return s.wr(o[0],f'(u32){s.rd(o[1])}')
        if m=='movsx': return s.wr(o[0],f'(u32)(s32)({"s8" if o[1].size==1 else "s16"}){s.rd(o[1])}')
        if m=='xchg':
            if X86_OP_MEM in(o[0].type,o[1].type) and z==4:
                M_,G=(o[0],o[1]) if o[0].type==X86_OP_MEM else (o[1],o[0]); return f'{{u32 v=__atomic_exchange_n((u32*)P{s.ea(M_)},{s.rd(G)},5);{s.wr(G,"v")}}}'
            return f'{{{T} a={s.rd(o[0])},b={s.rd(o[1])};{s.wr(o[0],"b")}{s.wr(o[1],"a")}}}'
        if m=='bswap': return s.wr(o[0],f'__builtin_bswap32({s.rd(o[0])})')
        if m in('bt','bts','btr') and z==4:
            if o[0].type==X86_OP_MEM: ad=f'({s.ea(o[0])}+4*(u32)((s32)({s.rd(o[1],4)})>>5))'; g=f'M32{ad}'; w=f'M32{ad}=v'
            else: g=s.rd(o[0]); w=s.wr(o[0],'v')
            return f'{{u32 k=({s.rd(o[1],4)})&31,v={g};cf=(v>>k)&1;'+({'bt':'','bts':f'v|=1u<<k;{w};','btr':f'v&=~(1u<<k);{w};'}[m])+'}'
        if m in('bsr','bsf') : return f'{{u32 v={s.rd(o[1])};zf=v==0;if(v){s.wr(o[0],"31-__builtin_clz(v)" if m=="bsr" else "__builtin_ctz(v)")}}}'
        if m[0]=='j' and m[1:] in CC: return f'if({CC[m[1:]][0]}){s.goto(o[0].imm&0xffffffff)}'
        if m=='jecxz': return f'if(!R(1)){s.goto(o[0].imm&0xffffffff)}'
        if m=='loop': return f'if(--R(1)){s.goto(o[0].imm&0xffffffff)}'
        if m[:3]=='set' and m[3:] in CC: return s.wr(o[0],f'({CC[m[3:]][0]})?1:0')
        if m[:4]=='cmov' and m[4:] in CC: return f'if({CC[m[4:]][0]}){{{s.wr(o[0],s.rd(o[1]))}}}'
        if m=='lahf': return 'S8H(0,2|cf|pf<<2|zf<<6|sf<<7);'
        if m=='sahf': return '{u32 v=R(0)>>8;cf=v&1;pf=v>>2&1;zf=v>>6&1;sf=v>>7&1;}'
        if m=='salc': return 'S8L(0,cf?255:0);'
        if m=='clc': return 'cf=0;'
        if m=='stc': return 'cf=1;'
        if m=='cmc': return 'cf=!cf;'
        if m=='cld': return 'c->df=0;'
        if m=='std': return 'c->df=1;'
        if m=='cpuid': return 'rt_cpuid(c);'
        if m=='rdtsc': return '{u64 t=rt_tsc();R(0)=(u32)t;R(2)=(u32)(t>>32);}'
        if m=='xlatb': return 'S8L(0,M8(R(3)+(u8)R(0)));'
        if m in('int3','ud2','hlt','int','bound','in','out','arpl','aam','aaa','daa','insd','outsb','les','iretd','retf','sidt','enter'): return f'rt_trap(c,0x{a:x}u,"{m}");'+('return;' if m in('int3','ud2','hlt','iretd','retf') else '')
        if m=='call':
            nx=a+i.size
            if o[0].type==X86_OP_IMM:
                t=o[0].imm&0xffffffff
                if t in FN: return f'PUSH(0x{nx:x}u);f_{t:x}(c);CK(0x{nx:x}u,0x{a:x}u);'
                return f'PUSH(0x{nx:x}u);rt_icall(c,0x{t:x}u,0x{a:x}u);'
            return f'{{u32 t={s.rd(o[0])};PUSH(0x{nx:x}u);rt_icall(c,t,0x{a:x}u);CK(0x{nx:x}u,0x{a:x}u);}}'
        if m in('ret','repz ret'): return f'c->ret=M32(R(4));R(4)+={4+(o[0].imm if o else 0)};return;'
        if m=='jmp':
            if o[0].type==X86_OP_IMM: return s.goto(o[0].imm&0xffffffff)
            if a in TB:
                idx=f'R({RI[ins0.reg_name(o[0].mem.index)]})'; return f'switch((s32){idx}){{'+''.join(f'case {k}:{s.goto(t)}' for k,t in sorted(TB[a].items()))+f'default:rt_trap(c,0x{a:x}u,"switch");return;}}'
            return f'{{u32 t={s.rd(o[0])};rt_icall(c,t,0x{a:x}u);return;}}'
        # string instructions
        w=m.split()[-1]; rep=m.split()[0] if ' ' in m else ''
        if w[:4] in('movs','stos','lods','cmps','scas') and w[4:] in('b','w','d') and not(o and o[0].type==X86_OP_REG and ins0.reg_name(o[0].reg).startswith('xmm')) and not (w in('movsd','cmpsd') and i.opcode[0]==0x0f):
            q={'b':1,'w':2,'d':4}[w[4:]]; MM={1:'M8',2:'M16',4:'M32'}[q]; tt={1:'u8',2:'u16',4:'u32'}[q]; stp=f'(c->df?-{q}:{q})'; W0={1:'S8L(0,{});',2:'S16(0,{});',4:'R(0)={};'}[q]
            if w[:4]=='movs': return f'rep_movs(c,{q});' if rep else f'{MM}(R(7))={MM}(R(6));R(6)+={stp};R(7)+={stp};'
            if w[:4]=='stos': return f'rep_stos(c,{q});' if rep else f'{MM}(R(7))=({tt})R(0);R(7)+={stp};'
            if w[:4]=='lods' and not rep: return W0.format(f'{MM}(R(6))')+f'R(6)+={stp};'
            A_,B_,adv=(f'{MM}(R(6))',f'{MM}(R(7))',f'R(6)+={stp};R(7)+={stp};') if w[:4]=='cmps' else (f'({tt})R(0)',f'{MM}(R(7))',f'R(7)+={stp};')
            bd=f'{tt} a={A_},b={B_},r=a-b;{adv}{s.fl(need|4,q,cf="a<b",of=f"(((a^b)&(a^r))>>{8*q-1})&1")}'
            if not rep: return '{'+bd+'}'
            return f'while(R(1)){{R(1)--;{bd}if({"!zf" if rep in("repe","repz","rep") else "zf"})break;}}'
        return s.fpu(i,m,o,need) if m[0]=='f' else s.sse(i,m,o,need)
    def fpu(s,i,m,o,need):
        def sti(o): n=ins0.reg_name(o.reg); return int(re.sub(r'\D','',n) or 0)
        mem=o and o[0].type==X86_OP_MEM; A=s.ea(o[0]) if mem else ''; z=o[0].size if o else 0
        FM=lambda:{4:f'(double)MF{A}',8:f'MD{A}',10:f'ld80{A}'}[z]
        if m=='fld': return f'fpush(c,{FM()});' if mem else f'{{double v=ST({sti(o[0])});fpush(c,v);}}'
        if m=='fld1': return 'fpush(c,1.0);'
        if m=='fldz': return 'fpush(c,0.0);'
        k={'fldpi':'3.14159265358979323846','fldl2e':'1.44269504088896340736','fldln2':'0.69314718055994530942','fldlg2':'0.30102999566398119521','fldl2t':'3.32192809488736234787'}
        if m in k: return f'fpush(c,{k[m]});'
        if m in('fst','fstp'):
            pop='fpop(c);' if m=='fstp' else ''
            return ({4:f'MF{A}=(float)ST(0);',8:f'MD{A}=ST(0);',10:f'st80({A},ST(0));'}[z] if mem else f'ST({sti(o[0])})=ST(0);')+pop
        if m=='fild': return f'fpush(c,(double)'+{2:f'(s16)M16{A}',4:f'(s32)M32{A}',8:f'(s64)M64{A}'}[z]+');'
        if m in('fist','fistp'): return {2:f'M16{A}=f2i16(frnd(c,ST(0)));',4:f'M32{A}=f2i32(frnd(c,ST(0)));',8:f'M64{A}=f2i64(frnd(c,ST(0)));'}[z]+('fpop(c);' if m=='fistp' else '')
        op={'fadd':'a+b','fmul':'a*b','fsub':'a-b','fsubr':'b-a','fdiv':'a/b','fdivr':'b/a'}
        if m in op:
            if mem: return f'{{double a=ST(0),b={FM()};ST(0)={op[m]};}}'
            d,e=(0,sti(o[0])) if len(o)==1 else (sti(o[0]),sti(o[1]))
            if len(o)==1 and i.opcode[0]==0xdc: d,e=e,0
            return f'{{double a=ST({d}),b=ST({e});ST({d})={op[m]};}}'
        if m[:2]=='fi' and 'f'+m[2:] in op: return f'{{double a=ST(0),b=(double){"(s16)M16" if z==2 else "(s32)M32"}{A};ST(0)={op["f"+m[2:]]};}}'
        if m[-1]=='p' and m[:-1] in op:
            d=sti(o[0]) if o else 1; return f'{{double a=ST({d}),b=ST(0);ST({d})={op[m[:-1]]};fpop(c);}}'
        if m=='fxch': j=sti(o[-1]) if o else 1; return f'{{double t=ST(0);ST(0)=ST({j});ST({j})=t;}}'
        if m in('fcom','fcomp','fucom','fucomp'): return f'fcmp(c,ST(0),{FM() if mem else "ST(%d)"%(sti(o[-1]) if o else 1)});'+('fpop(c);' if m[-1]=='p' else '')
        if m in('fcompp','fucompp'): return 'fcmp(c,ST(0),ST(1));fpop(c);fpop(c);'
        if m in('ficom','ficomp'): return f'fcmp(c,ST(0),(double){"(s16)M16" if z==2 else "(s32)M32"}{A});'+('fpop(c);' if m[-1]=='p' else '')
        if m=='ftst': return 'fcmp(c,ST(0),0.0);'
        if m in('fcomi','fucomi','fcompi','fucompi','fcomip','fucomip'):
            return f'{{double a=ST(0),b=ST({sti(o[-1])});u32 u=isnan(a)||isnan(b);zf=u||a==b;pf=u;cf=u||a<b;of=sf=0;}}'+('fpop(c);' if 'p' in m[4:] else '')
        one={'fabs':'fabs(ST(0))','fchs':'-ST(0)','fsqrt':'sqrt(ST(0))','fsin':'sin(ST(0))','fcos':'cos(ST(0))','frndint':'frnd(c,ST(0))','f2xm1':'exp2(ST(0))-1.0'}
        if m in one: return f'ST(0)={one[m]};'+('c->fsw&=~0x400;' if m in('fsin','fcos') else '')
        if m=='fsincos': return '{double v=ST(0);ST(0)=sin(v);fpush(c,cos(v));}c->fsw&=~0x400;'
        if m=='fptan': return 'ST(0)=tan(ST(0));fpush(c,1.0);c->fsw&=~0x400;'
        if m=='fpatan': return '{double x=fpop(c);ST(0)=atan2(ST(0),x);}'
        if m=='fyl2x': return '{double x=fpop(c);ST(0)=ST(0)*log2(x);}'
        if m=='fscale': return 'ST(0)=ldexp(ST(0),(int)trunc(ST(1)));'
        if m in('fprem','fprem1'): return f'{{double a=ST(0),b=ST(1);double r={"fmod" if m=="fprem" else "remainder"}(a,b);u32 q=(u32)(s64)fmod(trunc((a-r)/b),8.0);ST(0)=r;c->fsw&=~0x4700;c->fsw|=((q>>2&1)<<8)|((q&1)<<9)|((q>>1&1)<<14);}}'
        if m=='fxam': return '{double v=ST(0);c->fsw&=~0x4700;if(signbit(v))c->fsw|=0x200;c->fsw|=isnan(v)?0x100:isinf(v)?0x500:v==0?0x4000:0x400;}'
        if m=='fldcw': return f'c->fcw=M16{A};'
        if m=='fnstcw': return f'M16{A}=c->fcw;'
        if m=='fnstsw': return f'M16{A}=fstsw(c);' if mem else 'S16(0,fstsw(c));'
        if m=='ffree': return ';'
        if m=='fninit': return 'c->fcw=0x37f;c->fsw=0;c->top=0;'
        if m=='fnstenv': return f'{{u32 e={A};M32(e)=c->fcw|0xffff0000u;M32(e+4)=fstsw(c)|0xffff0000u;M32(e+8)=0xffffffffu;M32(e+12)=0;M32(e+16)=0;M32(e+20)=0;M32(e+24)=0;}}'
        if m=='fldenv': return f'{{u32 e={A};c->fcw=M16(e);u16 w=M16(e+4);c->fsw=w;c->top=w>>11&7;}}'
        return None
    def sse(s,i,m,o,need):
        if not o: return None
        if m in('ldmxcsr','stmxcsr'): return f'c->mxcsr=M32{s.ea(o[0])};' if m[0]=='l' else f'M32{s.ea(o[0])}=c->mxcsr;'
        reg0=o[0].type==X86_OP_REG; D=s.xr(o[0])[0] if reg0 and ins0.reg_name(o[0].reg)[:1] in 'xm' and 'mm' in ins0.reg_name(o[0].reg) else None; n=s.xr(o[0])[1] if D else 16
        r1=len(o)>1 and o[1].type==X86_OP_REG
        if m in('movaps','movups','movapd','movupd','movdqa','movdqu'): return f'{D}={s.xv(o[1])};' if reg0 else f'stx({s.ea(o[0])},{s.xv(o[1])});'
        if m in('movss','movsd'):
            q,M_=('u','M32') if m=='movss' else ('q','M64')
            if not reg0: return f'{M_}{s.ea(o[0])}={s.xv(o[1])}.{q}[0];'
            return f'{D}.{q}[0]={s.xv(o[1])}.{q}[0];' if r1 else f'{D}={"ldd" if q=="u" else "ldq"}{s.ea(o[1])};'
        if m=='movd':
            if D: return (f'{{X t;t.q[1]=0;t.q[0]={s.rd(o[1],4)};{D}=t;}}')
            return s.wr(o[0],f'{s.xr(o[1])[0]}.u[0]',4)
        if m=='movq':
            if not reg0: return f'M64{s.ea(o[0])}={s.xr(o[1])[0]}.q[0];'
            return f'{{X t;t.q[1]=0;t.q[0]={s.xr(o[1])[0]+".q[0]" if r1 else "M64"+s.ea(o[1])};{D}=t;}}'
        if m in('movlps','movlpd','movhps','movhpd'):
            h=1 if m[3]=='h' else 0; return f'{D}.q[{h}]=M64{s.ea(o[1])};' if reg0 else f'M64{s.ea(o[0])}={s.xr(o[1])[0]}.q[{h}];'
        if m=='movhlps': return f'{D}.q[0]={s.xv(o[1])}.q[1];'
        if m=='movlhps': return f'{D}.q[1]={s.xv(o[1])}.q[0];'
        if m in('movntps','movntdq','movntpd'): return f'stx({s.ea(o[0])},{s.xv(o[1])});'
        if m=='movntq': return f'M64{s.ea(o[0])}={s.xv(o[1])}.q[0];'
        op={'add':'a+b','sub':'a-b','mul':'a*b','div':'a/b','min':'FMIN(a,b)','max':'FMAX(a,b)'}
        if m[:3] in op and m[3:] in('ss','sd','ps','pd'):
            d=m[4]=='d'; t,fd=('double','d') if d else('float','f')
            if m[3]=='s': return f'{{{t} a={D}.{fd}[0],b={s.fs(o[1],d)};{D}.{fd}[0]={op[m[:3]]};}}'
            return f'{{X q={s.xv(o[1])};for(int i=0;i<{2 if d else 4};i++){{{t} a={D}.{fd}[i],b=q.{fd}[i];{D}.{fd}[i]={op[m[:3]]};}}}}'
        un={'sqrt':('sqrtf(b)','sqrt(b)'),'rcp':('1.0f/b','0'),'rsqrt':('1.0f/sqrtf(b)','0')}
        for k,(e,e2) in un.items():
            if m in(k+'ss',k+'sd',k+'ps',k+'pd'):
                d=m[-1]=='d'; t,fd=('double','d') if d else('float','f'); ex=e2 if d else e
                if m[-2]=='s': return f'{{{t} b={s.fs(o[1],d)};{D}.{fd}[0]={ex};}}'
                return f'{{X q={s.xv(o[1])};for(int i=0;i<{2 if d else 4};i++){{{t} b=q.{fd}[i];{D}.{fd}[i]={ex};}}}}'
        lg={'andps':'v_pand','andpd':'v_pand','orps':'v_por','orpd':'v_por','xorps':'v_pxor','xorpd':'v_pxor','andnps':'v_pandn','andnpd':'v_pandn'}
        if m in lg:
            if m[:3]=='xor' and r1 and o[0].reg==o[1].reg: return f'{D}.q[0]={D}.q[1]=0;'
            return f'{D}={lg[m]}({D},{s.xv(o[1])},16);'
        if m in('comiss','ucomiss','comisd','ucomisd'):
            d=m[-1]=='d'; t='double' if d else 'float'; return f'{{{t} a={s.fs(o[0],d)},b={s.fs(o[1],d)};u32 u=isnan(a)||isnan(b);'+''.join(f for k,f in((4,'zf=u||a==b;'),(16,'pf=u;'),(1,'cf=u||a<b;'),(2,'of=0;'),(8,'sf=0;')) if need&k)+'}'
        G=lambda:s.rd(o[1],4)
        if m=='cvtsi2ss': return f'{D}.f[0]=(float)(s32){G()};'
        if m=='cvtsi2sd': return f'{D}.d[0]=(double)(s32){G()};'
        if m=='cvtss2sd': return f'{D}.d[0]=(double){s.fs(o[1])};'
        if m=='cvtsd2ss': return f'{D}.f[0]=(float){s.fs(o[1],1)};'
        if m in('cvttss2si','cvttsd2si'): return s.wr(o[0],f'cvtt({s.fs(o[1],m[5]=="d")})')
        if m in('cvtss2si','cvtsd2si'): return s.wr(o[0],f'cvtr(c,{s.fs(o[1],m[4]=="d")})')
        if m=='cvtpi2ps': return f'{{X q={s.xv(o[1],8)};{D}.f[0]=(float)q.i[0];{D}.f[1]=(float)q.i[1];}}'
        if m in('cvttps2pi','cvtps2pi'): return f'{{X q={s.xv(o[1],8)};{D}.u[0]={"cvtt(" if m[3]=="t" else "cvtr(c,"}q.f[0]);{D}.u[1]={"cvtt(" if m[3]=="t" else "cvtr(c,"}q.f[1]);}}'
        if m=='cvtdq2pd': return f'{{X q={s.xv(o[1],8)};{D}.d[0]=q.i[0];{D}.d[1]=q.i[1];}}'
        if m=='cvtdq2ps': return f'{{X q={s.xv(o[1])};for(int i=0;i<4;i++){D}.f[i]=(float)q.i[i];}}'
        if m=='cvttps2dq': return f'{{X q={s.xv(o[1])};for(int i=0;i<4;i++){D}.u[i]=cvtt(q.f[i]);}}'
        if m=='cvtps2pd': return f'{{X q={s.xv(o[1],8)};{D}.d[0]=q.f[0];{D}.d[1]=q.f[1];}}'
        if m=='cvtpd2ps': return f'{{X q={s.xv(o[1])};{D}.f[0]=(float)q.d[0];{D}.f[1]=(float)q.d[1];{D}.q[1]=0;}}'
        mm=re.fullmatch(r'cmp(eq|lt|le|unord|neq|nlt|nle|ord)?(ss|sd|ps|pd)',m)
        if mm:
            k='eq lt le unord neq nlt nle ord'.split().index(mm[1]) if mm[1] else o[2].imm&7; d=mm[2][1]=='d'; fd,q,N=('d','q',2) if d else('f','u',4); on='~0ull' if d else '~0u'
            if mm[2][0]=='s': return f'{D}.{q}[0]=fcc({D}.{fd}[0],{s.fs(o[1],d)},{k})?{on}:0;'
            return f'{{X q={s.xv(o[1])};for(int i=0;i<{N};i++){D}.{q}[i]=fcc({D}.{fd}[i],q.{fd}[i],{k})?{on}:0;}}'
        if m in('shufps','shufpd'): return f'{D}=v_{m}({D},{s.xv(o[1])},{o[2].imm&255});'
        if m in('unpcklps','unpckhps','unpcklpd','unpckhpd'): return f'{D}=v_{ {"unpcklps":"punpckldq","unpckhps":"punpckhdq","unpcklpd":"punpcklqdq","unpckhpd":"punpckhqdq"}[m]}({D},{s.xv(o[1])},16);'
        if m=='movmskps': return s.wr(o[0],'('+'|'.join(f'({s.xr(o[1])[0]}.u[{k}]>>31)<<{k}' for k in range(4))+')')
        if m=='movmskpd': return s.wr(o[0],f'(u32)(({s.xr(o[1])[0]}.q[0]>>63)|({s.xr(o[1])[0]}.q[1]>>63)<<1)')
        if m=='pmovmskb': return s.wr(o[0],f'v_pmovmskb({s.xr(o[1])[0]},{s.xr(o[1])[1]})')
        if m=='pextrw': return s.wr(o[0],f'{s.xr(o[1])[0]}.w[{o[2].imm&(7 if s.xr(o[1])[1]==16 else 3)}]')
        if m=='pinsrw': return f'{D}.w[{o[2].imm&(7 if n==16 else 3)}]=(u16){s.rd(o[1])if not r1 else s.rd(o[1],4)};'
        if m=='pshufd': return f'{D}=v_pshufd({s.xv(o[1])},{o[2].imm&255});'
        if m=='pshufw': return f'{D}=v_pshufw({s.xv(o[1],8)},{o[2].imm&255});'
        if m in('pslldq','psrldq'):
            k=min(o[1].imm&255,16); return f'{{X t={D};memset(&{D},0,16);'+(f'memcpy({D}.b+{k},t.b,{16-k});' if m=='pslldq' else f'memcpy({D}.b,t.b+{k},{16-k});')+'}'
        if m in('psrlw','psllw','psrld','pslld','psrlq','psllq','psraw','psrad'): return f'{D}=v_{m}({D},{str(o[1].imm&255) if o[1].type==X86_OP_IMM else s.xv(o[1],n)+".q[0]"},{n});'
        if m in PK: 
            if m=='pxor' and r1 and o[0].reg==o[1].reg: return f'{D}.q[0]=0;'+(f'{D}.q[1]=0;' if n==16 else '')
            return f'{D}=v_{m}({D},{s.xv(o[1],n)},{n});'
        return None
PK=set(re.findall(r'\bv_(p\w+)',open('rt/cpu.h').read()))
OVR=set()
def main(nf=48 if MOD=='exe' else 6):
    import collections; unk=collections.Counter(); fs=sorted(FN); sz={f:len(D['body'][f]) for f in fs}; tot=sum(sz.values()); per=tot/nf; k=0;acc=0; out=None; files=0
    open(f'gen/{PRE}funcs.h','w').write('#pragma once\n#include "../rt/cpu.h"\n'+'\n'.join(f'void f_{f:x}(C*restrict c);' for f in fs))
    for f in fs:
        if out is None or acc>=per*files:
            if out: out.close()
            out=open(f'gen/{PRE}g{files:02d}.c','w'); out.write(f'#include "{PRE}funcs.h"\n'); files+=1
        l=L(f,D['body'][f]); 
        try: out.write(l.run())
        except Exception: print('at',hex(f)); raise
        for u in l.unk: unk[u]+=1
        acc+=sz[f]
    out.close()
    open(f'gen/{PRE}table.c','w').write(f'#include "{PRE}funcs.h"\nconst struct{{u32 a;F f;}}{PRE}g_funcs[]={{'+',\n'.join(f'{{0x{f:x}u,f_{f:x}}}' for f in fs)+f'}};\nconst int {PRE}g_nfuncs='+str(len(fs))+f';\nconst u32 {PRE}g_text0=0x{T0:x}u,{PRE}g_text1=0x{T1:x}u,{PRE}g_entry=0x{D["entry"]:x}u;\n')
    print('functions',len(fs),'instructions',tot,'files',files,'unhandled',dict(unk))
if __name__=='__main__': main()
