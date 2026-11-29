/* Stage 67: IRQ notification worker and deferred RX/TX service.
 * Important: io_inthdlr_wait ABI is grounded in IBM DD_ET3 user_intr:
 *   r3=interrupt handler port, r4=&message, r5=&message_size.
 * Stage 77 uses the HRM-validated handler, a self-contained kernel
 * trampoline, and config[5] as io_inthdlr_wait port. No busy-polling.
 */
#include "PN67.H"
#include "PN66.H"
#include "PN65.H"
#include "PN54.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern void *cthread_fork(void *(*fn)(void *),void *);
extern void cthread_detach(void *);
extern int io_inthdlr_wait(unsigned long,unsigned long *,unsigned long *);
extern int DD_LanReceive(unsigned long,const void *,unsigned long,unsigned long *);
static unsigned long *dma_desc,*irq_desc;
static volatile unsigned long irq_ready,irq_port,irq_count,irq_errors,irq_empty;
static unsigned char frame[1536];
/* The IRQ event may arrive concurrently with LAN RPCs: only the worker
 * uses the existing PN65 transport lock. Never call Mach VM services
 * from the real kernel interrupt handler. */
void pn67_resource(unsigned long *dma,unsigned long *irq){
  if(dma && dma[8]==4UL)dma_desc=dma;
  if(irq && irq[8]==3UL && PN107_IRQ_VALID(irq[11]))irq_desc=irq;
}
unsigned long pn67_count(void){return irq_count;}
int pn67_boot(void){
  (void)pn66_irq_mask();
  (pn_debug ? Printf("DD_DEC S67: IRQ level=%x resource=%x type4=%x kernel=UNATTACHED CSR7=MASKED\n",
    (unsigned)(irq_desc?irq_desc[11]:0UL),(unsigned long)irq_desc,(unsigned long)dma_desc) : 0);
  return (irq_desc && dma_desc)?0:6;
}
/* Thread-context transport service, not a hardware ISR. */
static void *pn67_worker(void *unused){
  unsigned long message=0,bytes,causes=0,actual=0,client,reply;
  int rc,service,n;
  (void)unused;
  (pn_debug ? Printf("DD_DEC S77: IRQ waiter entering; port=%x CSR7 initially MASKED\n",(unsigned)irq_port) : 0);
  /* The callback is registered, and the waiter is the only place that
   * unmasks CSR7. No busy-polling loop (Stage65 froze system startup). */
  rc=pn66_irq_enable();
  if(rc){
    (pn_debug ? Printf("DD_DEC S77: CSR7 enable FAILED rc=%x\n",(unsigned)rc) : 0);
    irq_ready=0;return 0;
  }
  (pn_debug ? Printf("DD_DEC S77: IRQ armed; waiting for actual hardware notification\n") : 0);
  while(irq_ready){
    message=0;bytes=32UL;
    rc=io_inthdlr_wait(irq_port,&message,&bytes);
    if(rc){
      ++irq_errors;
      (pn_debug ? Printf("DD_DEC S67: io_inthdlr_wait rc=%x failures=%x\n",(unsigned)rc,(unsigned)irq_errors) : 0);
      /* Do not spin after failed wait, and never leave CSR7 enabled. */
      (void)pn66_irq_mask();irq_ready=0;break;
    }
    ++irq_count;
    /* Mask the device while the thread acknowledges CSR5.  The
     * framework's kernel trampoline only notifies; it never touches
     * MMIO or performs a blocking call in hard-IRQ context. */
    (void)pn66_irq_mask();
    pn65_lock();
    service=pn66_service(&causes);
    if(service>0){
      (void)pn63_poll();
      /* Drain bounded number of descriptors to prevent IRQ storms.
       * pn65_client() identifies the port assigned by Generic Open. */
      client=pn65_client();
      for(n=0;n<4;n++){
        actual=0;
        rc=pn63_read(frame,sizeof(frame),&actual);
        if(rc||actual<14UL)break;
        pn65_unlock();
        if(client){
          reply=0;
          rc=DD_LanReceive(client,frame,actual,&reply);
          if(rc)(pn_debug ? Printf("DD_DEC S67: RX delivery rc=%x\n",(unsigned)rc) : 0);
        }
        pn65_lock();
      }
    }
    pn65_unlock();
    if(service==0)irq_empty++;else irq_empty=0;
    if(irq_count<=16UL || !(irq_count&63UL))
      (pn_debug ? Printf("DD_DEC S77: IRQ DELIVERED count=%x cause=%x bytes=%x service=%x empty=%x\n",
        (unsigned)irq_count,(unsigned)causes,(unsigned)bytes,(unsigned)service,(unsigned)irq_empty) : 0);
    /* Guard against level-triggered IRQ storms or unhandled sources.
     * Once tripped CSR7 is left masked for diagnosis. */
    if(service<0 || irq_empty>=8UL || irq_count>=256UL){
      (pn_debug ? Printf("DD_DEC S77: IRQ guard stop count=%x empty=%x service=%x CSR7 MASKED\n",
         (unsigned)irq_count,(unsigned)irq_empty,(unsigned)service) : 0);
      irq_ready=0;break;
    }
    /* Re-arm the Tulip only after all observed CSR5 causes were W1C
     * acknowledged and RX descriptors returned to the controller. */
    if(pn66_irq_enable()){
      (pn_debug ? Printf("DD_DEC S77: IRQ rearm failed; CSR7 MASKED\n") : 0);
      irq_ready=0;break;
    }
  }
  (pn_debug ? Printf("DD_DEC S67: IRQ worker stopped; CSR7 masked\n") : 0);
  return 0;
}
int pn67_start(unsigned long port){
  void *t;
  if(!port || !irq_desc || !dma_desc || !pn63_ready())return 6;
  if(irq_ready)return 5;
  irq_port=port;irq_ready=1;irq_count=0;irq_errors=0;irq_empty=0;
  (pn_debug ? Printf("DD_DEC S77: forking blocking IRQ waiter port=%x\n",(unsigned)port) : 0);
  t=cthread_fork(pn67_worker,(void *)0);
  if(!t){irq_ready=0;return 6;}
  cthread_detach(t);
  /* The worker itself enables CSR7 before io_inthdlr_wait.  The
   * starter never enables hardware interrupts ahead of the worker. */
  (pn_debug ? Printf("DD_DEC S77: IRQ waiter forked; awaiting worker-side CSR7 arm\n") : 0);
  return 0;
}
