# "LINK" bajo el logo del SAROO: letras propias, con la paleta del logo. Escribe src/logo_link.h (10x3 casillas de 4 bits)
import re,struct,numpy as np,cairocffi as c
s=open('build/Firm_Saturn/slogo.h').read(); b=bytes(int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2})\b',s[s.index('{'):]))
P=np.array([[(p&31)<<3,(p>>5&31)<<3,(p>>10&31)<<3] for p in struct.unpack('>16H',b[:32])],float)
W,H,E=80,24,8; T=4.6; y0,y1=5.2,18.8
def letras(x):   # trazos: L I N K
    x.move_to(9,y0); x.line_to(9,y1); x.line_to(18.5,y1)
    x.move_to(29,y0); x.line_to(29,y1)
    x.move_to(39.5,y1); x.line_to(39.5,y0); x.line_to(50,y1); x.line_to(50,y0)
    x.move_to(60.5,y0); x.line_to(60.5,y1); x.move_to(71,y0); x.line_to(61.5,12.4); x.line_to(71.3,y1)
def capa(w,col):
    s=c.ImageSurface(c.FORMAT_ARGB32,W*E,H*E); x=c.Context(s); x.scale(E,E); x.set_line_join(c.LINE_JOIN_ROUND); x.set_line_cap(c.LINE_CAP_ROUND); x.set_line_width(w); letras(x); x.set_source_rgb(1,1,1); x.stroke()
    a=np.frombuffer(bytes(s.get_data()),np.uint8).reshape(H*E,W*E,4)[...,3]/255.; a=a.reshape(H,E,W,E).mean((1,3))[...,None]; return a
im=np.zeros((H,W,3)); yy=np.arange(H)
gr=np.array([np.interp(yy,[4,9,12,16,20],[v0,v1,v2,v3,v4]) for v0,v1,v2,v3,v4 in zip((0,88,184),(0,168,232),(0,184,248),(0,112,192),(0,48,150))]).T[:,None,:]
for w,col in((T+5,np.array([0,8,128.])),(T+3.2,np.array([248,248,248.])),(T-.2,None)):
    a=capa(w,col); im=im*(1-a)+(gr if col is None else col)*a
q=np.abs(im[:,:,None]-P[None,None]).sum(-1).argmin(-1).astype(np.uint8); d=q.reshape(3,8,10,8).transpose(0,2,1,3).reshape(30,64); o=(d[:,::2]<<4|d[:,1::2]).tobytes()
open('src/logo_link.h','w').write('// SATURNET: "LINK" under the SAROO\'s logo: 10x3 cells, 4 bits, the logo\'s palette (logo_link.py)\nstatic const unsigned char logo_link[960] __attribute__((aligned(4))) = {\n'+'\n'.join(''.join(f'0x{v:02x},' for v in o[i:i+24]) for i in range(0,960,24))+'\n};\n')
if __name__=='__main__':
    from PIL import Image
    l=np.load('/tmp/logo_idx.npy'); z=np.zeros((88,176),np.uint8); z[8:56,8:168]=l; z[56:80,48:128]=q; Image.fromarray(P.astype(np.uint8)[z]).resize((1056,528),0).save('/tmp/link.png')
