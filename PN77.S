# DEC109: mask the Tulip at the device before waking the IRQ worker.
# IBM DD_ET3 et3_intr_begin and DD_SCSI0 ncr_intr_begin both obtain
# kernel PIO contexts from 12(r5), not from process-space pointers.
# HRM intRtnPioAddrList and LIBHRMW preserve PIO descriptor order:
# PN68 supplies memory BAR first, I/O BAR second. The memory context
# has class bit 0x10. LIBDDPIO foo_vmRegWrite32 computes its address:
# ((BAR + offset) | 0xc0000000) - context[6] + context[8].
# On this board the memory BAR is 0x3efffe80, CSR7 offset 0x38.
# No globals, external calls, absolute code addresses or relocations.
        .text
        .globl pn77_intr_begin
        .globl pn77_intr_end
pn77_intr_begin:
        mflr 0
        stwu 1,-32(1)
        stw 0,36(1)
        cmpwi 5,0
        beq pn77_done
        # Mask CSR7 in the kernel PIO mapping, before touching shared
        # diagnostics or waking the waiter. Keep CSR5 and DMA untouched.
        lwz 10,16(5)
        cmplwi 10,1
        blt pn77_notify
        lwz 10,12(5)
        cmpwi 10,0
        beq pn77_notify
        lwz 12,0(10)
        andi. 12,12,0x10
        beq pn77_notify
        lwz 12,12(10)
        lis 11,0x3eff
        ori 11,11,0xfe80
        cmpw 12,11
        bne pn77_notify
        addi 12,12,0x38
        oris 12,12,0xc000
        lwz 11,24(10)
        subf 12,11,12
        lwz 11,32(10)
        cmpwi 11,0
        beq pn77_notify
        add 12,12,11
        andi. 11,12,3
        bne pn77_notify
        li 11,0
        eieio
        stw 11,0(12)
        eieio
        # Readback drains a posted PCI write before kernel unmasks PIC.
        lwz 11,0(12)
        sync
        # Original DEC105 shared diagnostics. Count successful entry
        # into this path after CSR7 mask operation.
        lwz 11,4(5)
        cmpwi 11,0
        beq pn77_notify
        lwz 0,0(11)
        lis 12,0x4445
        ori 12,12,0x4335
        cmpw 0,12
        bne pn77_notify
        stw 3,8(11)
        stw 4,12(11)
        sync
        lwz 12,4(11)
        addi 12,12,1
        stw 12,4(11)
        sync
pn77_notify:
        cmpwi 6,0
        beq pn77_done
        lwz 12,0(6)
        cmpwi 12,0
        beq pn77_done
        lwz 3,0(5)
        li 4,0
        li 5,0
        mtlr 12
        crclr 6
        blrl
pn77_done:
        lwz 0,36(1)
        mtlr 0
        addi 1,1,32
        blr
pn77_intr_end:
        blr
