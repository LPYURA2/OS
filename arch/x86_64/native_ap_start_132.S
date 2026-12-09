/* Installed post-EBS INIT/SIPI bridge. Relocation-free first page, writable
 * mailbox in next page, low CR3 clone in third page. The real root can be
 * above 4 GiB: the long-mode instruction switches to it before the stack
 * or C entry is touched. No firmware calls or inherited AP descriptors. */
.text
.p2align 4
.globl s132_ap_blob,s132_ap_blob_end,s132_ap_pm,s132_ap_lm,s132_ap_gdt,s132_ap_gdt_end
s132_ap_blob:
.code16
    cli
    cld
    mov %cs,%ax
    mov %ax,%ds
    movzwl %ax,%ebx
    shll $4,%ebx
    lgdtl 0x1018
    mov %cr0,%eax
    orl $1,%eax
    mov %eax,%cr0
    ljmpl *0x1004
.code32
s132_ap_pm:
    mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    mov $0x20,%eax
    mov %eax,%cr4
    mov 0x1000(%ebx),%eax
    mov %eax,%cr3
    mov $0xc0000080,%ecx
    rdmsr
    or $0x900,%eax
    wrmsr
    mov %cr0,%eax
    and $0x9fffffff,%eax
    or $0x80010001,%eax
    mov %eax,%cr0
    ljmp *0x100c(%ebx)
.code64
s132_ap_lm:
    mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    lidt 0x1028(%rbx)
    mov 0x1050(%rbx),%rax
    mov %rax,%cr3
    mov 0x1038(%rbx),%rsp
    and $-16,%rsp
    sub $32,%rsp
    mov 0x1048(%rbx),%rcx
    call *0x1040(%rbx)
1:  cli
    hlt
    jmp 1b
.p2align 3
s132_ap_gdt:
    .quad 0
    .quad 0x00cf9b000000ffff
    .quad 0x00cf93000000ffff
    .quad 0x00af9b000000ffff
s132_ap_gdt_end:
s132_ap_blob_end:
.globl s132_ap_halt
s132_ap_halt:
    cli
2:  hlt
    jmp 2b

/* MS x64: descriptor, kernel CS, kernel SS, TSS selector. */
.globl s132_ap_install_gdt
s132_ap_install_gdt:
    lgdt (%rcx)
    pushq %rdx
    leaq 3f(%rip),%rax
    pushq %rax
    lretq
3:  movw %r8w,%ss
    movw %r8w,%ds
    movw %r8w,%es
    ltr %r9w
    ret
