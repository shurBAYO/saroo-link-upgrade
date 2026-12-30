#!/usr/bin/env python3
import os; os.environ["ASAN_OPTIONS"]="detect_leaks=0"
# imagen.c against another decoder (Pillow): many sizes and kinds; and broken files, which must not break it.
import subprocess,sys,random,io
from PIL import Image,ImageDraw,ImageFilter
import numpy as np
X=sys.argv[1]; R=random.Random(3); mal=0
def foto(w,h):
    a=np.zeros((h,w,3),float); y,x=np.mgrid[0:h,0:w]; a[...,0]=127+120*np.sin(x/w*5+y/h*2); a[...,1]=255*y/h; a[...,2]=127+120*np.cos(x/w*3-y/h*7)
    im=Image.fromarray(a.clip(0,255).astype('uint8')); d=ImageDraw.Draw(im)
    for i in range(12): 
        q=[R.randrange(w),R.randrange(h)]; d.ellipse(q+[q[0]+w//5,q[1]+h//6],fill=tuple(R.randrange(256) for _ in 'rgb'))
    return im
def corre(b,mem=0x1C0000):
    open('/tmp/x.img','wb').write(b); p=subprocess.run([X,'/tmp/x.img','/tmp/x.ppm',str(mem)],capture_output=True,text=True)
    if 'Sanitizer' in p.stderr or 'runtime error' in p.stderr or p.returncode not in(0,1): print(p.stderr[:900]); return 'PETA'
    return int(p.stdout) if p.returncode else Image.open('/tmp/x.ppm').convert('RGB')
def prueba(n,im,fmt,**k):
    global mal
    f=io.BytesIO(); im.save(f,fmt,**k); b=f.getvalue(); r=corre(b)
    if not isinstance(r,Image.Image): print('MAL',n,len(b),r); mal+=1; return
    q=Image.open(io.BytesIO(b))
    if q.mode in('RGBA','LA','P') : q=Image.alpha_composite(Image.new('RGBA',q.size,(0,0,0,255)),q.convert('RGBA'))
    q=q.convert('RGB').resize(r.size,Image.BOX); c=np.abs(np.asarray(q,float)-np.asarray(q.quantize(255,method=0).convert('RGB'),float)).mean(); e=np.abs(np.asarray(q,float)-np.asarray(r,float)).mean()
    ok=e<c+3; print('bien' if ok else 'MAL',n,len(b),r.size,round(e,2),'(256 colores de Pillow:',round(c,2),')'); mal+=not ok
for w,h in((1024,1536),(600,840),(300,420),(127,190),(90,130),(1000,1000),(1417,1203),(2480,3508),(37,500)):
    im=foto(w,h)
    prueba(f'jpg {w}x{h}',im,'JPEG',quality=88); prueba(f'jpg444 {w}x{h}',im,'JPEG',quality=95,subsampling=0); prueba(f'prog {w}x{h}',im,'JPEG',quality=88,progressive=True)
    if w<1500: prueba(f'png {w}x{h}',im,'PNG')
im=foto(500,700); prueba('gris',im.convert('L'),'JPEG'); prueba('gris prog',im.convert('L'),'JPEG',progressive=True); prueba('4:2:2',im,'JPEG',subsampling=1); prueba('4:2:0 opt',im,'JPEG',optimize=True,quality=30)
prueba('reinicios',im,'JPEG',restart_marker_blocks=7); prueba('reinicios prog',im,'JPEG',restart_marker_rows=1,progressive=True)
prueba('png paleta',im.convert('P'),'PNG'); prueba('png 4 colores',im.convert('P',palette=1,colors=4),'PNG',bits=2); prueba('png gris',im.convert('L'),'PNG'); prueba('png 1',im.convert('1'),'PNG'); prueba('png sin comprimir',im,'PNG',compress_level=0)
a=im.convert('RGBA'); a.putalpha(Image.linear_gradient('L').resize(im.size)); prueba('png transparente',a,'PNG')
B=[]
for k in(dict(format='JPEG'),dict(format='JPEG',progressive=True),dict(format='PNG')): f=io.BytesIO(); foto(200,300).save(f,**k); B.append(f.getvalue())
c={}
for i in range(900):
    b=bytearray(B[i%3])
    for _ in range(R.choice((1,3,20))): b[R.randrange(len(b))]=R.randrange(256)
    if i%4==0: b=b[:R.randrange(len(b))]
    r=corre(bytes(b)); r='imagen' if isinstance(r,Image.Image) else r; c[r]=c.get(r,0)+1
print('rotos',c); mal+=c.get('PETA',0); print('MAL' if mal else 'TODO BIEN',mal)
