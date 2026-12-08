#include <styleos/acpi_madt_806.h>
#include <stdint.h>
#include <stddef.h>
static uint16_t le16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint64_t le64(const uint8_t *p){return (uint64_t)le32(p)|((uint64_t)le32(p+4)<<32);}
static int sig(const uint8_t *p,const char *s,size_t n){for(size_t i=0;i<n;i++)if(p[i]!=(uint8_t)s[i])return 0;return 1;}
static int csum(const uint8_t *p,size_t n){unsigned x=0;for(size_t i=0;i<n;i++)x=(x+p[i])&255u;return x==0;}
static int sdt(const uint8_t *p,size_t n,const char *name,size_t max){
 if(!p||n<36||n>max||!sig(p,name,4))return 0;
 uint32_t len=le32(p+4);return len==n && len>=36 && len<=max && csum(p,n);
}
/* Only the fixed 16-bit System I/O PM1a control register is supported.
 * Reject hardware-reduced ACPI, PM1b and contradictory extended GAS. */
int acpi806_fadt_pm1(const uint8_t *p,size_t n,uint16_t *out){
 if(!out||n<116||!sdt(p,n,"FACP",4096)||p[89]!=2||le32(p+68)||
    (le32(p+112)&(1u<<20)))return 0;
 uint32_t port=le32(p+64);
 if(port<0x404u||port>0xff84u||(port&127u)!=4u)return 0;
 if(n>172&&n<196)return 0;
 if(n>=196){
  const uint8_t *a=p+172,*b=p+184;
  for(unsigned i=0;i<12;i++)if(b[i])return 0;
  uint64_t address=le64(a+4);
  if(address){if(address!=port||a[0]!=1||a[1]!=16||a[2]||a[3]>2)return 0;}
  else for(unsigned i=0;i<12;i++)if(a[i])return 0;
 }
 *out=(uint16_t)port;return 1;
}
int acpi806_q35_power_plan(uint16_t port,uint32_t pmbase,uint32_t control,uint16_t *out){
 if(!out||!(control&0x80u)||(pmbase&~0xff81u)||!(pmbase&1u))return 0;
 uint32_t base=pmbase&0xff80u;
 if(base<0x400u||base==0xc80u||port!=base+4u)return 0;
 *out=port;return 1;
}
int acpi806_rsdp(const uint8_t *p,size_t n,uint64_t *xsdt){
 if(!p||!xsdt||n<36||!sig(p,"RSD PTR ",8)||!csum(p,20))return 0;
 if(p[15]<2||le32(p+20)!=36||!csum(p,36))return 0;
 uint64_t address=le64(p+24);
 if(!address||(address&7u)||address>UINT64_C(0xfffffffff8))return 0;
 *xsdt=address;return 1;
}
int acpi806_xsdt(const uint8_t *p,size_t n,uint64_t *entries,size_t *count){
 if(!entries||!count||!sdt(p,n,"XSDT",36+ACPI806_MAX_ROOT*8))return 0;
 if((n-36)%8u||n==36)return 0;
 size_t k=(n-36)/8u;
 for(size_t i=0;i<k;i++){
  uint64_t a=le64(p+36+i*8u);
  if(!a||(a&3u)||a>UINT64_C(0xfffffffffc))return 0;
  for(size_t j=0;j<i;j++)if(entries[j]==a)return 0;
  entries[i]=a;
 }
 *count=k;return 1;
}
/* Full XSDT inventory. Caller owns an exact-count scratch vector. Sorting
 * avoids quadratic duplicate scans without a firmware-size-dependent stack.
 * Order is immaterial to installed capture; the historical parser retains it. */
static void root_sift(uint64_t *a,size_t n,size_t i){
 while(i<n/2){
  size_t child=i*2+1;
  if(child+1<n&&a[child+1]>a[child])++child;
  if(a[i]>=a[child])break;
  uint64_t v=a[i];a[i]=a[child];a[child]=v;i=child;
 }
}
int acpi806_xsdt_full(const uint8_t *p,size_t n,uint64_t *entries,size_t capacity,size_t *count){
 if(!p||!entries||!count||n<44||n>UINT32_MAX||n>UINTPTR_MAX-(uintptr_t)p||(n-36)%8u)return 0;
 size_t k=(n-36)/8u;
 if(k>capacity||k>SIZE_MAX/sizeof *entries||(uintptr_t)entries%_Alignof(uint64_t)||
    (uintptr_t)count%_Alignof(size_t)||k*sizeof *entries>UINTPTR_MAX-(uintptr_t)entries||
    sizeof *count>UINTPTR_MAX-(uintptr_t)count)return 0;
 uintptr_t a=(uintptr_t)p,b=(uintptr_t)entries,c=(uintptr_t)count;
 size_t bytes=k*sizeof *entries;
 if((a<b+bytes&&b<a+n)||(c<b+bytes&&b<c+sizeof *count)||(c<a+n&&a<c+sizeof *count)||!sdt(p,n,"XSDT",UINT32_MAX))return 0;
 for(size_t i=0;i<k;i++){
  uint64_t v=le64(p+36+8*i);
  if(!v||(v&3u)||v>UINT64_C(0xfffffffffc))return 0;
  entries[i]=v;
 }
 for(size_t i=k/2;i;i--)root_sift(entries,k,i-1);
 for(size_t i=k;i>1;i--){uint64_t v=entries[0];entries[0]=entries[i-1];entries[i-1]=v;root_sift(entries,i-1,0);}
 for(size_t i=1;i<k;i++)if(entries[i-1]==entries[i])return 0;
 *count=k;return 1;
}
static int madt(const uint8_t *p,size_t n,struct acpi806_topology *out,int full){
 if(!out||!sdt(p,n,"APIC",full?UINT32_MAX:4096u)||n<44)return 0;
 struct acpi806_topology t={0};
 t.madt_length=(uint32_t)n;t.lapic_physical=le32(p+36);t.madt_flags=le32(p+40);
 if(!t.lapic_physical || (t.lapic_physical&0xfffu))return 0;
 size_t i=44;
 while(i<n){
  if(n-i<2)return 0;
  unsigned type=p[i],len=p[i+1];
  if(len<2||len>n-i)return 0;
  const uint8_t *e=p+i;
  if(type==0){
   if(len!=8)return 0;
   if((le32(e+4)&1u)!=0){if(++t.enabled_lapics>256&&!full)return 0;}
  }else if(type==1){
   if(len!=12||t.ioapic_count>=ACPI806_MAX_IOAPIC)return 0;
   struct acpi806_ioapic v={(uint32_t)e[2],le32(e+4),le32(e+8)};
   if(!v.physical || (v.physical&4095u))return 0;
   for(uint32_t j=0;j<t.ioapic_count;j++){
    if(t.ioapic[j].id==v.id ||t.ioapic[j].gsi_base==v.gsi_base ||t.ioapic[j].physical==v.physical)return 0;
   }
   t.ioapic[t.ioapic_count++]=v;
  }else if(type==2){
   if(len!=10||t.iso_count>=ACPI806_MAX_ISO)return 0;
   struct acpi806_override v={(uint32_t)e[2],(uint32_t)e[3],le32(e+4),le16(e+8)};
   if(v.bus!=0||v.source>=16|| (v.flags&0xfff0u) || (v.flags&3u)==2u || ((v.flags>>2)&3u)==2u)return 0;
   for(uint32_t j=0;j<t.iso_count;j++)if(t.iso[j].source==v.source)return 0;
   t.iso[t.iso_count++]=v;
  }else if(type==5){
   if(len!=12)return 0;
   uint64_t addr=le64(e+4);
   if(!addr || addr>UINT32_MAX || (addr&4095u))return 0;
   t.lapic_physical=(uint32_t)addr;
  }else if(type==9){
   if(len!=16)return 0;
   if(le32(e+8)&1u){if(++t.enabled_lapics>256&&!full)return 0;}
  }
  i+=len;
 }
 if(t.ioapic_count==0||t.enabled_lapics==0)return 0;
 *out=t;return 1;
}

int acpi806_madt(const uint8_t *p,size_t n,struct acpi806_topology *out){return madt(p,n,out,0);}
int acpi806_madt_full(const uint8_t *p,size_t n,struct acpi806_topology *out){return madt(p,n,out,1);}
int acpi806_madt_cpu_ids(const uint8_t *p,size_t n,int (*visit)(void *,uint32_t),void *ctx){
 struct acpi806_topology t;
 if(!visit||!acpi806_madt_full(p,n,&t))return 0;
 /* The entire length/checksum and every entry were checked before calling
  * the visitor. A disabled or merely online-capable CPU is not enabled. */
 for(size_t i=44;i<n;i+=p[i+1]){
  const uint8_t *e=p+i;
  if(e[0]==0&&(le32(e+4)&1u)&&!visit(ctx,e[3]))return 0;
  if(e[0]==9&&(le32(e+8)&1u)&&!visit(ctx,le32(e+4)))return 0;
 }
 return 1;
}
