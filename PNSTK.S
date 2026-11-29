# Exact stack handoff from DD_ET3.DYN _crt0_new_sp.
# r3 argc, r4 argv, r5 envp, r6 cthread stack, r7 entry address.
        .text
        .globl pn_stack
pn_stack:
        addi 1,6,-16
        rlwinm 1,1,0,0,27
        li 0,0
        stw 0,0(1)
        stw 0,4(1)
        mtctr 7
        bctr
