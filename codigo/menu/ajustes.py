# SATURNET: small changes over the patched SAROO source (line endings kept)
import re
S='build/Firm_Saturn/'
def sub(f,pairs):
    b=open(S+f,'rb').read()
    if b'puerto2' in b or b'SATURNET' in b: return
    for a,c in pairs:
        k=len(re.findall(a,b)); assert k==1 or b'IREG1' in a,(f,k,a); b=re.sub(a,lambda m:m.expand(c),b)
    open(S+f,'wb').write(b)
sub('main.c',[(rb'IREG1 = 0x08;',rb'IREG1 = puerto2_on ? 0xCA : 0x08;'),
  (rb'if\(oreg\[p\]==0xf1\)\{(\r?\n\t*bits1)',rb'if(!puerto2_on && oreg[p]==0xf1){\1'),
  (rb'(\tint load_addr = 0x06004000;)',rb'\1\n\tpuerto2_fin();'),
  (rb'if\(cover_top\)\{',rb'if(cover_top && !reposo_on){')])
sub('main.h',[(rb'(void link_patch_game\(char \*id\);)',rb'\1\nextern int puerto2_on;\nextern int reposo_on;\nvoid refrescos(int n);\nvoid puerto2_fin(void);')])
sub('game_load.c',[(rb'(\nvoid my_cdplayer\(void\)\r?\n\{)',rb'\1\n\tpuerto2_fin();'),(rb'(\nint bios_cd_cmd\(int type\)\r?\n\{)',rb'\1\n\tpuerto2_fin();')])
# The wait after the disc is told to identify itself: gcc 13 drops the empty loop (the 0.9's kept it), the answer is asked
# for too soon and it is 0: "not a game disc". The same in SAROO Link's own menu.
sub('cdblock.c',[(rb'for\(int i=0; i<100000; i\+\+\)\{ \}',rb'for(int i=0; i<100000; i++){ __asm volatile("":::"memory"); }  // SATURNET: kept')])
# The logo at power on: its waits were empty loops too and gcc drops them, so it went by unseen. Now they are counted in
# screen refreshes (the 0.9's times: 2 a step, half a second still), and "LINK" is under it.
b=open(S+'conio.c','rb').read()
if b'SATURNET' not in b:
    for a,c,k in((b'#include "slogo.h"',b"""#include "slogo.h"
#include "logo_link.h"

// SATURNET: n screen refreshes; it goes on anyway if the screen gives no sign
void refrescos(int n)
{
	static int muda;
	while(n-- && !muda){
		int t = 400000;
		while((TVSTAT&0x0008) && --t);
		while(!(TVSTAT&0x0008) && --t);
		if(t<=0) muda = 1;
	}
}""",1),(b'for(j=0; j<300000; j++){};',b'refrescos(2);',3),(b'for(j=0; j<5000000; j++){};',b'refrescos(34);',1),
      (b'\tfor(i=14; i>=0; i--){',b"""\tmemcpy((void*)VDP2_VRAM+0x4000+120*32, (void*)logo_link, 960);
	pt = (u16*)(VDP2_VRAM+0x6000+(15*64+11+5)*2);
	for(j=0; j<30; j++) pt[j/10*64+j%10] = 0x0200+120+j;

	for(i=14; i>=0; i--){""",1)):
        n=b.count(a); assert n==k,(a,n); b=b.replace(a,c)
    open(S+'conio.c','wb').write(b)
# The card's saves, with the SAROO's own save routines at hand (src/partidas.c)
b=open(S+'game_save.c','rb').read()
if b'partidas.c' not in b: open(S+'game_save.c','wb').write(b+b'\n#include "partidas.c"  // SATURNET\n')
# The adapter is told what starts, also from the SAROO's own doors (src/link_menu.c, avisa_juego)
b=open(S+'main.c','rb').read()
if b'avisa_juego' not in b:
    b,n=re.subn(rb'(\t+)(SS_ARG = index;\r?\n\t+SS_CMD = SSCMD_LOADDISC;)',rb'\1avisa_juego(index);\n\1\2',b); assert n==2,n
    b,n=re.subn(rb'(\t\tretv = bios_cd_cmd\(type\);)',rb'\t\tavisa_juego(-1);\n\1',b); assert n==1,n
    open(S+'main.c','wb').write(b)
b=open(S+'main.h','rb').read()
if b'avisa_juego' not in b: open(S+'main.h','wb').write(b.replace(b'void refrescos(int n);',b'void refrescos(int n);\nvoid avisa_juego(int index);'))
# What does not fit in the menu's 128 KB goes after the fonts, up to the SAROO's list of games (0x02080000): the SAROO
# loads ssfirm.bin whole, and nothing of its own is there. check.py puts it in the file.
b=open(S+'ldscript').read()
if '.fuera' not in b:
    a='    .bss 0x02F30000 (NOLOAD) :'; assert b.count(a)==1
    b=b.replace(a,'    .fuera 0x02076400 :\n    {\n        *fichas.o(.text .rodata .data)\n        *ajustes_sd.o(.text .rodata .data)\n        *meter.o(.text .rodata .data)\n        *imagen.o(.text .rodata .data)\n        *screens.o(.text .rodata .data)\n        *(.lejos)\n        __fuera_end = .;\n    }\n'+a)
    for q in ('.text','.rodata','.data'):
        k='*(%s)'%q; assert b.count(k)==1,k; b=b.replace(k,'*(EXCLUDE_FILE(*fichas.o *ajustes_sd.o *meter.o *imagen.o *screens.o) %s)'%q)
    open(S+'ldscript','w').write(b)
# Which order goes to the SAROO as a game is pointed at (src/link_menu.c, link_select): the moving picture is not stopped for nothing
b=open(S+'main.c','rb').read()
if b'link_select' not in b:
    b,n=re.subn(rb'(static void select_notify\(int index\)\r?\n\{\r?\n\tif\(sel_mode==0\)\{\r?\n)\t\tSS_ARG = page\*PAGE_ITEMS \+ index;\r?\n\t\tSS_CMD = SSCMD_SELECT;',rb'\1\t\tint a = link_select(page*PAGE_ITEMS + index);\n\t\tif(a>=0){ SS_ARG = a; SS_CMD = SSCMD_SELECT; }',b); assert n==1,n
    open(S+'main.c','wb').write(b)
b=open(S+'main.h','rb').read()
if b'link_select' not in b: open(S+'main.h','wb').write(b.replace(b'void refrescos(int n);',b'void refrescos(int n);\nint link_select(int arg);'))

# The music waits for the card only when it is really read or written (src/link_menu.c, sd_ya)
b=open(S+'main.c','rb').read()
if b'sd_ya' not in b:
    b,n=re.subn(rb'((?:int read_file \(char \*name, int offset, int size, void \*buf\)|int write_file\(char \*name, int offset, int size, void \*buf\))\r?\n\{\r?\n)',rb'\1\tvoid sd_ya(void);\n\tsd_ya();\n',b); assert n==2,n
    open(S+'main.c','wb').write(b)
