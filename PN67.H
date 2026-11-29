#ifndef PN67_H
#define PN67_H
/* Stage67: deferred IRQ9 servicing; interrupt source must be kernel-attached. */
void pn67_resource(unsigned long *dma, unsigned long *irq);
int pn67_boot(void);
int pn67_start(unsigned long interrupt_port);
unsigned long pn67_count(void);
#endif
