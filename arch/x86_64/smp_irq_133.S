/* Isolated ring-0 timer adapter. Full integer frame on the current thread
 * stack; no IST/TSS transition, no FP/SIMD, no red zone, no nested IRQs.
 * Separate object: external handler relocation must never enter SIPI blob. */
.text
.globl smp133_timer_irq,smp133_spurious_irq,smp133_irq_spin,smp133_spin_begin,smp133_spin_end
smp133_timer_irq:
    testb $3,8(%rsp)
    jnz su133_timer
    cld
    push %rax
    push %rcx
    push %rdx
    push %rbx
    push %rbp
    push %rsi
    push %rdi
    push %r8
    push %r9
    push %r10
    push %r11
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp,%r12
    and $-16,%rsp
    sub $32,%rsp
    mov %r12,%rcx
    call smp133_timer_dispatch
    mov %r12,%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %r11
    pop %r10
    pop %r9
    pop %r8
    pop %rdi
    pop %rsi
    pop %rbp
    pop %rbx
    pop %rdx
    pop %rcx
    pop %rax
    iretq
smp133_spurious_irq:
    iretq

/* MS x64: counter, target, TSC deadline, cookie. No voluntary yield.
 * IRQ is permitted only inside these bounds; interrupted volatile registers
 * include the counter pointer, deadline, cookie and its complement. */
smp133_irq_spin:
    push %rsi
    mov %rdx,%rsi
    mov %r9,%r10
    not %r10
smp133_spin_begin:
    sti
1:  pause
    mov %r9,%rax
    not %rax
    cmp %rax,%r10
    jne 3f
    cmp %rsi,(%rcx)
    jae 2f
    rdtsc
    shl $32,%rdx
    or %rdx,%rax
    cmp %r8,%rax
    jb 1b
3:  xor %eax,%eax
    jmp 4f
2:  mov %r9,%rax
4:  cli
smp133_spin_end:
    pop %rsi
    ret
