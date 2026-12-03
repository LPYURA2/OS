#include <styleos/desktop_v0.h>
#include <styleos/acpi_madt_806.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void checksum(uint8_t *p,size_t n){p[9]=0;unsigned sum=0;for(size_t i=0;i<n;i++)sum+=p[i];p[9]=(uint8_t)(0u-sum);}
static void power_plan(void){
 uint8_t f[244]={0};memcpy(f,"FACP",4);f[4]=sizeof f;f[64]=4;f[65]=6;f[89]=2;checksum(f,sizeof f);
 uint16_t p=0;assert(acpi806_fadt_pm1(f,sizeof f,&p)&&p==0x604);
 assert(acpi806_q35_power_plan(p,0x601,0x80,&p)&&p==0x604);
 assert(!acpi806_q35_power_plan(p,0x601,0,&p)&&p==0x604);
 assert(!acpi806_q35_power_plan(p,0x701,0x80,&p)&&p==0x604);
 assert(!acpi806_q35_power_plan(0xc84,0xc81,0x80,&p));
 assert(!acpi806_q35_power_plan(p,0x1000601,0x80,&p));
 assert(!acpi806_q35_power_plan(0x84,0x81,0x80,&p));
 assert(!acpi806_fadt_pm1(f,115,&p));
 f[9]^=1;assert(!acpi806_fadt_pm1(f,sizeof f,&p));f[9]^=1;
 f[68]=8;checksum(f,sizeof f);assert(!acpi806_fadt_pm1(f,sizeof f,&p));f[68]=0;
 f[114]=16;checksum(f,sizeof f);assert(!acpi806_fadt_pm1(f,sizeof f,&p));f[114]=0;
 f[172]=1;f[173]=16;f[175]=2;f[176]=4;f[177]=6;checksum(f,sizeof f);assert(acpi806_fadt_pm1(f,sizeof f,&p));
 f[177]=7;checksum(f,sizeof f);assert(!acpi806_fadt_pm1(f,sizeof f,&p));
 puts("Q35 FADT and power decode validation PASS");
}
static void run(unsigned w,unsigned h,unsigned stride,enum desktop_pixel_format f,const char *preview){
 size_t n=(size_t)stride*h;uint32_t *p=malloc((n+2)*4),*reference=malloc(n*4);assert(p&&reference);
 for(size_t i=0;i<n+2;i++)p[i]=0xdeadbeef;
 struct desktop_surface s={(uintptr_t)(p+1),n*4,w,h,stride,f};
 struct desk_welcome_132 v={.name="Первый",.next=true,.clock=true,.hour=18,.minute=42,.pointer_x=2,.pointer_y=2};
 assert(desk_setup_screen_132(&s,"Имя администратора","Первый","Enter - создать без пароля")== (size_t)w*h);
 memcpy(reference,p+1,n*4);
 assert(desk_setup_screen_132(&s,"Имя администратора","Первый","Enter - создать без пароля")== (size_t)w*h&&!memcmp(reference,p+1,n*4));
 assert(!desk_setup_screen_132(&s,NULL,"",""));
 assert(desk_setup_screen_132(&s,"Имя администратора","Другой","Enter - создать без пароля")== (size_t)w*h&&memcmp(reference,p+1,n*4));
 assert(desk_welcome_screen_132(&s,&v)==(size_t)w*h);
 assert(desk_welcome_hit_132(&s,348*w/1024,310*h/768,false)==DESK_WELCOME_PREVIOUS);
 assert(desk_welcome_hit_132(&s,677*w/1024,310*h/768,false)==DESK_WELCOME_NEXT);
 assert(desk_welcome_hit_132(&s,w/2,442*h/768,false)==DESK_WELCOME_ENTER);
 assert(desk_welcome_hit_132(&s,w/2,372*h/768,false)==DESK_WELCOME_CREATE);
 assert(desk_welcome_hit_132(&s,950*w/1024,706*h/768,false)==DESK_WELCOME_RESTART);
 assert(desk_welcome_hit_132(&s,w,0,false)==DESK_WELCOME_NONE);
 assert(desk_welcome_hit_132(&s,980*w/1024,706*h/768,false)==DESK_WELCOME_NONE);
 assert(desk_welcome_hit_132(&s,980*w/1024,706*h/768,true)==DESK_WELCOME_POWEROFF);
 v.pointer_x=w-1;v.pointer_y=h-1;
 size_t count=desk_welcome_move_132(&s,&v,2,2);assert(count&&count<=234);
 memcpy(reference,p+1,n*4);assert(desk_welcome_screen_132(&s,&v)==(size_t)w*h&&!memcmp(reference,p+1,n*4));
 v.name="Другой пользователь";v.previous=true;v.next=false;v.password=true;
 assert(desk_welcome_screen_132(&s,&v)==(size_t)w*h&&memcmp(reference,p+1,n*4));
 assert(desk_lock_screen_132(&s,"Первый","****",true)==(size_t)w*h);memcpy(reference,p+1,n*4);
 assert(desk_lock_screen_132(&s,"Первый","****",true)==(size_t)w*h&&!memcmp(reference,p+1,n*4));
 assert(desk_lock_screen_132(&s,"Первый","",false)==(size_t)w*h&&memcmp(reference,p+1,n*4));
 assert(!desk_lock_screen_132(&s,NULL,"",false));
 struct desk_lock_132 lock={.name="Первый",.mask="****",.password=true,.can_switch=true,.clock=true,.hour=18,.minute=42,.pointer_x=2,.pointer_y=2};
 assert(desk_lock_view_132(&s,&lock)==(size_t)w*h);
 assert(desk_lock_hit_132(&s,920*w/1024,706*h/768,true,false)==DESK_WELCOME_SWITCH);
 assert(desk_lock_hit_132(&s,920*w/1024,706*h/768,false,false)==DESK_WELCOME_NONE);
 assert(desk_lock_hit_132(&s,950*w/1024,706*h/768,true,false)==DESK_WELCOME_RESTART);
 assert(desk_lock_hit_132(&s,980*w/1024,706*h/768,true,false)==DESK_WELCOME_NONE);
 assert(desk_lock_hit_132(&s,980*w/1024,706*h/768,false,true)==DESK_WELCOME_POWEROFF);
 assert(desk_lock_hit_132(&s,w/2,442*h/768,true,false)==DESK_WELCOME_ENTER);
 lock.pointer_x=w-1;lock.pointer_y=h-1;
 size_t moved=desk_lock_move_132(&s,&lock,2,2);assert(moved&&moved<=234);
 memcpy(reference,p+1,n*4);assert(desk_lock_view_132(&s,&lock)==(size_t)w*h&&!memcmp(reference,p+1,n*4));
 lock.hour=24;assert(!desk_lock_view_132(&s,&lock));
 assert(desk_terminal_screen_132(&s,"Завершение работы","Выключить компьютер?","Enter - подтвердить, Esc - отмена")== (size_t)w*h);
 v.hour=99;assert(!desk_welcome_screen_132(&s,&v));v.clock=false;
 v.password=false;assert(desk_welcome_screen_132(&s,&v)==(size_t)w*h);
 for(unsigned y=0;y<h;y++){for(unsigned x=0;x<w;x++)assert(p[1+(size_t)y*stride+x]!=0xdeadbeef);for(unsigned x=w;x<stride;x++)assert(p[1+(size_t)y*stride+x]==0xdeadbeef);}
 assert(p[0]==0xdeadbeef&&p[n+1]==0xdeadbeef);
 if(preview){FILE *o=fopen(preview,"wb");assert(o);fprintf(o,"P6\n%u %u\n255\n",w,h);for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){uint32_t c=p[1+(size_t)y*stride+x];unsigned char b[3]={(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c};if(f==DESKTOP_RGB_BYTES){unsigned char t=b[0];b[0]=b[2];b[2]=t;}assert(fwrite(b,1,3,o)==3);}assert(!fclose(o));}
 free(reference);free(p);printf("WELCOME132 %ux%u: selection, hit rectangles, clipped pointer damage=%zu, guards intact PASS\n",w,h,count);
}
int main(int argc,char **argv){power_plan();run(800,600,832,DESKTOP_RGB_BYTES,0);run(1024,768,1024,DESKTOP_BGR_BYTES,argc>1?argv[1]:0);return 0;}
