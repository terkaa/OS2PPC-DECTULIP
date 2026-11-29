        .text
        .globl pn54_sync
pn54_sync:
        sync
        blr
        .globl pn54_dcbf
pn54_dcbf:
        dcbf 0,3
        blr
        .globl pn54_dcbst
pn54_dcbst:
        dcbst 0,3
        blr
        .globl pn54_dcbi
pn54_dcbi:
        dcbf 0,3
        blr
