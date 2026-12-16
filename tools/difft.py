import ctypes,mmap,struct,random,sys,pickle,collections,math; sys.path.insert(0,'tools'); import pefile,signal
from unicorn import *; from unicorn.x86_const import *
pe=pefile.PE('game/xblades.exe'); img=bytearray(pe.get_memory_mapped_image()); B=0x400000; N=(pe.OPTIONAL_HEADER.SizeOfImage+0xfff)&~0xfff; img=bytes(img[:N].ljust(N,b'\0'))
SC=0x20000000;SS=0x40000;SK=0x30000000;KS=0x40000; DA=0x743000; DO=DA-B
import subprocess,os
TOT=N+SS+KS+0x1000; open('/dev/shm/xb','wb').truncate(TOT); fh=open('/dev/shm/xb','r+b'); MM=mmap.mmap(fh.fileno(),TOT); OF={B:0,SC:N,SK:N+SS,0x40000000:N+SS+KS}
MM[0:N]=img
class CC(ctypes.Structure): _fields_=[('r',ctypes.c_uint32*8),('fs',ctypes.c_uint32),('df',ctypes.c_uint32),('st',ctypes.c_double*8),('top',ctypes.c_uint32),('fcw',ctypes.c_uint16),('fsw',ctypes.c_uint16),('mxcsr',ctypes.c_uint32),('ret',ctypes.c_uint32),('x',ctypes.c_uint32*32),('m',ctypes.c_uint32*32),('host',ctypes.c_void_p)]
HOST=sys.argv[2].split() if len(sys.argv)>2 else ['build/t/tmain']
def start():
    global pr; pr=subprocess.Popen(HOST+['/dev/shm/xb',hex(N)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,bufsize=0); assert int(pr.stdout.readline())==ctypes.sizeof(CC),ctypes.sizeof(CC)
start(); CO=N+SS+KS
def run(f):
    pr.stdin.write(struct.pack('<I',f)); r=b''
    while len(r)<128:
        q=pr.stdout.read(128-len(r))
        if not q: start(); return b'crash'
        r+=q
    return r.rstrip(b'\0')
D=pickle.load(open('gen/disc.pkl','rb')); F=D['funcs']; rnd=random.Random(7)
def mkscr():
    w=[]
    for k in range(SS//4):
        t=rnd.random()
        if t<.45: w.append(struct.unpack('<I',struct.pack('<f',rnd.choice([0,1,-1,.5,rnd.uniform(-9,9),rnd.uniform(-2,2)])))[0])
        elif t<.7: w.append(rnd.randrange(0,20))
        elif t<.95: w.append(SC+(rnd.randrange(0,SS-0x2000)&~15))
        else: w.append(0)
    return struct.pack(f'<{len(w)}I',*w)
scr=[mkscr() for _ in range(3)]
RG=[UC_X86_REG_EAX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ESP,UC_X86_REG_EBP,UC_X86_REG_ESI,UC_X86_REG_EDI]; XM=[getattr(sys.modules['unicorn.x86_const'],f'UC_X86_REG_XMM{i}') for i in range(8)]
u=Uc(UC_ARCH_X86,UC_MODE_32); u.mem_map(B,N); u.mem_map(SC,SS); u.mem_map(SK,KS); u.mem_map(0x50000000,0x1000); u.mem_write(B,img)
fl=lambda v:struct.unpack('<f',struct.pack('<I',v))[0]
def near(a,b):
    if a==b: return True
    x,y=fl(a),fl(b)
    if math.isnan(x) and math.isnan(y): return True
    return not(math.isnan(x) or math.isnan(y) or math.isinf(x) or math.isinf(y)) and abs(x-y)<=1e-5*max(abs(x),abs(y),1e-3)
SKP=[];st=collections.Counter(); fails=[]; dirty=True; step=int(sys.argv[1]) if len(sys.argv)>1 else 1
BS=0x7a2000+0x31800-B; bs=bytearray(img); r2=random.Random(3)
for k in range(BS,0xa16000-B,4): struct.pack_into('<I',bs,k,r2.choice([SC+(r2.randrange(0,SS-0x2000)&~15)]*6+[0,1,0x3f800000]))
img2=bytes(bs); data0=img2[DO:]; MM[0:N]=img2; u.mem_write(B,img2); FS=SK+0x1000; u.mem_map(0,0x1000); CTX=u.context_save()
for n,f in enumerate(F[::step]):
    S=scr[n%3]; ok=False
    u.context_restore(CTX); u.mem_write(0,b'\xff\xff\xff\xff'+bytes(0xffc)); u.mem_write(SC,S); sk=bytearray(KS); sp=SK+KS-0x2000
    struct.pack_into('<I',sk,KS-0x2000,0x50000000)
    for k in range(1,16): struct.pack_into('<I',sk,KS-0x2000+4*k,(SC+0x1000+0x400*k) if k%3 else rnd.randrange(0,9))
    struct.pack_into('<I',sk,0x1000,0xffffffff); u.mem_write(SK,bytes(sk)); rv=[rnd.randrange(0,50),SC+0x100,SC+0x8000,SC+0x9000,sp,SC+0xa000,SC+0xb000,SC+0xc000]
    for r,v in zip(RG,rv): u.reg_write(r,v)
    for k,x in enumerate(XM): u.reg_write(x,k+1)
    u.reg_write(UC_X86_REG_FPCW,0x27f); u.reg_write(UC_X86_REG_FPSW,0); u.reg_write(UC_X86_REG_FPTAG,0xffff); u.reg_write(UC_X86_REG_EFLAGS,2); u.reg_write(UC_X86_REG_MXCSR,0x1f80)
    err=None
    try: u.emu_start(f,0x50000000,0,40000)
    except UcError as e: err=e
    ud=bytes(u.mem_read(DA,N-DO)); 
    if ud!=data0: u.mem_write(DA,data0)
    if err or u.reg_read(UC_X86_REG_EIP)!=0x50000000: st['skip '+(str(err)[:44] if err else 'limit')]+=1; SKP.append((hex(f),str(err),hex(u.reg_read(UC_X86_REG_EIP)))); continue
    us=bytes(u.mem_read(SC,SS)); ur=[u.reg_read(r) for r in RG]; ux=[u.reg_read(x) for x in XM]
    c=CC(); 
    for k,v in enumerate(rv): c.r[k]=v
    for k in range(8): c.x[4*k]=k+1
    c.fs=FS; c.fcw=0x27f; c.mxcsr=0x1f80; MM[N:N+SS]=S; MM[N+SS:N+SS+KS]=bytes(sk); MM[DO:N]=data0; MM[CO:CO+ctypes.sizeof(CC)]=bytes(c)
    w=run(f); c=CC.from_buffer_copy(MM[CO:CO+ctypes.sizeof(CC)])
    if w==b'signal 11' : st['skip null access']+=1; continue
    if w: st['C side: '+w.decode().split()[0]]+=1; fails.append((hex(f),w.decode())); continue
    bad=[]
    for k,nm in((0,'eax'),(3,'ebx'),(4,'esp'),(5,'ebp'),(6,'esi'),(7,'edi')):
        if c.r[k]!=ur[k] and not(k==0 and near(c.r[0],ur[0])): bad.append(f'{nm} {ur[k]:x}!={c.r[k]:x}')
    cs=MM[N:N+SS]; cd=MM[DO:N]
    for nm,a,b in(('mem',us,cs),('data',ud,cd)):
        if a!=b:
            A=struct.unpack(f'<{len(a)//4}I',a);Bq=struct.unpack(f'<{len(a)//4}I',b); q=[k for k in range(len(A)) if A[k]!=Bq[k] and not near(A[k],Bq[k])]
            if q: bad.append(f'{nm}+{4*q[0]:x} {A[q[0]]:x}!={Bq[q[0]]:x} n={len(q)}')
    if not near(ux[0]&0xffffffff,c.x[0]): bad.append(f'xmm0 {ux[0]&0xffffffff:x}!={c.x[0]:x}')
    if bad: st['MISMATCH']+=1; fails.append((hex(f),bad))
    else: st['match']+=1
print(dict(st)); pickle.dump(fails,open('gen/fails.pkl','wb'))
k=collections.Counter(str(x[1])[:22] for x in fails); print(k.most_common(15)); [print(x) for x in fails[:25]]
print(SKP[:14])
