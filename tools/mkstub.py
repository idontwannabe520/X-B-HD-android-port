# mkstub.py ORIG.ogg BLACK.ogg OUT.ogg : copy of an Ogg/Theora file whose pictures are replaced by one black key frame
# plus empty "repeat" packets. Time stamps, packet count and all other streams stay as they are.
import sys,struct,mmap
T=[0]*256
for i in range(256):
    r=i<<24
    for _ in range(8): r=((r<<1)^0x04c11db7 if r&0x80000000 else r<<1)&0xffffffff
    T[i]=r
def crc(b):
    c=0
    for x in b: c=((c<<8)&0xffffffff)^T[(c>>24)^x]
    return c
def pages(d):
    o=0;n=len(d)
    while o<n:
        assert d[o:o+4]==b'OggS',o
        fl=d[o+5];gp,sn,sq=struct.unpack_from('<qII',d,o+6);ns=d[o+26];seg=d[o+27:o+27+ns];L=sum(seg);h=27+ns
        yield fl,gp,sn,seg,d[o+h:o+h+L],d[o:o+h+L]; o+=h+L
def packets(d,serial=None):
    cur=b'';out=[]
    for fl,gp,sn,seg,body,_ in pages(d):
        if serial is None and fl&2 and body[:7]==b'\x80theora': serial=sn
        if sn!=serial: continue
        p=0
        for s in seg:
            cur+=body[p:p+s];p+=s
            if s<255: out.append(cur);cur=b''
        if len(out)>=4: break
    return out
def shift(ih): return (struct.unpack('>H',ih[40:42])[0]>>5)&31
bl=packets(open(sys.argv[2],'rb').read()); H=bl[:3];KEY=bl[3]; assert not KEY[0]&0xc0
f=open(sys.argv[1],'rb');d=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
orig=packets(d);sh0=shift(orig[0]);sh1=shift(H[0]);v0=orig[0][7:10];v1=H[0][7:10];adj=(1 if v1>=b'\3\2\1' else 0)-(1 if v0>=b'\3\2\1' else 0)
ser=None;seq=0;np=0;lastkey=None;tot=0;out=open(sys.argv[3],'wb');first=b'';cont=False;newp=True
for fl,gp,sn,seg,body,raw in pages(d):
    if ser is None and fl&2 and body[:7]==b'\x80theora': ser=sn
    if sn!=ser: out.write(raw);continue
    p=0;data=b'';lac=[];start=p
    for s in seg:
        if newp and s: first=body[p:p+1];
        elif newp: first=b''
        newp=s<255;p+=s
        if s<255:
            if np<3: q=H[np]
            else:
                q=KEY if first and not first[0]&0x40 else b''; tot+=1
            np+=1; lac+=[255]*(len(q)//255)+[len(q)%255]; data+=q
    if not lac and not fl&4: continue
    if gp<=0: g=gp
    else:
        kf,df=gp>>sh0,gp&((1<<sh0)-1); g=((kf+(adj if kf else 0))<<sh1)|df
    assert len(lac)<=255
    h=b'OggS\0'+bytes([fl&6])+struct.pack('<qIII',g,ser,seq,0)+bytes([len(lac)])+bytes(lac); seq+=1
    pg=h+data; c=crc(pg); out.write(pg[:22]+struct.pack('<I',c)+pg[26:])
print(sys.argv[3],'frames',tot,'shift',sh0,sh1,'ver',tuple(v0),tuple(v1),'size',out.tell())
