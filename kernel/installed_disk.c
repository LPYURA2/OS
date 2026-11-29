#include <styleos/installed_disk.h>

enum { GPT_ENTRIES=128, GPT_ARRAY_SECTORS=32, SECTOR=512 };
/* UUID byte order follows the EFI on-disk convention. The final byte of
 * StyleOS type GUIDs identifies selector metadata, A, B and data. */
static const uint8_t type_ids[INST_ROLES][16]={
    {0x28,0x73,0x2a,0xc1,0x1f,0xf8,0xd2,0x11,0xba,0x4b,0x00,0xa0,0xc9,0x3e,0xc9,0x3b},
    {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,0x01,0x34,0x69,0x10,0x8d,0x71,0x01},
    {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,0x01,0x34,0x69,0x10,0x8d,0x71,0x02},
    {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,0x01,0x34,0x69,0x10,0x8d,0x71,0x03},
    {0xd5,0x21,0x39,0x7c,0xa2,0x04,0xd7,0x47,0xb5,0x01,0x34,0x69,0x10,0x8d,0x71,0x04}
};
static uint32_t u32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint64_t u64(const uint8_t *p){return u32(p)|((uint64_t)u32(p+4)<<32);}
static bool equal(const uint8_t *p,const uint8_t *q,size_t n){
    for(size_t i=0;i<n;++i)if(p[i]!=q[i])return false;
    return true;
}
static bool zero(const uint8_t *p,size_t n){
    for(size_t i=0;i<n;++i)if(p[i])return false;
    return true;
}
static uint32_t crc(uint32_t state,const uint8_t *p,size_t n){
    while(n--){
        state^=*p++;
        for(unsigned k=0;k<8;++k)state=(state>>1)^((state&1)?UINT32_C(0xedb88320):0);
    }
    return state;
}
static bool checksum(uint8_t *p,unsigned length,unsigned at){
    uint32_t stored=u32(p+at);
    for(unsigned i=0;i<4;++i)p[at+i]=0;
    return stored==~crc(UINT32_MAX,p,length);
}
static bool replica(installed_read read,void *ctx,uint64_t sectors,bool backup,
                    struct installed_disk *layout,uint32_t *array_crc){
    uint64_t last=sectors-1, here=backup?last:1, other=backup?1:last;
    uint64_t array=backup?last-GPT_ARRAY_SECTORS:2;
    uint8_t block[SECTOR];
    if(!read(ctx,here,block)||!equal(block,(const uint8_t *)"EFI PART",8)||
       u32(block+8)!=0x10000||u32(block+12)!=92||!checksum(block,92,16)||
       !zero(block+20,4)||u64(block+24)!=here||u64(block+32)!=other||
       u64(block+40)!=34||u64(block+48)!=last-33||zero(block+56,16)||
       u64(block+72)!=array||u32(block+80)!=GPT_ENTRIES||u32(block+84)!=128)return false;
    uint32_t wanted=u32(block+88),running=UINT32_MAX;
    for(unsigned i=0;i<16;++i)layout->id[i]=block[56+i];
    uint64_t next=34;
    for(unsigned i=0;i<GPT_ARRAY_SECTORS;++i){
        if(!read(ctx,array+i,block))return false;
        running=crc(running,block,sizeof block);
        for(unsigned row=0;row<4;++row){
            unsigned role=i*4+row;
            const uint8_t *p=block+128*row;
            if(role>=INST_ROLES){if(!zero(p,128))return false;continue;}
            uint64_t first=u64(p+32),end=u64(p+40);
            if(!equal(p,type_ids[role],16)||zero(p+16,16)||equal(p+16,layout->id,16)||
               first<next||end<first||end>last-33||(first%2048)||u64(p+48)!=0)return false;
            for(unsigned j=0;j<role;++j)if(equal(p+16,layout->part[j].id,16))return false;
            struct installed_part *part=&layout->part[role];
            part->first=first;part->sectors=end-first+1;
            for(unsigned j=0;j<16;++j)part->id[j]=p[16+j];
            next=end+1;
        }
    }
    if(~running!=wanted||layout->part[INST_CONTROL].sectors<3||
       layout->part[INST_SYSTEM_A].sectors!=layout->part[INST_SYSTEM_B].sectors)return false;
    *array_crc=wanted;
    return true;
}
bool installed_disk_open(installed_read read,void *ctx,uint64_t sectors,struct installed_disk *out){
    if(!read||!out||sectors<68)return false;
    uint8_t mbr[SECTOR];
    uint64_t covered=sectors-1;
    if(!read(ctx,0,mbr)||mbr[510]!=0x55||mbr[511]!=0xaa||mbr[446]!=0||mbr[450]!=0xee||
       u32(mbr+454)!=1||u32(mbr+458)!=(covered>UINT32_MAX?UINT32_MAX:(uint32_t)covered)||
       !zero(mbr+462,48))return false;
    struct installed_disk a={0},b={0};
    uint32_t ca=0,cb=0;
    bool primary=replica(read,ctx,sectors,false,&a,&ca);
    bool backup=replica(read,ctx,sectors,true,&b,&cb);
    if(!primary&&!backup)return false;
    if(primary&&backup){
        if(ca!=cb||!equal(a.id,b.id,16))return false;
        for(unsigned i=0;i<INST_ROLES;++i){
            const struct installed_part *x=&a.part[i],*y=&b.part[i];
            if(x->first!=y->first||x->sectors!=y->sectors||!equal(x->id,y->id,16))return false;
        }
    }
    *out=primary?a:b;
    out->redundant=primary&&backup;
    return true;
}
static bool volume_header(installed_read read,void *ctx,const struct installed_part *part,
                          unsigned copy,struct pv64_geometry *out){
    uint8_t p[SECTOR];
    if(!read(ctx,part->first+copy,p)||!equal(p,(const uint8_t *)"STYPGV01",8)||
       u32(p+8)!=1||u32(p+12)!=SECTOR||u64(p+16)!=part->sectors||
       !equal(p+48,part->id,16)||!zero(p+68,SECTOR-68)||!checksum(p,SECTOR,64))return false;
    uint64_t length=part->sectors-2,dir=u64(p+24),inode=u64(p+32),data_start=u64(p+40);
    if(length<2||dir<18||(dir-2)%16||inode<18||(inode-2)%16||
       dir>length-2||inode>length-2-dir||!data_start||data_start>=length-2-dir-inode)return false;
    *out=(struct pv64_geometry){.start=2,.sectors=length,.dir_sectors=dir,.inode_sectors=inode,.data_start=data_start};
    return true;
}
bool installed_volume_open(installed_read read,void *ctx,const struct installed_part *part,
                           struct pv64_geometry *out,bool *redundant){
    if(!read||!part||!out||!redundant||part->sectors<4||part->first>UINT64_MAX-part->sectors||
       zero(part->id,16))return false;
    struct pv64_geometry a,b;
    bool first=volume_header(read,ctx,part,0,&a),second=volume_header(read,ctx,part,1,&b);
    if(!first&&!second)return false;
    if(first&&second&&(a.dir_sectors!=b.dir_sectors||a.inode_sectors!=b.inode_sectors||a.data_start!=b.data_start))return false;
    *out=first?a:b;*redundant=first&&second;
    return true;
}
