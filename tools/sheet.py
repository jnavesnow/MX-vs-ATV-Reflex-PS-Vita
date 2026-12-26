# sheet.py out.png a.png b.png ...: a contact sheet, two across (via sips and PPM only)
import subprocess, sys, struct
def load(f):
    subprocess.run(['sips','-Z','760','-s','format','bmp',f,'--out','/tmp/_s.bmp'],capture_output=True); b=open('/tmp/_s.bmp','rb').read()
    off,=struct.unpack_from('<I',b,10); w,h=struct.unpack_from('<ii',b,18); bpp,=struct.unpack_from('<H',b,28); n=bpp//8; st=(w*n+3)&~3; rows=[]
    for y in range(abs(h)):
        r=b[off+y*st:off+y*st+w*n]; o=bytearray(w*3); o[0::3]=r[2::n]; o[1::3]=r[1::n]; o[2::3]=r[0::n]; rows.append(bytes(o))
    return w,(rows if h<0 else rows[::-1])
ims=[load(f) for f in sys.argv[2:]]; out=b''; W=ims[0][0]*2
for i in range(0,len(ims),2):
    a=ims[i]; c=ims[i+1] if i+1<len(ims) else (a[0],[bytes(a[0]*3)]*len(a[1]))
    for x,y in zip(a[1],c[1]): out+=(x+y).ljust(W*3,b'\0')[:W*3]
open('/tmp/_s.ppm','wb').write(b'P6 %d %d 255\n'%(W,len(out)//(W*3))+out); subprocess.run(['sips','-s','format','png','/tmp/_s.ppm','--out',sys.argv[1]],capture_output=True)
