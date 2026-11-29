#ifndef PN_MAP52_H
#define PN_MAP52_H
/* IBM PIO mapping probe: use the SCSI driver I/O-control port global.
 * Physical region and flags must first match the HRM device descriptor.
 * No CPU load from MMIO, no device write, no DMA and no IRQ activation.
 */
typedef unsigned long PN52_U32;
int pn52_probe(PN52_U32 task, PN52_U32 map_port,
               PN52_U32 physical, PN52_U32 length, PN52_U32 flags);
#endif
