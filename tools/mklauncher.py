# builds launcher.bin (launcher art + font) from the files of the user's own launcher.dat
import sys,struct
from PIL import Image,ImageDraw,ImageFont
L=sys.argv[1]+'/'; out_p=sys.argv[2]
b=Image.open(L+'body.png').convert('RGB'); c=28; ImageDraw.Draw(b).rectangle((32,22,150,70),fill=(0,0,0))
fr=[b.crop(q) for q in ((0,0,c,c),(780-c,0,780,c),(0,549-c,c,549),(780-c,549-c,780,549),(c,0,780-c,10),(c,539,780-c,549),(0,c,10,549-c),(770,c,780,549-c))]
p=b.copy(); ImageDraw.Draw(p).rectangle((0,0,150,70),fill=(0,0,0)); p=p.crop((10,10,770,539)); p=p.resize((round(760*1080/529),1080),Image.LANCZOS)
m=Image.new('L',(p.width,1)); m.putdata([min(255,int(255*(x/400)**1.5)) for x in range(p.width)]); m=m.resize(p.size); p=Image.composite(p,Image.new('RGB',p.size),m)
def im(n,s):
    a=Image.open(L+'img/'+n).convert('RGBA'); return a.resize((round(a.width*s),round(a.height*s)),Image.LANCZOS)
items=[p]+fr+[im('button.png',2.4),im('button_selected.png',2.4),im('checkbox.png',3),im('checkbox_checked.png',3),im('radiobutton_background2.png',3),im('slider01.png',4)]
out=struct.pack('<I',len(items))
for a in items: out+=struct.pack('<HH',*a.size)+a.convert('RGBA').tobytes()
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSerifCondensed-BoldItalic.ttf',48); H=70; x=y=0; W=1024; at=Image.new('L',(W,512)); t=b''
for ch in range(32,127):
    w=int(f.getlength(chr(ch))+.5); g=w+16
    if x+g>W: x=0;y+=H
    ImageDraw.Draw(at).text((x+6,y+2),chr(ch),font=f,fill=255); t+=struct.pack('<HHHH',x,y,g,w); x+=g
out+=t+at.tobytes(); open(out_p,'wb').write(out); print(len(out)>>10,'KB',y)
