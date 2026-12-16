import sys,os,struct,zlib,hashlib,zipfile
from cryptography.hazmat.primitives.asymmetric import padding
from cryptography.hazmat.primitives import hashes,serialization as ser
# usage: mkapk.py OUT [game file relative paths...]
out_p=sys.argv[1]; files=sys.argv[2:]; G='run/game/'
B=zipfile.ZipFile('pkg/base.apk'); ent=[(i.filename,B.read(i.filename),i.filename!='resources.arsc') for i in B.infolist()]
for n,p in [('libmain.so','build/apk/lib/arm64-v8a/libmain.so'),('libdxvk_d3d9.so','build/dxvkn/src/d3d9/libdxvk_d3d9.so'),('libSDL2.so','build/n/libSDL2.so'),('libadreno.so','build/n/libadreno.so'),('libhook_impl.so','build/n/libhook_impl.so'),('libmain_hook.so','build/n/libmain_hook.so')]:
    s='/tmp/'+n; assert os.system(f'android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip -o {s} {p}')==0; ent.append(('lib/arm64-v8a/'+n,open(s,'rb').read(),True))
def data(f):
    d=open(G+f,'rb').read()
    if f=='settings.blk': d=d.replace(b'turn_x_nonlin:r=3',b'turn_x_nonlin:r=1').replace(b'turn_y_nonlin:r=3',b'turn_y_nonlin:r=1')
    return d
ent.append(('assets/files.txt',''.join(f'{len(data(f))} {f}\n' for f in files).encode(),False))
for f in files: ent.append(('assets/game/'+f,data(f),f.endswith(('.exe','fonts.720.bin'))))
VIDEOS=os.environ.get('VIDEOS')
if VIDEOS:
    for f in sorted(os.listdir(VIDEOS)): ent.append(('assets/video/'+f,open(VIDEOS+'/'+f,'rb').read(),False))
ent.append(('assets/launcher.bin',open('run/launcher.bin','rb').read(),True))
out=bytearray();cd=bytearray()
for f,d,c in ent:
    fn=f.encode(); crc=zlib.crc32(d); m=0;z=d
    if c: k=zlib.compressobj(9,8,-15); z=k.compress(d)+k.flush(); m=8
    ex=b''
    if not m: base=len(out)+30+len(fn)+6; ex=struct.pack('<HHH',0xd935,2+(-base%4),4)+b'\0'*(-base%4)
    hd=struct.pack('<HHHHHIII',20,0x800,m,0,0x5a21,crc,len(z),len(d)); cd+=b'PK\1\2'+struct.pack('<H',20)+hd+struct.pack('<HHHHHII',len(fn),0,0,0,0,0,len(out))+fn; out+=b'PK\3\4'+hd+struct.pack('<HH',len(fn),len(ex))+fn+ex+z
eocd=lambda off:b'PK\5\6'+struct.pack('<HHHHIIH',0,0,len(ent),len(ent),len(cd),off,0)
K=os.environ['KEYDIR']+'/'; k=ser.load_pem_private_key(open(K+'key.pem','rb').read(),None); cert=open(K+'cert.der','rb').read()
def digest(parts):
    ds=[]
    for p in parts:
        for i in range(0,len(p),1<<20): c=bytes(p[i:i+(1<<20)]); ds.append(hashlib.sha256(b'\xa5'+struct.pack('<I',len(c))+c).digest())
    return hashlib.sha256(b'\x5a'+struct.pack('<I',len(ds))+b''.join(ds)).digest()
L=lambda x:struct.pack('<I',len(x))+x
A=0x0103; sd=L(L(struct.pack('<I',A)+L(digest([out,cd,eocd(len(out))]))))+L(L(cert))+L(b'')
sig=k.sign(sd,padding.PKCS1v15(),hashes.SHA256()); pub=k.public_key().public_bytes(ser.Encoding.DER,ser.PublicFormat.SubjectPublicKeyInfo)
v2=L(L(L(sd)+L(L(struct.pack('<I',A)+L(sig)))+L(pub))); pair=struct.pack('<QI',4+len(v2),0x7109871a)+v2
blen=len(pair)+24; pad=-(len(out)+8+blen)%4096
if pad and pad<12: pad+=4096
if pad: pair+=struct.pack('<QI',pad-8,0x42726577)+b'\0'*(pad-12); blen+=pad
blk=struct.pack('<Q',blen)+pair+struct.pack('<Q',blen)+b'APK Sig Block 42'
open(out_p,'wb').write(bytes(out)+blk+bytes(cd)+eocd(len(out)+len(blk))); print(out_p,os.path.getsize(out_p)>>20,'MB',len(ent),'entries')
