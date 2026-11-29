#include <styleos/trial_watchdog.h>
#include <stdint.h>
#include <stdbool.h>
#include <styleos/arch.h>

/* Register contract: Intel 6300ESB WDT, QEMU i6300esb model.
 * Restrict to existing TCG/Q35 platform and the explicitly provisioned
 * root-bus function. Never probe BAR sizes or touch an unknown device. */
static uint32_t in32(uint16_t p){uint32_t v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p):"memory");return v;}
static uint16_t in16(uint16_t p){uint16_t v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p):"memory");return v;}
static uint8_t in8(uint16_t p){uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p):"memory");return v;}
static void out32(uint16_t p,uint32_t v){__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p):"memory");}
static void out16(uint16_t p,uint16_t v){__asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p):"memory");}
static void out8(uint16_t p,uint8_t v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p):"memory");}
static uint64_t irq_save(void){
    uint64_t f;__asm__ volatile("pushfq; popq %0; cli":"=r"(f)::"memory");return f;
}
static void irq_restore(uint64_t f){if(f&512)__asm__ volatile("sti":::"memory");}
static void select(unsigned dev,unsigned off){out32(0xcf8,UINT32_C(0x80000000)|(dev<<11)|(off&0xfcu));}
static uint32_t cfg(unsigned dev,unsigned off){select(dev,off);return in32(0xcfc);}
static bool platform(void){
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1),"2"(0));
    if(!(c&(1u<<31)))return false;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(0x40000000),"2"(0));
    return b==0x54474354u&&c==0x43544743u&&d==0x47435447u;
}
static enum tw_result identify(void){
    if(cfg(31,0)!=0x29188086u||(cfg(31,8)>>16)!=0x0601)return TW_ABSENT;
    uint32_t id=cfg(6,0);
    if(id!=0x25ab8086u)return TW_ABSENT;
    /* Only the explicitly provisioned normal PCI function. */
    if(((cfg(6,12)>>16)&0x7fu)!=0)return TW_REFUSED;
    return TW_OK;
}
static uint8_t lock_state(void){select(6,0x68);return in8(0xcfc);}
static void lock_set(uint8_t v){select(6,0x68);out8(0xcfc,v);}
static enum tw_result finish(uint32_t old,uint64_t flags,enum tw_result r){
    out32(0xcf8,old);if(in32(0xcf8)!=old)r=TW_REFUSED;
    irq_restore(flags);return r;
}
static void unlock(volatile uint16_t *reload){*reload=0x80;*reload=0x86;}
static void receipt(const char *name,uint32_t value){
    static const char hex[]="0123456789abcdef";
    arch_puts("STYLEOS AB PCI WATCHDOG ");arch_puts(name);arch_puts(" 0x");
    for(int i=28;i>=0;i-=4)arch_putc(hex[(value>>i)&15u]);
    arch_putc('\n');
}
static enum tw_result reject(uint32_t old,uint64_t flags,const char *reason,uint32_t value){
    receipt(reason,value);return finish(old,flags,TW_REFUSED);
}
enum tw_result tw_arm(void){
    if(!platform())return TW_ABSENT;
    uint64_t flags=irq_save();uint32_t old=in32(0xcf8);
    enum tw_result r=identify();
    if(r!=TW_OK)return finish(old,flags,r);
    /* Refuse to take over a locked or already-running watchdog. */
    uint8_t state=lock_state();
    if(state&7u)return reject(old,flags,"lock-state",state);
    uint32_t bar=cfg(6,0x10);
    receipt("BAR",bar);
    if((bar&15u)||bar<UINT32_C(0x80000000)||bar>=UINT32_C(0xfec00000))
        return reject(old,flags,"bad-BAR",bar);
    select(6,4);
    uint16_t command=in16(0xcfc);
    receipt("command-before",command);
    if(!(command&2u))return reject(old,flags,"memory-decode-off",command);
    /* OVMF can enable bus mastering by default even for devices without
     * DMA. This verified QEMU model has only a 16-byte MMIO watchdog.
     * Disable that bit with a 16-bit command write; never touch status. */
    if(command&4u)out16(0xcfc,(uint16_t)(command&~4u));
    uint16_t checked=in16(0xcfc);
    if(checked!=(uint16_t)(command&~4u))return reject(old,flags,"command-readback",checked);
    receipt("command-after",checked);
    /* QEMU 8.2.2 uses ESB_WDT_INTTYPE=0x11, not the physical
     * two-bit field 0x03. Writing disabled=3 reads back 1 in this
     * model, which is neither IRQ (0) nor SMI (2).
     * Require reset enabled, slow clock and the exact modeled mode.
     * This branch is only for the verified TCG virtual device. */
    select(6,0x60);out16(0xcfc,3);
    uint16_t config=in16(0xcfc);
    receipt("config",config);
    if(config!=1u)return reject(old,flags,"config-readback",config);
    volatile uint32_t *timers=(volatile uint32_t *)(uintptr_t)bar;
    volatile uint16_t *reload=(volatile uint16_t *)(uintptr_t)(bar+12u);
    /* Two approximately 20.13-second stages: preload 20480 times
     * 32768 times 30 ns in QEMU 8.2.2. No stage-one interrupt. */
    unlock(reload);timers[0]=40u<<9;
    unlock(reload);timers[1]=40u<<9;
    unlock(reload);*reload=0x300;
    lock_set(2);
    state=lock_state();
    if((state&7u)!=2u)return reject(old,flags,"enable-readback",state);
    return finish(old,flags,TW_OK);
}
enum tw_result tw_disarm(void){
    if(!platform())return TW_ABSENT;
    uint64_t flags=irq_save();uint32_t old=in32(0xcf8);
    enum tw_result r=identify();
    if(r!=TW_OK)return finish(old,flags,r);
    uint8_t state=lock_state();
    if(state&5u)return finish(old,flags,TW_REFUSED);
    if(state&2u)lock_set(0);
    r=(lock_state()&7u)==0?TW_OK:TW_REFUSED;
    return finish(old,flags,r);
}
