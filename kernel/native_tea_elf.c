#include <styleos/native_tea_elf.h>

/* Minimal SHA-256 for bounded executable-byte verification. This code does
 * not authenticate a package author and does not parse a .tea ZIP itself. */
#include <styleos/sha256.h>
static uint16_t le16(const uint8_t *p){return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|
                                         (uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t *p){return (uint64_t)le32(p)|((uint64_t)le32(p+4)<<32);}

void nte_sha256(const uint8_t *input,size_t bytes,uint8_t out[32])
{styleos_sha256(input,bytes,out);}

static bool nte_span(const void *ptr,size_t n){
 return ptr&&n&&n<=UINTPTR_MAX-(uintptr_t)ptr;
}
static bool nte_distinct(const void *a,size_t n,const void *b,size_t m){
 return nte_span(a,n)&&nte_span(b,m)&&
  ((uintptr_t)a+n<=(uintptr_t)b||(uintptr_t)b+m<=(uintptr_t)a);
}
static enum nte_status load_page(const uint8_t *elf,size_t elf_bytes,
                                  const uint8_t hash[32],uint8_t *page,
                                  size_t page_bytes,struct nte_loaded *loaded,bool allow_entry_offset)
{
    if(!elf || !hash || !page || !loaded || page_bytes!=NTE_PAGE ||
       elf_bytes<120u || elf_bytes>16u*1024u*1024u ||
       (uintptr_t)page%NTE_PAGE) return NTE_ARGUMENT;
    if(allow_entry_offset&&(
       (uintptr_t)loaded%_Alignof(struct nte_loaded)||
       !nte_distinct(page,page_bytes,elf,elf_bytes)||
       !nte_distinct(page,page_bytes,hash,32)||
       !nte_distinct(loaded,sizeof *loaded,page,page_bytes)||
       !nte_distinct(loaded,sizeof *loaded,elf,elf_bytes)||
       !nte_distinct(loaded,sizeof *loaded,hash,32)))return NTE_ARGUMENT;
    if(elf[0]!=127u || elf[1]!='E' || elf[2]!='L' || elf[3]!='F' ||
       elf[4]!=2u || elf[5]!=1u || elf[6]!=1u ||
       le16(elf+16)!=2u || le16(elf+18)!=62u || le32(elf+20)!=1u ||
       le16(elf+52)!=64u || le16(elf+54)!=56u || le16(elf+56)!=1u)
        return NTE_FORMAT;
    const uint64_t phoff=le64(elf+32),entry=le64(elf+24);
    if(phoff<64u || phoff>elf_bytes || elf_bytes-phoff<56u)return NTE_BOUNDS;
    const uint8_t *ph=elf+(size_t)phoff;
    const uint32_t type=le32(ph),flags=le32(ph+4);
    const uint64_t offset=le64(ph+8),vaddr=le64(ph+16);
    const uint64_t filesz=le64(ph+32),memsz=le64(ph+40),align=le64(ph+48);
    if(type!=1u || flags!=5u || vaddr!=NTE_USER_CODE_VA ||
       (!allow_entry_offset&&entry!=NTE_USER_CODE_VA) || align!=NTE_PAGE ||
       filesz==0 || filesz>memsz || memsz>NTE_PAGE)
        return NTE_RIGHTS;
    if(entry<vaddr||entry-vaddr>=filesz)return NTE_RIGHTS;
    if(offset>elf_bytes || filesz>elf_bytes-offset ||
       (offset&(NTE_PAGE-1u)) || memsz>UINT32_MAX) return NTE_BOUNDS;
    uint8_t actual[32];nte_sha256(elf,elf_bytes,actual);
    unsigned difference=0;
    for(unsigned j=0;j<32;j++)difference|=actual[j]^hash[j];
    if(difference)return NTE_HASH;
    /* Validation is complete. No write to page/loaded on any rejection. */
    for(size_t i=0;i<NTE_PAGE;i++)page[i]=0;
    for(size_t i=0;i<(size_t)filesz;i++)page[i]=elf[offset+i];
    *loaded=(struct nte_loaded){entry,(uint32_t)filesz,(uint32_t)memsz};
    return NTE_OK;
}

enum nte_status nte_load_x64_page(const uint8_t *elf,size_t bytes,const uint8_t hash[32],uint8_t *page,size_t page_bytes,struct nte_loaded *loaded){
 return load_page(elf,bytes,hash,page,page_bytes,loaded,false);
}
enum nte_status nte_load_x64_image(const uint8_t *elf,size_t bytes,const uint8_t hash[32],uint8_t *page,size_t page_bytes,struct nte_loaded *loaded){
 return load_page(elf,bytes,hash,page,page_bytes,loaded,true);
}

enum nte_status nte_load_x64_reader(nte_sector_read read,void *opaque,uint32_t lba,uint32_t sectors,
 size_t bytes,const uint8_t hash[32],uint8_t *scratch,size_t scratch_bytes,
 uint8_t *page,size_t page_bytes,struct nte_loaded *loaded)
{
 if(!read||bytes<120||bytes>8192||page_bytes!=NTE_PAGE||
    (uintptr_t)page%NTE_PAGE||(uintptr_t)loaded%_Alignof(struct nte_loaded))return NTE_ARGUMENT;
 const size_t blocks=(bytes+511)/512,extent=blocks*512;
 if(lba>=sectors||blocks>sectors-lba||scratch_bytes<extent||
    !nte_distinct(scratch,extent,hash,32)||
    !nte_distinct(scratch,extent,page,page_bytes)||
    !nte_distinct(scratch,extent,loaded,sizeof *loaded)||
    !nte_distinct(page,page_bytes,hash,32)||
    !nte_distinct(loaded,sizeof *loaded,page,page_bytes)||
    !nte_distinct(loaded,sizeof *loaded,hash,32))return NTE_ARGUMENT;
 for(size_t i=0;i<blocks;i++)if(!read(opaque,lba+(uint32_t)i,scratch+i*512))return NTE_BOUNDS;
 return nte_load_x64_image(scratch,bytes,hash,page,page_bytes,loaded);
}
