        .text
        .globl pn65_spin_lock
pn65_spin_lock:
        li 4,1
pn65_again:
        lwarx 5,0,3
        cmpwi 5,0
        bne pn65_again
        stwcx. 4,0,3
        bne pn65_again
        isync
        blr
        .globl pn65_spin_unlock
pn65_spin_unlock:
        sync
        li 4,0
        stw 4,0(3)
        blr
