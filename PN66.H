#ifndef PN66_H
#define PN66_H
/* PCI IRQs supported by the Blackhawk 8259/PIRQ bridge.
 * Exclude timer, keyboard, cascade, RTC and coprocessor IRQs. */
#define PN107_IRQ_VALID(n) ((n)>=3UL && (n)<=15UL && (n)!=8UL && (n)!=13UL)
void pn66_irq_resource(unsigned long *resource);
int pn66_validate(void);
int pn66_service(unsigned long *causes);
#endif
