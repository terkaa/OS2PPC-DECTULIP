/* Stage 77: IBM kernel-notification ISR and worker activation.
 * IMPORTANT: register a position-independent, self-contained assembly
 * stub; the old C callback used global data and did not notify the IRQ
 * waiting thread.
 */
/* Stage105: HRM configuration word 4 is a shared data byte count,
 * not a driver pointer. HRM returns the driver's mapping in word 6.
 * LIBHRMW bt..00+0x3e8 forwards word 4 as the size argument;
 * HRM do_initSubtypeInstanceIntRtn -> intRtnHandlerDataInit uses it
 * in shared memory allocation/mapping. IBM SCSI ncr_intr_begin
 * obtains the kernel alias at 4(r5), and ctlr_init saves word 6.
 */
#include "PN68.H"
#include "PN66.H"
#include "PN54.H"
#include "PN65.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern int HRM_ObjectInitIntRtn(unsigned long *,unsigned long *,unsigned long,unsigned long **);
extern unsigned long _mk_task_self_;
static unsigned long *type4_desc,*irq_desc,*mmio_desc,*io_desc;
extern void pn77_intr_begin(void);
extern void pn77_intr_end(void);

/* Kernel may retain pointers after registration; never pass stack storage. */
static unsigned long pn74_config[7];
static unsigned long *pn74_resources[4];
/* HRM-owned shared memory, separate from code and DMA rings. */
#define PN105_MAGIC 0x44454335UL
#define PN105_DATA_SIZE 4096UL
static volatile unsigned long *handler_data;
/* Generic Init can occur more than once. Never register twice. */
static int registration_state;
static int registration_rc;
void pn68_resource(unsigned long *type4,unsigned long *irq){
 if(type4 && type4[8]==4UL)type4_desc=type4;
 if(type4 && type4[8]==2UL)mmio_desc=type4;
 if(type4 && type4[8]==1UL)io_desc=type4;
 if(irq && irq[8]==3UL && PN107_IRQ_VALID(irq[11]))irq_desc=irq;
}
int pn68_probe(int experimental){
 unsigned long start,end,span;
 unsigned long *config=pn74_config;
 unsigned long **resources=pn74_resources;
 unsigned long nresources=0UL;
 int rc,i;
 if(!experimental)return 0;
 if(!irq_desc || !type4_desc)return 6;
 start=(unsigned long)pn77_intr_begin;
 end=(unsigned long)pn77_intr_end;
 if(end<=start || end-start>1024UL)return 6;
 if(!_mk_task_self_)return 6;
 /* Protect the once-only flag, not the HRM RPC. */
 pn65_lock();
 if(registration_state){
  rc=registration_state==2?registration_rc:5;
  pn65_unlock();
  (pn_debug ? Printf("DD_DEC S101: REGISTER SKIP rc=%x\n",(unsigned)rc) : 0);
  return rc;
 }
 registration_state=1;
 pn65_unlock();
 span=end-start;
 for(i=0;i<7;++i)config[i]=0UL;
 config[0]=_mk_task_self_;
 config[1]=start;
 config[2]=0UL;
 config[3]=span;
 config[4]=PN105_DATA_SIZE;
 resources[nresources++]=type4_desc;
 if(mmio_desc)resources[nresources++]=mmio_desc;
 if(io_desc)resources[nresources++]=io_desc;
 resources[nresources++]=irq_desc;
 (pn_debug ? Printf("DD_DEC S101: REGISTER ENTER task=%x code=%x span=%x data_bytes=%x n=%x\n",
  (unsigned)config[0],(unsigned)start,(unsigned)span,
  (unsigned)config[4],(unsigned)nresources) : 0);
 (pn_debug ? Printf("DD_DEC S107: REGISTER IRQ=%x descriptor=%x\n",
  (unsigned)irq_desc[11],(unsigned long)irq_desc) : 0);
 rc=HRM_ObjectInitIntRtn(type4_desc,config,nresources,resources);
 (pn_debug ? Printf("DD_DEC S101: REGISTER EXIT rc=%x port=%x extra=%x; CSR7 MASKED\n",
  (unsigned)rc,(unsigned)config[5],(unsigned)config[6]) : 0);
 if(!rc && (!config[5] || !config[6] || (config[6]&3UL)))rc=6;
 if(!rc){
   handler_data=(volatile unsigned long *)config[6];
   /* The handler is not yet attached; initialize before HRM request. */
   handler_data[1]=0UL;handler_data[2]=0UL;handler_data[3]=0UL;
   handler_data[0]=PN105_MAGIC;
   pn54_sync();
   (pn_debug ? Printf("DD_DEC S105: SHARED data=%x bytes=%x magic=%x count=%x\n",
      (unsigned)config[6],(unsigned)config[4],
      (unsigned)handler_data[0],(unsigned)handler_data[1]) : 0);
 }

 pn65_lock();
 registration_rc=rc;
 registration_state=2;
 pn65_unlock();
 /* No pn67_start, CSR snapshot, additional mask or unmask operation. */
 return rc;
}

/* Immutable after successful once-only registration. Caller may hold gate. */
unsigned long pn68_wait_port(void){
 return (registration_state==2 && !registration_rc)?pn74_config[5]:0UL;
}

/* Immutable selected IRQ after registration, for routing guard. */
unsigned long pn108_registered_irq(void){
 return (registration_state==2 && !registration_rc && irq_desc)?irq_desc[11]:0UL;
}

/* Read the HRM-created driver mapping, not a kernel virtual address. */
void pn105_isr_stats(unsigned long *magic,unsigned long *count,
                     unsigned long *arg,unsigned long *socket){
 *magic=0;*count=0;*arg=0;*socket=0;
 if(!handler_data)return;
 pn54_sync();
 *magic=handler_data[0];*count=handler_data[1];
 *arg=handler_data[2];*socket=handler_data[3];
}
