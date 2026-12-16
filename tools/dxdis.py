import sys,struct
N={0:'nop',1:'mov',2:'add',3:'sub',4:'mad',5:'mul',6:'rcp',7:'rsq',8:'dp3',9:'dp4',10:'min',11:'max',12:'slt',13:'sge',14:'exp',15:'log',16:'lit',18:'lrp',19:'frc',20:'m4x4',21:'m4x3',23:'m3x3',31:'dcl',32:'pow',33:'crs',35:'abs',36:'nrm',37:'sincos',40:'if',41:'ifc',42:'else',43:'endif',46:'mova',65:'texkill',66:'texld',81:'def',88:'cmp',90:'dp2add',91:'dsx',92:'dsy',93:'texldd',95:'texldl',0xffff:'end'}
R={0:'r',1:'v',2:'c',3:'t',4:'oR',5:'oD',6:'o',7:'i',8:'oC',9:'oDepth',10:'s',17:'vMisc'}
def reg(t): return R.get(((t>>28)&7)|((t>>8)&0x18),'?')+str(t&0x7ff)
def src(t):
    s=''.join('xyzw'[(t>>(16+2*i))&3] for i in range(4)); m=(t>>24)&15; r=reg(t)+('' if s=='xyzw' else '.'+s); return {0:r,1:'-'+r,11:'|'+r+'|',12:'-|'+r+'|'}.get(m,f'mod{m}({r})')
w=struct.unpack('<%dI'%(len(open(sys.argv[1],'rb').read())//4),open(sys.argv[1],'rb').read()); print(hex(w[0])); i=1
while i<len(w):
    t=w[i]; op=t&0xffff
    if op==0xfffe: i+=1+((t>>16)&0x7fff); continue
    if op==0xffff: break
    n=(t>>24)&15; a=w[i+1:i+1+n]; i+=1+n; c=(t>>16)&0xff
    if op==81: print('def',reg(a[0]),struct.unpack('<4f',struct.pack('<4I',*a[1:]))); continue
    if op==31: print('dcl',hex(a[0]),reg(a[1]),'.'+''.join('xyzw'[k] for k in range(4) if a[1]>>(16+k)&1)); continue
    if not a: print(N.get(op,op)); continue
    d=reg(a[0])+'.'+''.join('xyzw'[k] for k in range(4) if a[0]>>(16+k)&1); f=(a[0]>>20)&15
    print(N.get(op,op)+({1:'p',2:'b'}.get(c,'') if op==66 else f'[{c}]' if c else '')+('_sat' if f&1 else '')+('_pp' if f&2 else ''),d,*[src(x) for x in a[1:]],sep='  ')
