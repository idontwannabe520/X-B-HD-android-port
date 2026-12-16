import subprocess,bisect,collections,sys,re
M=[];S=[]
for l in open('/tmp/prof.txt'):
    if l[0]=='M':
        p=l[2:].split()
        if 'x' in p[1]: a,b=[int(x,16) for x in p[0].split('-')]; M.append((a,b,int(p[2],16),p[5] if len(p)>5 else '?'))
    else: _,t,p,q=l.split(); S.append((int(t),int(p,16),int(q,16)))
sy={}
def syms(f):
    if f in sy: return sy[f]
    r=[]
    for o in ([],['-D']):
        try:
            for l in subprocess.run(['nm','-C',*o,f],capture_output=True,text=True,errors='replace').stdout.splitlines():
                q=l.split(' ',2)
                if len(q)==3 and q[0] and q[1] in 'tTwW': r.append((int(q[0],16),q[2]))
        except Exception as e: print('ERR',f,e)
    sy[f]=sorted(r); return sy[f]
C=collections.Counter();T=collections.Counter()
base={}
for l in open('/tmp/prof.txt'):
    if l[0]!='M': continue
    p=l[2:].split()
    if len(p)>5: base.setdefault(p[5],int(p[0].split('-')[0],16))
def look(p):
    for a,b,o,f in M:
        if a<=p<b:
            s=syms(f); off=p-base.get(f,a); i=bisect.bisect(s,(off,chr(1114111)))-1
            return f.split('/')[-1],(s[i][1][:60] if i>=0 else '?')
    return '?','?'
for t,p,ra in S:
    for a,b,o,f in M:
        if a<=p<b:
            s=syms(f); off=p-base.get(f,a); i=bisect.bisect(s,(off,chr(1114111)))-1; n=(s[i][1][:60] if i>=0 else '?')
            if 'libc.so' in f: n=hex(off&~0xff)+' < '+' '.join(look(ra))
            C[(t,f.split('/')[-1],n)]+=1; T[t]+=1; break
    else: T[t]+=1
print('threads',T.most_common(8),len(S))
for (t,f,n),c in C.most_common(int(sys.argv[1]) if len(sys.argv)>1 else 40): print(f'{c/len(S)*100:5.1f}% {t} {f} {n}')
