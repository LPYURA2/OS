/* Relocation-free SIPI page. Parameters live in the separate RW/NX page
 * immediately following this RX page. xAPIC bootstrap only, no firmware ABI
 * calls or user state. The BSP never reuses a mailbox until AP receipt. */
.text
.p2align 4
.globl smp133_trampoline,smp133_trampoline_end,smp133_pm,smp133_lm,smp133_gdt,smp133_gdt_end
smp133_trampoline:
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
smp133_pm:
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
smp133_lm:
    mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    lidt 0x1028(%rbx)
    mov 0x1038(%rbx),%rsp
    and $-16,%rsp
    sub $32,%rsp
    mov 0x1048(%rbx),%rcx
    call *0x1040(%rbx)
1:  cli
    hlt
    jmp 1b
.p2align 3
smp133_gdt:
    .quad 0
    .quad 0x00cf9b000000ffff
    .quad 0x00cf93000000ffff
    .quad 0x00af9b000000ffff
smp133_gdt_end:
smp133_trampoline_end:

/* Microsoft x64: root, new stack top, mailbox, entry. No old-stack access
 * after CR3. Interrupts stay disabled, own GDT/IDT, no firmware continuation. */
.globl smp133_enter,smp133_trap
smp133_enter:
    cli
    cld
    mov %rdx,%rsp
    and $-16,%rsp
    lgdt 24(%r8)
    lidt 40(%r8)
    mov %cr4,%rax
    and $-129,%rax
    mov %rax,%cr4
    mov %cr0,%rax
    or $0x10000,%rax
    mov %rax,%cr0
    mov %rcx,%cr3
    pushq $0x18
    lea 2f(%rip),%rax
    push %rax
    lretq
2:  mov $0x10,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    sub $32,%rsp
    call *%r9
smp133_trap:
3:  cli
    hlt
    jmp 3b

/* Cooperative integer context switch. MS x64 for EFI; SysV for native host
 * tests. The build prohibits SIMD/FP and red zone; no interrupt frames. */
#ifdef _WIN32
#define FROM %rcx
#define TO %rdx
#else
#define FROM %rdi
#define TO %rsi
#endif
.globl st133_switch,st133_bootstrap
st133_switch:
    mov FROM,%r8
    mov TO,%r9
    mov %rsp,0(%r8)
    mov %rbx,8(%r8)
    mov %rbp,16(%r8)
    mov %rdi,24(%r8)
    mov %rsi,32(%r8)
    mov %r12,40(%r8)
    mov %r13,48(%r8)
    mov %r14,56(%r8)
    mov %r15,64(%r8)
    mov 8(%r9),%rbx
    mov 16(%r9),%rbp
    mov 24(%r9),%rdi
    mov 32(%r9),%rsi
    mov 40(%r9),%r12
    mov 48(%r9),%r13
    mov 56(%r9),%r14
    mov 64(%r9),%r15
    mov 0(%r9),%rsp
    ret
st133_bootstrap:
#ifdef _WIN32
    sub $40,%rsp
    mov %r12,%rcx
#else
    sub $8,%rsp
    mov %r12,%rdi
#endif
    call *%r13
    ud2
#ifndef _WIN32
.section .note.GNU-stack,"",@progbits
#endif
