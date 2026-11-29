#ifndef DECPCI_H
#define DECPCI_H
/* All members and hardware values are 32-bit on OS/2 PPC. */
typedef unsigned int U32;
typedef struct {
    U32 bus, slot, function;
    U32 id, cmdstat, classrev, hdr, bar0, bar1, irq;
} DECINFO;
/* Returns number found, including entries beyond capacity. Only writes
 * min(found, capacity) entries. Runs ONLY with authorized PCI I/O access. */
extern int dec_scan(DECINFO *items, unsigned int capacity);
#endif
