.text
.code64
.globl _start
_start:
 lea worker(%rip),%rbx
 mov $0x12000008,%ecx
 mov $0x1100000,%edx
 mov $0x163,%eax
 int $0x80
 test %rax,%rax
 jnz bad
 mov %rdx,%r12
 lea worker(%rip),%rbx
 mov $0x12000010,%ecx
 mov $0x1100000,%edx
 mov $0x163,%eax
 int $0x80
 test %rax,%rax
 jnz bad
 mov %rdx,%r13
1: cmpq $0,0x12000008
 je 1b
 cmpq $0,0x12000010
 je 1b
 mov 0x12000008,%rax
 cmp %rax,0x12000010
 je bad
 movq $1,0x12000000
2: mov $0x162,%eax
 mov %r12,%rbx
 xor %ecx,%ecx
 xor %edx,%edx
 int $0x80
 cmp $3,%rax
 je 2b
 test %rax,%rax
 jnz bad
 cmp $0x12000008,%rdx
 jne bad
3: mov $0x162,%eax
 mov %r13,%rbx
 xor %ecx,%ecx
 xor %edx,%edx
 int $0x80
 cmp $3,%rax
 je 3b
 test %rax,%rax
 jnz bad
 cmp $0x12000010,%rdx
 jne bad
 movq $0x137137,0x12000018
4: jmp 4b
bad:
 movq $0xbad,0x12000018
5: jmp 5b
worker:
 # Each kernel-owned 17 MiB stack is independent of the main image.
 # Touch a location more than 16 MiB below the initial RSP.
 mov %rsp,%r10
 sub $0x1001000,%rsp
 mov %rdi,(%rsp)
 movq %rdi,%xmm14
 lea 8(%r10),%rbx
 sub $0x1100000,%rbx
 mov $0x171,%eax
 xor %ecx,%ecx
 xor %edx,%edx
 int $0x80
 cmp $1,%rax
 jne bad
 mov %rsp,(%rdi)
6: cmpq $1,0x12000000
 jne 6b
 movq %xmm14,%rax
 cmp %rdi,%rax
 jne bad
 cmp %rdi,(%rsp)
 jne bad
 mov %r10,%rsp
 mov %rdi,%rbx
 mov $0x161,%eax
 xor %ecx,%ecx
 xor %edx,%edx
 int $0x80
 ud2
