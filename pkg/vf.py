# independent check: re-parse the finished file the way Android does
import struct,hashlib,zipfile
from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import padding
from cryptography.hazmat.primitives import hashes,serialization as ser
b=open(''+__import__('sys').argv[1]+'','rb').read(); e=b.rindex(b'PK\5\6'); n,cs,co=struct.unpack_from('<HII',b,e+10); assert co+cs==e
assert b[co-16:co]==b'APK Sig Block 42'; sz=struct.unpack_from('<Q',b,co-24)[0]; s=co-sz-8; assert struct.unpack_from('<Q',b,s)[0]==sz
p=s+8; v=None
while p<co-24: l,i=struct.unpack_from('<QI',b,p); print(hex(i),l); v=b[p+12:p+8+l] if i==0x7109871a else v; p+=8+l
assert p==co-24
def take(x): l=struct.unpack_from('<I',x)[0]; assert len(x)>=4+l; return x[4:4+l],x[4+l:]
sg,r=take(v); assert not r; sn,r=take(sg); assert not r; sd,r=take(sn); sgs,r=take(r); pub,r=take(r); assert not r
d,r=take(sd); cs_,r=take(r); at,r=take(r); one,_=take(d); alg=struct.unpack_from('<I',one)[0]; dg,_=take(one[4:]); c,_=take(cs_); so,_=take(sgs); sig,_=take(so[4:])
P=x509.load_der_x509_certificate(c).public_key(); P.verify(sig,sd,padding.PKCS1v15(),hashes.SHA256()); assert P.public_bytes(ser.Encoding.DER,ser.PublicFormat.SubjectPublicKeyInfo)==pub
E=bytearray(b[e:]); struct.pack_into('<I',E,16,s); ds=[]
for x in (b[:s],b[co:e],bytes(E)):
    for i in range(0,len(x),1048576): q=x[i:i+1048576]; ds.append(hashlib.sha256(b'\xa5'+struct.pack('<I',len(q))+q).digest())
assert hashlib.sha256(b'\x5a'+struct.pack('<I',len(ds))+b''.join(ds)).digest()==dg; print('signature OK alg',hex(alg))
z=zipfile.ZipFile(''+__import__('sys').argv[1]+''); assert z.testzip() is None
for i in z.infolist():
    if i.compress_type==0: nl,xl=struct.unpack_from('<HH',b,i.header_offset+26); assert (i.header_offset+30+nl+xl)%4==0,i.filename
print('entries',len(z.infolist()),'aligned; arsc stored',z.getinfo('resources.arsc').compress_type==0)
