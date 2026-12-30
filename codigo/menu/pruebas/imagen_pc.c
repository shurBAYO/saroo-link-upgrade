#include <stdio.h>
#include <stdlib.h>
#include "../src/imagen.h"
static FILE *f; static int lee(int d,int n,unsigned char*a){ if(d&511) printf("DESALINEADO\n"); fseek(f,d,0); return fread(a,1,n,f); }
int main(int c,char**v){ f=fopen(v[1],"rb"); int M=c>3?atoi(v[3]):0x1C0000; unsigned char*m=malloc(M),*s=malloc(IMG_SALE); int w,h,e=imagen(lee,0,malloc(0x80000),0x80000,m,M,s,&w,&h); if(e){printf("%d\n",e);return 1;}
 FILE*o=fopen(v[2],"wb"); fprintf(o,"P6 %d %d 255\n",w,h); for(int i=0;i<w*h;i++) { unsigned char*q=s+4*s[1024+i]; fputc(q[2],o),fputc(q[1],o),fputc(q[0],o); } fclose(o); return 0; }
