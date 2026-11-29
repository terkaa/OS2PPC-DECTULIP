# Native callback trampoline based on DD_ET3.DYN gomain().
# r3 = callback pointer; r4 = requested workspace bytes.
# Pass r3=NULL for zero; otherwise pass SP+16 after 16-byte alignment.
# A fresh stack frame preserves the old SP and restores it on return.
        .text
        .globl pn_begin_call
pn_begin_call:
        mflr 0
        stwu 1,-48(1)
        stw 0,52(1)
        stw 30,24(1)
        stw 31,20(1)
        mr 30,1
        mr 31,3
        li 3,0
        cmpwi 4,0
        beq pn_b_call
        addi 4,4,15
        rlwinm 4,4,0,0,27
        neg 4,4
        stwux 30,1,4
        addi 3,1,16
pn_b_call:
        mtctr 31
        bctrl
        mr 1,30
        lwz 31,20(1)
        lwz 30,24(1)
        lwz 0,52(1)
        mtlr 0
        addi 1,1,48
        blr
