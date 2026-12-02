#include <styleos/desktop_v0.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint64_t hash(const uint32_t *p,size_t n){uint64_t h=UINT64_C(14695981039346656037);for(size_t i=0;i<n;i++)for(unsigned j=0;j<4;j++){h^=(p[i]>>(8*j))&255;h*=UINT64_C(1099511628211);}return h;}
static uint32_t rgb(uint32_t c,enum desktop_pixel_format f){return f==DESKTOP_BGR_BYTES?c:((c&255)<<16)|(c&0xff00)|((c>>16)&255);}
static void run(unsigned w,unsigned h,unsigned stride,enum desktop_pixel_format format,const char *preview){
 size_t n=(size_t)stride*h;uint32_t *ram=malloc((n+2)*sizeof *ram);assert(ram);
 struct desktop_surface s={(uintptr_t)(ram+1),n*4,w,h,stride,format};
 for(size_t i=0;i<n+2;i++)ram[i]=0xdeadbeef;
 struct desktop_surface bad=s;bad.bytes--;
 assert(!desk_boot_screen_132(&bad,DESK_BOOT_KERNEL));assert(!desk_boot_screen_132(&s,0));assert(!desk_boot_screen_132(&s,5));
 for(size_t i=0;i<n+2;i++)assert(ram[i]==0xdeadbeef);
 uint64_t prev=0;
 for(unsigned stage=1;stage<=4;stage++){
  assert(desk_boot_screen_132(&s,(enum desk_boot_stage)stage)==(size_t)w*h);
  assert(ram[0]==0xdeadbeef&&ram[n+1]==0xdeadbeef);
  for(unsigned y=0;y<h;y++){for(unsigned x=0;x<w;x++)assert(ram[1+(size_t)y*stride+x]!=0xdeadbeef);for(unsigned x=w;x<stride;x++)assert(ram[1+(size_t)y*stride+x]==0xdeadbeef);}
  int full=(int)w/4,seg=full/4,x=(int)w/2-full/2,y=(int)h/2+24;
  for(int j=0;j<full;j++)assert(ram[1+(size_t)y*stride+x+j]==rgb(j>=(int)(stage-1)*seg&&j<(int)stage*seg?0xe9ab58:0x3a3c40,format));
  /* All pixels outside the text and indicator are solid graphite. */
  for(unsigned py=0;py<h;py++)for(unsigned px=0;px<w;px++)
   if(!(py>=h/2-28&&py<h/2)&&!(py>=(unsigned)y&&py<(unsigned)y+4&&px>=(unsigned)x&&px<(unsigned)(x+full)))
    assert(ram[1+(size_t)py*stride+px]==rgb(0x1f2023,format));
  uint64_t value=hash(ram+1,n);assert(value!=prev);prev=value;
  assert(desk_boot_screen_132(&s,(enum desk_boot_stage)stage)==(size_t)w*h&&hash(ram+1,n)==value);
 }
 if(preview){FILE *f=fopen(preview,"wb");assert(f);fprintf(f,"P6\n%u %u\n255\n",w,h);for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){uint32_t c=rgb(ram[1+(size_t)y*stride+x],format);unsigned char b[3]={(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c};assert(fwrite(b,1,3,f)==3);}assert(!fclose(f));}
 free(ram);printf("BOOT132 %ux%u stride=%u format=%u all stages deterministic, guards and padding intact PASS\n",w,h,stride,format);
}
int main(int argc,char **argv){run(320,240,336,DESKTOP_RGB_BYTES,0);run(800,600,832,DESKTOP_BGR_BYTES,0);run(1280,800,1280,DESKTOP_BGR_BYTES,argc>1?argv[1]:0);return 0;}
