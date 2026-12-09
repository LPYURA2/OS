/* CPU-local native entry/return bridge for installed runtime. MS x64 ABI.
 * Layout is asserted in native_cpu_entry_132.h. No mutable global state,
 * no C call under child CR3, no synthetic EOI. AP activation remains under
 * the existing single-CPU guard until supervisor mappings/IDT are bound. */
.text
.globl s132_cpu_enter
s132_cpu_enter:
    pushfq
    popq %rax
    testq $0x200,%rax
    jnz .Lcpu_bad
    testq $15,%rcx
    jnz .Lcpu_bad
    cmpq %rcx,0(%rcx)
    jne .Lcpu_bad
    cmpq %rcx,%gs:0
    jne .Lcpu_bad
    cmpq $0,8(%rcx)
    jne .Lcpu_bad
    cmpq $0,64(%rcx)
    jne .Lcpu_bad
    movq %cr4,%rax
    testq $0x30080,%rax /* PCIDE, FSGSBASE, PGE */
    jnz .Lcpu_bad
    movq %cr3,%rax
    cmpq 16(%rcx),%rax
    jne .Lcpu_bad
    cmpq 24(%rcx),%rax
    je .Lcpu_bad
    movq 24(%rcx),%rax
    testq %rax,%rax
    jz .Lcpu_bad
    testq $4095,%rax
    jnz .Lcpu_bad
    movq 72(%rcx),%rax
    testq %rax,%rax
    jz .Lcpu_bad
    testq $4095,%rax
    jnz .Lcpu_bad
    /* Context must return to CPL3; full selector, range and FP image checks
     * belong to the supervisor before reaching this bridge. */
    movq 352(%rcx),%rax
    andq $3,%rax
    cmpq $3,%rax
    jne .Lcpu_bad
    movq 360(%rcx),%rax
    andq $3,%rax
    cmpq $3,%rax
    jne .Lcpu_bad
    pushq %rbx
    pushq %rbp
    pushq %rdi
    pushq %rsi
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp,8(%rcx)
    xorq %rax,%rax
    movw %ss,%ax
    movq %rax,32(%rcx)
    fxsave64 544(%rcx)
    fxrstor64 1056(%rcx)
    movq %rcx,%r11
    /* IRET frame is built before switching roots, on an admitted shared
     * supervisor stack. The CPU-local record is shared, not a user page. */
    pushq 360(%r11)
    pushq 328(%r11)
    pushq 344(%r11)
    pushq 352(%r11)
    pushq 336(%r11)
    movq 24(%r11),%rax
    movq %rax,%cr3
    lfence
    rdtsc
    shlq $32,%rdx
    orq %rdx,%rax
    movq %rax,1584(%r11)
    movq 80(%r11),%rax
    movq 88(%r11),%rbx
    movq 96(%r11),%rcx
    movq 104(%r11),%rdx
    movq 112(%r11),%rsi
    movq 120(%r11),%rdi
    movq 128(%r11),%rbp
    movq 136(%r11),%r8
    movq 144(%r11),%r9
    movq 152(%r11),%r10
    movq 168(%r11),%r12
    movq 176(%r11),%r13
    movq 184(%r11),%r14
    movq 192(%r11),%r15
    movq 160(%r11),%r11
    swapgs
    iretq
.macro noerr name, vector
.globl \name
\name:
    pushq $0
    pushq $\vector
    jmp .Lcpu_trap
.endm
.macro err name, vector
.globl \name
\name:
    pushq $\vector
    jmp .Lcpu_trap
.endm
noerr s132_cpu_call,128
noerr s132_cpu_timer,0x50
noerr s132_cpu_de,0
noerr s132_cpu_db,1
noerr s132_cpu_ud,6
err s132_cpu_gp,13
err s132_cpu_pf,14
.Lcpu_trap:
    cli
    cld
    pushq %r15
    pushq %r14
    pushq %r13
    pushq %r12
    pushq %r11
    pushq %r10
    pushq %r9
    pushq %r8
    pushq %rbp
    pushq %rdi
    pushq %rsi
    pushq %rdx
    pushq %rcx
    pushq %rbx
    pushq %rax
    movq 144(%rsp),%rax
    andq $3,%rax
    cmpq $3,%rax
    jne .Lcpu_bad
    swapgs
    movq %gs:0,%rbx
    testq %rbx,%rbx
    jz .Lcpu_bad
    cmpq %rbx,0(%rbx)
    jne .Lcpu_bad
    cmpq $0,8(%rbx)
    je .Lcpu_bad
    cmpq $0,64(%rbx)
    jne .Lcpu_bad
    movq %cr3,%rax
    cmpq 24(%rbx),%rax
    jne .Lcpu_bad
    movq 144(%rsp),%rax
    cmpq 352(%rbx),%rax
    jne .Lcpu_bad
    movq 168(%rsp),%rax
    cmpq 360(%rbx),%rax
    jne .Lcpu_bad
    /* Refuse another CPU's IST or unexpected vector before capture. */
    movq 72(%rbx),%rax
    addq $3904,%rax /* 4096 - 16 - sizeof(s847_raw) */
    cmpq $128,120(%rsp)
    je .Lcpu_check_sp
    cmpq $0x50,120(%rsp)
    je .Lcpu_check_sp
    addq $12288,%rax
.Lcpu_check_sp:
    cmpq %rsp,%rax
    jne .Lcpu_bad
    movq %cr3,%rax
    movq %rax,40(%rbx)
    xorq %rax,%rax
    cmpq $14,120(%rsp)
    jne .Lcpu_no_cr2
    movq %cr2,%rax
.Lcpu_no_cr2:
    movq %rax,48(%rbx)
    movq %rsp,56(%rbx)
    lfence
    rdtsc
    shlq $32,%rdx
    orq %rdx,%rax
    movq %rax,1592(%rbx)
    movq %rsp,%rsi
    leaq 368(%rbx),%rdi
    movl $22,%ecx
    rep movsq
    fxsave64 1056(%rbx)
    fxrstor64 544(%rbx)
    /* The original kernel stack is restored only under safe CR3. No
     * access to the child IST is made after switching address spaces. */
    movq 16(%rbx),%rax
    movq %rax,%cr3
    movw 32(%rbx),%ax
    movw %ax,%ss
    movq 8(%rbx),%rsp
    movq $0,8(%rbx)
    movq $1,64(%rbx)
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rsi
    popq %rdi
    popq %rbp
    popq %rbx
    ret
/* CPU-local drain of an already pending timer interrupt under SAFE CR3.
 * All CPUs use the same immutable drain IDT; GS identifies the exact record.
 * No global drain variables or mutation of the native IDT. */
.globl s132_cpu_drain_wait,s132_cpu_drain_cli,s132_cpu_drain_entry
s132_cpu_drain_wait:
    sti
    nop
s132_cpu_drain_cli:
    cli
    ret
s132_cpu_drain_entry:
    pushq %rax
    pushq %r10
    pushq %r11
    leaq s132_cpu_drain_cli(%rip),%rax
    cmpq %rax,24(%rsp)
    jne .Lcpu_bad
    testq $3,32(%rsp)
    jnz .Lcpu_bad
    testq $0x200,40(%rsp)
    jz .Lcpu_bad
    movq %cr3,%rax
    cmpq %gs:16,%rax
    jne .Lcpu_bad
    cmpq $1,%gs:64
    jne .Lcpu_bad
    cmpq $0,%gs:1576
    jne .Lcpu_bad
    movq %gs:1568,%r10
    testq %r10,%r10
    jz .Lcpu_bad
    cmpl $0x10000,0x120(%r10)
    jne .Lcpu_bad
    cmpl $0,0x220(%r10)
    jne .Lcpu_bad
    movl $0,0xb0(%r10)
    movq $1,%gs:1576
    andq $-513,40(%rsp)
    popq %r11
    popq %r10
    popq %rax
    iretq
.Lcpu_bad:
    cli
.Lcpu_halt:
    hlt
    jmp .Lcpu_halt
