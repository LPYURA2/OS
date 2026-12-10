#include <styleos/native_tea_local_133.h>
struct scan {const uint8_t *p;size_t n;};
static bool lit(struct scan *s,const char *t){
 size_t n=0;while(t[n])n++;if(n>s->n)return false;
 for(size_t i=0;i<n;i++)if(s->p[i]!=(uint8_t)t[i])return false;
 s->p+=n;s->n-=n;return true;
}
static bool lower(uint8_t c){return c>='a'&&c<='z';}
static bool digit(uint8_t c){return c>='0'&&c<='9';}
static bool app_id(struct scan *s){
 unsigned parts=0;
 do {if(!s->n||!lower(*s->p)||parts==8)return false;parts++;
  do{s->p++;s->n--;}while(s->n&&(lower(*s->p)||digit(*s->p)||*s->p=='_'));
 }while(lit(s,"."));return parts>=2&&lit(s,"\"");
}
static bool version(struct scan *s){
 for(unsigned i=0;i<3;i++){
  if(!s->n||!digit(*s->p))return false;
  if(*s->p=='0'){s->p++;s->n--;if(s->n&&digit(*s->p))return false;}
  else do{s->p++;s->n--;}while(s->n&&digit(*s->p));
  if(i<2&&!lit(s,"."))return false;
 }return lit(s,"\"");
}
/* Canonical JSON emitted by SDK: UTF-8, only quote/backslash escapes in
 * display names. Control characters (including escaped controls) refused. */
static bool title(struct scan *s,char out[NTR104_NAME]){
 size_t used=0;
 while(s->n){uint8_t c=*s->p++;s->n--;
  if(c=='"'){out[used]=0;return used!=0;}
  if(c=='\\'){if(!s->n)return false;c=*s->p++;s->n--;if(c!='"'&&c!='\\')return false;}
  if(c<32||c==127||used==NTR104_NAME-1)return false;
  out[used++]=(char)c;
  if(c>=128){unsigned k;uint32_t cp;
   if(c>=0xc2&&c<=0xdf){k=1;cp=c&31u;}else if(c>=0xe0&&c<=0xef){k=2;cp=c&15u;}else if(c>=0xf0&&c<=0xf4){k=3;cp=c&7u;}else return false;
   if(s->n<k||k>NTR104_NAME-1-used)return false;
   unsigned count=k;while(k--){uint8_t x=*s->p++;s->n--;if((x&0xc0)!=0x80)return false;cp=(cp<<6)|(x&63u);out[used++]=(char)x;}
   if((count==1&&cp<0x80)||(count==2&&cp<0x800)||(count==3&&cp<0x10000)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||(cp>=0x80&&cp<=0x9f))return false;
  }
 }return false;
}
static bool manifest(const struct ntp105_view *v,struct nta133_review *r){
 struct scan s={v->manifest,v->manifest_bytes};
 if(!lit(&s,"{\"architecture\":\"x86_64\",\"entry\":\"bin/x86_64/app.elf\",\"format\":\"styleos.tea\",\"id\":\"")||!app_id(&s)||!lit(&s,",\"name\":\"")||!title(&s,r->title)||!lit(&s,",\"permissions\":[],\"schema_version\":1,\"sha256\":\""))return false;
 static const char hex[]="0123456789abcdef";
 for(unsigned i=0;i<32;i++){
  if(s.n<2||s.p[0]!=(uint8_t)hex[r->elf_sha[i]>>4]||s.p[1]!=(uint8_t)hex[r->elf_sha[i]&15])return false;
  s.p+=2;s.n-=2;
 }
 return lit(&s,"\",\"version\":\"")&&version(&s)&&lit(&s,"}\n")&&!s.n;
}
static bool apart(const void *p,size_t n,const void *q,size_t m){
 return p&&q&&n&&m&&n<=UINTPTR_MAX-(uintptr_t)p&&m<=UINTPTR_MAX-(uintptr_t)q&&((uintptr_t)p+n<=(uintptr_t)q||(uintptr_t)q+m<=(uintptr_t)p);
}
enum nta133_status nta133_review_local(const uint8_t *p,size_t n,struct nta133_review *out){
 if(!apart(p,n,out,sizeof *out))return NTA133_INVALID;
 struct ntp105_view v;struct nta133_review r={0};
 if(ntp105_inspect(p,n,&v)!=NTP_OK)return NTA133_PACKAGE;
 nte_sha256(p,n,r.package_sha);nte_sha256(v.elf,v.elf_bytes,r.elf_sha);
 if(!manifest(&v,&r)||nai75_inspect(v.elf,v.elf_bytes,r.elf_sha,0,&r.layout)!=NTE_OK)return NTA133_PACKAGE;
 *out=r;return NTA133_OK;
}
enum nta133_status nta133_admit_local(struct ntr104_registry *reg,const uint8_t *p,size_t n,const uint8_t approved[32],bool unsigned_only,bool consent,unsigned *slot){
 if(!ntr104_external(reg,p,n)||!ntr104_external(reg,approved,32)||!ntr104_external(reg,slot,sizeof *slot)||!apart(p,n,slot,sizeof *slot)||!apart(approved,32,slot,sizeof *slot))return NTA133_INVALID;
 if(!consent||!unsigned_only)return NTA133_DENIED;
 struct nta133_review r;enum nta133_status rc=nta133_review_local(p,n,&r);if(rc!=NTA133_OK)return rc;
 unsigned diff=0;for(unsigned i=0;i<32;i++)diff|=approved[i]^r.package_sha[i];if(diff)return NTA133_DENIED;
 struct ntp105_view v;if(ntp105_inspect(p,n,&v)!=NTP_OK)return NTA133_PACKAGE;
 struct nts_pin pin={r.package_sha,r.elf_sha,v.manifest,v.manifest_bytes,(uint32_t)n};
 switch(ntr104_register(reg,&pin,r.title,false,slot)){
 case NTR104_OK:return NTA133_OK;case NTR104_DUPLICATE:return NTA133_DUPLICATE;case NTR104_FULL:return NTA133_RESOURCE;default:return NTA133_INVALID;
 }
}
