#ifndef PN68_H
#define PN68_H
void pn68_resource(unsigned long *type4,unsigned long *irq);
int pn68_probe(int experimental);
unsigned long pn68_wait_port(void);
unsigned long pn108_registered_irq(void);
void pn105_isr_stats(unsigned long *,unsigned long *,unsigned long *,unsigned long *);
#endif
