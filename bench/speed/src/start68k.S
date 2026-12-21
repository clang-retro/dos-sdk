/* Start the bare kernel: set the stack, call bench, stop at the trap. */
    .globl _start
_start:
    lea     0x7f000, %sp
    jsr     bench
    trap    #15
1:  bra     1b
