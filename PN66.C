/* Stage 66: IRQ resource validation + mask-safe service primitive.
 * Real interrupt registration requires exact HRM_ObjectInitIntRtn handler
 * configuration, and io_inthdlr_wait ABI from IBM DD_ET3.DYN.
 * Never enable CSR7 without a registered kernel interrupt recipient.
 */
#include "PN66.H"
#include "PN54.H"
extern int Printf(const char *, ...);
extern int pn_debug;
static unsigned long *irq_desc;
static unsigned long event_count;
void pn66_irq_resource(unsigned long *desc){
 if(!desc)return;
 if(desc[8]!=3UL || !PN107_IRQ_VALID(desc[11])){
  (pn_debug ? Printf("DD_DEC S66: reject IRQ descriptor type=%x level=%x\n",
        (unsigned)desc[8],(unsigned)desc[11]) : 0);return;
 }
 irq_desc=desc;
 (pn_debug ? Printf("DD_DEC S66: HRM IRQ level=%x descriptor=%x validated (not attached)\n",
        (unsigned)desc[11],(unsigned long)irq_desc) : 0);
}
int pn66_validate(void){
 (void)pn66_irq_mask();
 (pn_debug ? Printf("DD_DEC S66: IRQ descriptor=%x kernel=NOT_ATTACHED CSR7=MASKED worker=OFF\n",
        (unsigned long)irq_desc) : 0);
 return irq_desc?0:6;
}
/* Call only in a normal Mach IRQ-delivery thread, not in hard IRQ context.
 * Returns nonzero when a real status cause was observed. Does not route
 * packets: the thread must subsequently call the serialized RX/TX service.
 */
int pn66_service(unsigned long *causes){
 unsigned long csr=0, pending;
 if(causes)*causes=0;
 if(pn66_irq_snapshot(&csr))return -1;
 pending=csr&0x1ffffUL;
 if(!pending)return 0;
 (void)pn66_irq_ack(pending);
 if(causes)*causes=pending;
 ++event_count;
 if(event_count<=8UL || !(event_count&63UL))
  (pn_debug ? Printf("DD_DEC S66: CSR5 cause=%x count=%x\n",(unsigned)pending,(unsigned)event_count) : 0);
 return 1;
}
