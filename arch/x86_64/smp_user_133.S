/* CPU-local CPL3 bridge for the SMP acceptance image (MS x64, legacy FP).
 * All offsets are asserted in smp_user_133.inc. GS base is kernel-owned;
 * FSGSBASE and PCID/PGE are refused. Legacy FP and integer user slices with an owned timer return. */
.text
.globl su133_enter,su133_call,su133_pf,su133_code,su133_exit_pc,su133_fault_pc,su133_code_end,su133_timer,su133_spin_begin,su133_spin_end,su133_ready,su133_ready_pc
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
    mov 264(%rcx),%rax
    fxsave64 (%rax)
    mov 272(%rcx),%rax
    fxrstor64 (%rax)
    mov 16(%rcx),%rax
    mov %rax,%cr3
    cmpq $0,256(%rcx)
    jne 3f
    pushq $0x2b
    movabs $0x200000003000,%rax
    push %rax
    /* Initial entry has IF clear. The ready trap proves the register setup
     * before the local timer is armed and the resumed frame enables IF. */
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
3:  pushq 128(%rcx)
    pushq 120(%rcx)
    pushq 112(%rcx)
    pushq 104(%rcx)
    pushq 96(%rcx)
    mov 136(%rcx),%rax
    mov 152(%rcx),%rdx
    mov 160(%rcx),%rbx
    mov 168(%rcx),%rbp
    mov 176(%rcx),%rsi
    mov 184(%rcx),%rdi
    mov 192(%rcx),%r8
    mov 200(%rcx),%r9
    mov 208(%rcx),%r10
    mov 216(%rcx),%r11
    mov 224(%rcx),%r12
    mov 232(%rcx),%r13
    mov 240(%rcx),%r14
    mov 248(%rcx),%r15
    mov 144(%rcx),%rcx
    swapgs
    iretq
su133_timer:
    pushq $0
    pushq $224
    jmp 1f
su133_ready:
    pushq $0
    pushq $129
    jmp 1f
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
    mov %rax,%gs:136
    mov %rcx,%gs:144
    mov %rdx,%gs:152
    mov %rbx,%gs:160
    mov %rbp,%gs:168
    mov %rsi,%gs:176
    mov %rdi,%gs:184
    mov %r8,%gs:192
    mov %r9,%gs:200
    mov %r10,%gs:208
    mov %r11,%gs:216
    mov %r12,%gs:224
    mov %r13,%gs:232
    mov %r14,%gs:240
    mov %r15,%gs:248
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
    mov %gs:272,%rax
    fxsave64 (%rax)
    mov %gs:264,%rax
    fxrstor64 (%rax)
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
    /* Observe the fresh context before writing a per-process signature. */
    movdqu %xmm0,-48(%rsp)
    movdqu %xmm15,-64(%rsp)
    fnstcw -66(%rsp)
    stmxcsr -72(%rsp)
    fnstsw -74(%rsp)
    movq %rax,%xmm0
    mov %rax,%r11
    not %r11
    movq %r11,%xmm15
    fld1
    movl $0x3f80,-80(%rsp)
    ldmxcsr -80(%rsp)
    test %rdx,%rdx
    jnz su133_fault_pc
    mov %rax,%r9
    mov %rax,%r10
    not %r10
    int $0x81
su133_ready_pc:
su133_spin_begin:
5:  pause
    cmpq $0,-16(%rsp)
    je 5b
    mov %r9,%r11
    not %r11
    cmp %r10,%r11
    jne 6f
    cmp %rax,%r9
    jne 6f
su133_spin_end:
    int $0x80
su133_exit_pc:
    ud2
6:  ud2
su133_fault_pc:
    mov (%rdx),%rax
    ud2
su133_code_end:
