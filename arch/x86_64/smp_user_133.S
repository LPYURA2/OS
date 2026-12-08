/* CPU-local CPL3 bridge for the SMP acceptance image (MS x64, integer only).
 * All offsets are asserted in smp_user_133.inc. GS base is kernel-owned;
 * FSGSBASE and PCID/PGE are refused. No interrupt-enabled user slices yet. */
.text
.globl su133_enter,su133_call,su133_pf,su133_code,su133_exit_pc,su133_fault_pc,su133_code_end
su133_enter:
    push %rbx
    push %rbp
    push %rdi
    push %rsi
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp,0(%rcx)
    mov %cr0,%rax
    mov %rax,24(%rcx)
    or $8,%rax
    mov %rax,%cr0
    mov 16(%rcx),%rax
    mov %rax,%cr3
    pushq $0x2b
    movabs $0x200000003000,%rax
    push %rax
    pushq $2
    pushq $0x23
    movabs $0x200000000000,%rax
    push %rax
    mov 32(%rcx),%rax
    mov 40(%rcx),%rdx
    xor %ebx,%ebx
    xor %ecx,%ecx
    xor %ebp,%ebp
    xor %edi,%edi
    xor %esi,%esi
    xor %r8d,%r8d
    xor %r9d,%r9d
    xor %r10d,%r10d
    xor %r11d,%r11d
    xor %r12d,%r12d
    xor %r13d,%r13d
    xor %r14d,%r14d
    xor %r15d,%r15d
    swapgs
    iretq
su133_call:
    pushq $0
    pushq $128
    jmp 1f
su133_pf:
    pushq $14
1:  cli
    cld
    /* Reject a kernel-origin fault; no fabricated user frame. */
    cmpq $0x23,24(%rsp)
    jne 2f
    swapgs
    mov %rax,%gs:48
    mov %cr3,%rax
    cmp %gs:16,%rax
    jne 2f
    mov %rax,%gs:56
    mov %cr2,%rax
    mov %rax,%gs:64
    mov %rsp,%gs:72
    mov 0(%rsp),%rax
    mov %rax,%gs:80
    mov 8(%rsp),%rax
    mov %rax,%gs:88
    mov 16(%rsp),%rax
    mov %rax,%gs:96
    mov 24(%rsp),%rax
    mov %rax,%gs:104
    mov 32(%rsp),%rax
    mov %rax,%gs:112
    mov 40(%rsp),%rax
    mov %rax,%gs:120
    mov 48(%rsp),%rax
    mov %rax,%gs:128
    mov %gs:8,%rax
    mov %rax,%cr3
    mov %gs:24,%rax
    mov %rax,%cr0
    mov %gs:0,%rsp
    movq $0,%gs:0
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rsi
    pop %rdi
    pop %rbp
    pop %rbx
    ret
2:  cli
    hlt
    jmp 2b
/* Relocation-free user payload. The fault path attempts to read another
 * process's supervisor-only physical alias. No I/O or firmware access. */
su133_code:
    mov %rax,-8(%rsp)
    test %rdx,%rdx
    jnz su133_fault_pc
    int $0x80
su133_exit_pc:
    ud2
su133_fault_pc:
    mov (%rdx),%rax
    ud2
su133_code_end:
