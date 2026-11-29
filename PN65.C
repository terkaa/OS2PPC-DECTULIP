/* Stage103: IRQ-driven RX based directly on the working DEC101.
 * One persistent IRQ waiter; no timed RX polling or VM-based CSR reads.
 */
#include "PN65.H"
#include "PN54.H"
#include "PNPIO.H"
#include "PN68.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern int io_inthdlr_wait(unsigned long,unsigned long *,unsigned long *);
extern PN65_U32 _mk_portspace_self_;
extern int port_create(PN65_U32,PN65_U32,PN65_U32 *);
extern int port_insert_right(PN65_U32,PN65_U32 *,PN65_U32,PN65_U32);
extern int port_move_member(PN65_U32,PN65_U32,PN65_U32);
extern int port_deallocate(PN65_U32,PN65_U32);
extern void *cthread_fork(void *(*fn)(void *),void *);
extern void cthread_detach(void *);
/* IBM DD_ET3.DYN do_dd_Init at 0x020038A8 calls this exact
 * libdddrv.so interface: (logical_device_node, new_service_port).
 * Without it devices/et0 retains a zero service port even when the
 * driver signals DriverReady and DD_Init succeeds. */
extern int dd_modify_service_port(PN65_U32,PN65_U32);
extern int mk_msg_server(int (*)(void *,void *,PN65_U32,PN65_U32),
                         PN65_U32,PN65_U32);
extern int pn24_demux(void *,void *,PN65_U32,PN65_U32);

extern int thread_switch(PN65_U32,int,PN65_U32);
/* DD_ET3 0x02004a74: r3=opened client port, r4=packet ptr,
 * r5=byte count, r6=&result. The call is synchronous.
 */
extern int DD_LanReceive(PN65_U32,const void *,PN65_U32,PN65_U32 *);
static PN65_U32 class_port, receive_set;
static volatile PN65_U32 gate;
extern void pn65_spin_lock(volatile PN65_U32 *);
extern void pn65_spin_unlock(volatile PN65_U32 *);
void pn65_lock(void){pn65_spin_lock(&gate);}
void pn65_unlock(void){pn65_spin_unlock(&gate);}
static volatile PN65_U32 client_port;
/* Mach send right received through IBM DD_SetInfo selector 3.
 * Not the driver-owned DD_Open instance server port. */
static volatile PN65_U32 app_receive_port;
static volatile PN65_U32 thread_active;
/* Waiter persists until reboot; client state is independent. */
static volatile PN65_U32 worker_alive, callback_busy, irq_failed;
static volatile PN65_U32 rx_protocol;
static PN65_U32 pn95_service_port;
/* Each created Mach port needs an actual receiver. Stage90's HRM
 * client-port fix established that registering a port class is not enough. */
static void *pn95_rpc_worker(void *arg)
{
 PN65_U32 p=(PN65_U32)arg;
 int rc;
 (pn_debug ? Printf("DD_DEC S95: SERVER ENTER port=%x\n",(unsigned)p) : 0);
 rc=mk_msg_server(pn24_demux,8096UL,p);
 (pn_debug ? Printf("DD_DEC S95: SERVER EXIT port=%x rc=%x\n",(unsigned)p,(unsigned)rc) : 0);
 return (void *)0;
}
static int pn95_start_server(PN65_U32 p)
{
 void *t=cthread_fork(pn95_rpc_worker,(void *)p);
 if(!t){(pn_debug ? Printf("DD_DEC S95: SERVER FORK FAILED port=%x\n",(unsigned)p) : 0);return 6;}
 cthread_detach(t);
 (pn_debug ? Printf("DD_DEC S95: SERVER FORKED port=%x\n",(unsigned)p) : 0);
 return 0;
}
static int pn95_publish(PN65_U32 node)
{
 PN65_U32 p=pn95_service_port;
 int rc;
 if(!node || !class_port) {
   (pn_debug ? Printf("DD_DEC S95: INVALID node=%x class=%x\n",(unsigned)node,(unsigned)class_port) : 0);
   return 6;
 }
 if(!p){
   rc=port_create(_mk_portspace_self_,class_port,&p);
   (pn_debug ? Printf("DD_DEC S95: port_create rc=%x port=%x\n",(unsigned)rc,(unsigned)p) : 0);
   if(rc || !p)return rc?rc:6;
   rc=port_insert_right(_mk_portspace_self_,&p,p,20UL);
   (pn_debug ? Printf("DD_DEC S95: port_insert_right rc=%x port=%x\n",(unsigned)rc,(unsigned)p) : 0);
   if(rc){(void)port_deallocate(_mk_portspace_self_,p);return rc;}
   rc=pn95_start_server(p);
   if(rc)return rc; /* Server owns port until reboot, matching Stage90. */
   pn95_service_port=p;
 }
 /* This is the missing IBM operation. Do NOT pass HRM's client port:
  * the first argument is the logical-device namespace object from DD_Init. */
 rc=dd_modify_service_port(node,p);
 (pn_debug ? Printf("DD_DEC S95: MODIFY SERVICE node=%x port=%x rc=%x\n",
        (unsigned)node,(unsigned)p,(unsigned)rc) : 0);
 return rc;
}

static PN65_U32 recv_ok,recv_err,recv_drops,recv_filtered,recv_seen;
static unsigned char rx_frame[1536];
void pn65_init(PN65_U32 cp,PN65_U32 rs){class_port=cp;receive_set=rs;}
int pn65_ready(void){return pn63_ready();}
int pn65_dev_init(PN65_U32 port,PN65_U32 resource){
 int irc;
 PN65_U32 already;
 (void)port;
 (pn_debug ? Printf("DD_DEC S73: generic Init ready=%x node=%x\n",
        (unsigned)pn63_ready(),(unsigned)resource) : 0);
 if (!pn63_ready())return 6;
 /* Match IBM DD_ET3 lan_ctlr_init: create the interrupt handler
  * before requesting the HRM instance, so HRM can attach IRQ9.
  * Both calls remain in generic Init with the RPC server active. */
 pn65_lock();already=worker_alive;pn65_unlock();
 if(!already)(void)pn66_irq_mask();
 (pn_debug ? Printf("DD_DEC S104: IRQ CREATE BEFORE INSTANCE REQUEST\n") : 0);
 irc=pn68_probe(1);
 if(irc)return irc;
 (pn_debug ? Printf("DD_DEC S104: INSTANCE REQUEST ENTER\n") : 0);
 irc=pn37_request_instance();
 (pn_debug ? Printf("DD_DEC S104: INSTANCE REQUEST EXIT rc=%x\n",(unsigned)irc) : 0);
 if(irc)return irc;
 return pn95_publish(resource);
}
int pn65_dev_term(PN65_U32 port,PN65_U32 resource){
 (void)port;(void)resource;
 pn65_lock();
 thread_active=0;
 client_port=0;
 app_receive_port=0;
 rx_protocol=0;
 pn65_unlock();
 (pn_debug ? Printf("DD_DEC S103: TERM: RX stop requested\n") : 0);
 /* DMA allocations and Mach service ports remain wired until reboot. */
 return 0;
}
int pn65_open(PN65_U32 port,PN65_U32 flags,PN65_U32 *reply){
 PN65_U32 h=0;int rc;
 (void)port;(void)flags;
 if(reply)*reply=0;
 if(!reply || !class_port || !receive_set || !pn63_ready())return 6;
 pn65_lock();
 if(client_port || callback_busy || irq_failed){pn65_unlock();
   (pn_debug ? Printf("DD_DEC S103: Open BUSY, client/callback active or IRQ failed\n") : 0);
   return 5;}
 pn65_unlock();
 rc=port_create(_mk_portspace_self_,class_port,&h);
 if(rc||!h){(pn_debug ? Printf("DD_DEC S65: Open port_create rc=%x\n",(unsigned)rc) : 0);return rc?rc:6;}
 rc=port_insert_right(_mk_portspace_self_,&h,h,20UL);
 if(rc){(pn_debug ? Printf("DD_DEC S65: Open insert rc=%x\n",(unsigned)rc) : 0);return rc;}
 /* Stage95: give opened client port its own receiver as done for
  * the HRM and logical-device service ports. */
 rc=pn95_start_server(h);
 if(rc)return rc;
 (pn_debug ? Printf("DD_DEC S75: Open port=%x class=%x (no port-set move)\n",
        (unsigned)h,(unsigned)class_port) : 0);
 pn65_lock();client_port=h;app_receive_port=0;rx_protocol=0;pn65_unlock();
 *reply=h;
 (pn_debug ? Printf("DD_DEC S65: Open handle=%x receive=%x\n",(unsigned)h,(unsigned)receive_set) : 0);
 /* No frame consumer is needed before DD_SetInfo provides a valid
  * receive port.  Avoid hundreds of unnecessary MMIO/VM RPCs per second
  * with the application idle. */
 (pn_debug ? Printf("DD_DEC S103: RX worker idle until SetInfo selector 3\n") : 0);
 return 0;
}
int pn65_close(PN65_U32 port){
 PN65_U32 old=0,alive=0,n;
 int wrc=0;
 pn65_lock();
 if(port==client_port){
   old=client_port;
   /* Stop before the callback server or its port can disappear. */
   thread_active=0;
   client_port=0;
   app_receive_port=0;
   rx_protocol=0;
 }
 pn65_unlock();
 if(!old)return 6;
 (pn_debug ? Printf("DD_DEC S103: Close stop requested handle=%x\n",(unsigned)old) : 0);
 /* The persistent IRQ worker discards frames while no client is open.
  * Wait for the in-flight synchronous callback before returning DD_Close.
  * Bounded wait: never hold the generic RPC indefinitely. */
 for(n=0;n<25UL;n++){
   pn65_lock();alive=callback_busy;pn65_unlock();
   if(!alive)break;
   wrc=thread_switch(0UL,2,20UL);
   if(wrc){
     (pn_debug ? Printf("DD_DEC S103: Close wait failed rc=%x\n",(unsigned)wrc) : 0);
     break;
   }
 }
 pn65_lock();alive=callback_busy;pn65_unlock();
 (pn_debug ? Printf("DD_DEC S103: Close callback_busy=%x waited=%x ok=%x filtered=%x\n",
        (unsigned)alive,(unsigned)n,(unsigned)recv_ok,(unsigned)recv_filtered) : 0);
 /* Refuse to report safe cleanup if the detached callback is stuck. */
 return alive?5:0;
}
/* DD_ET3.DYN do_dd_SetInfo (0x020046a4), selector 3: r5 is
 * a pointer to one Mach port right, r6 is one word, r7 holds
 * protocol IDs, r8 is its byte length. The IBM receive thread
 * uses the stored port (controller/client slot +180) when invoking
 * DD_LanReceive. The port must arrive via the IBM RPC, not as a
 * numeric value copied between task port namespaces. */
int pn65_set_receive(PN65_U32 opened, const PN65_U32 *port_word,
                     PN65_U32 words, const PN65_U32 *types,
                     PN65_U32 byte_count)
{
 PN65_U32 target,etype;
 int rc;
 if(!opened || !port_word || !types || words!=1UL ||
    byte_count!=4UL)return 6;
 target=*port_word;
 etype=types[0];
 if(!target || etype>0xffffUL || etype==0UL)return 6;
 pn65_lock();
 if(opened!=client_port || callback_busy || irq_failed){pn65_unlock();return 5;}
 app_receive_port=target;
 rx_protocol=etype;
 thread_active=1;
 pn65_unlock();
 (pn_debug ? Printf("DD_DEC S103: SET RX port=%x appport=%x ethertype=%x\n",
        (unsigned)opened,(unsigned)target,(unsigned)etype) : 0);
 rc=pn65_start();
 (pn_debug ? Printf("DD_DEC S103: RX worker start rc=%x\n",(unsigned)rc) : 0);
 if(rc){
   pn65_lock();thread_active=0;app_receive_port=0;rx_protocol=0;pn65_unlock();
 }
 return rc;
}
/* Independent, bounded observation thread. No polling for delivery;
 * never acknowledges CSR5, changes masks or consumes a frame. */
static void *pn105_diag(void *ignored){
 static const PN65_U32 delay[6]={1000UL,2000UL,4000UL,8000UL,15000UL,30000UL};
 PN65_U32 i,magic,count,arg,socket,c5,c7,rxst;
 int rc;
 (void)ignored;
 for(i=0;i<6UL;i++){
   rc=thread_switch(0UL,2,delay[i]);
   if(rc){(pn_debug ? Printf("DD_DEC S105: DIAG sleep rc=%x\n",(unsigned)rc) : 0);break;}
   pn105_isr_stats(&magic,&count,&arg,&socket);
   (pn_debug ? Printf("DD_DEC S105: ISR sample=%x magic=%x count=%x arg=%x socket=%x\n",
       (unsigned)(i+1UL),(unsigned)magic,(unsigned)count,(unsigned)arg,(unsigned)socket) : 0);
   c5=0;c7=0;rxst=0xffffffffUL;
   rc=pn105_snapshot(&c5,&c7,&rxst,count==0UL);
   (pn_debug ? Printf("DD_DEC S105: HW sample=%x rc=%x CSR5=%x CSR7=%x RXDESC=%x sampled=%x\n",
       (unsigned)(i+1UL),(unsigned)rc,(unsigned)c5,(unsigned)c7,
       (unsigned)rxst,(unsigned)(count==0UL)) : 0);
   pn106_pic_sample(i+1UL);
 }
 (pn_debug ? Printf("DD_DEC S105: DIAG finished\n") : 0);
 return (void *)0;
}
static void *pn65_worker(void *ignored){
 PN65_U32 message[8],bytes,port,events=0,empty=0;
 PN65_U32 n,reply,destination,etype,actual_type;
 int rc,i,trace,drained;
 void *diag;
 (void)ignored;
 port=pn68_wait_port();
 (pn_debug ? Printf("DD_DEC S103: IRQ WORKER ENTER port=%x\n",(unsigned)port) : 0);
 if(!port)goto failed;
 /* DEC112: boot has already configured the bridge. At RX start only
  * verify that routing is intact and HRM has enabled the PIC path. */
 if(pn66_irq_mask())goto failed;
 rc=pn108_route_irq9(pn108_registered_irq());
 if(rc){(pn_debug ? Printf("DD_DEC S112: ROUTE NOT READY rc=%x; IRQ RX disabled\n",(unsigned)rc) : 0);goto failed;}
 /* Preserve pending RX causes from before client registration. */
 (pn_debug ? Printf("DD_DEC S103: ARM ENTER mask=180c0\n") : 0);
 if(pn66_irq_enable())goto failed;
 (pn_debug ? Printf("DD_DEC S103: ARM EXIT (write only)\n") : 0);
 if(pn_debug){
   diag=cthread_fork(pn105_diag,(void *)0);
   if(diag)cthread_detach(diag);
   else Printf("DD_DEC S105: DIAG fork failed\n");
 }
 for(;;){
   trace=pn_debug && (events<8UL || !((events+1UL)&255UL));
   for(i=0;i<8;i++)message[i]=0;
   bytes=sizeof(message);
   if(trace)(pn_debug ? Printf("DD_DEC S103: WAIT ENTER next=%x port=%x\n",
      (unsigned)(events+1UL),(unsigned)port) : 0);
   rc=io_inthdlr_wait(port,message,&bytes);
   if(rc || bytes>sizeof(message)){
      (pn_debug ? Printf("DD_DEC S103: WAIT FAIL rc=%x bytes=%x\n",(unsigned)rc,(unsigned)bytes) : 0);
      goto failed;
   }
   ++events;
   if(trace)(pn_debug ? Printf("DD_DEC S103: WAIT EXIT irq=%x bytes=%x\n",(unsigned)events,(unsigned)bytes) : 0);
   /* No vm_read or vm_deallocate. Mask, ACK RX causes and summary bits,
    * then inspect the DMA descriptor. Never clear TX TU/FBE here. ACK
    * before returning the descriptor so subsequent arrivals stay pending. */
   if(pn66_irq_mask())goto failed;
   if(pn66_irq_ack(0x180c0UL))goto failed;
   if(trace)(pn_debug ? Printf("DD_DEC S103: MASK ACK irq=%x\n",(unsigned)events) : 0);
   /* Drain up to twice the ring size per wake. ACK once before the
    * drain; never clear fresh RX causes at rearm. A full initial ring
    * holds eight descriptors, so hitting 16 requires fresh arrivals. */
   for(drained=0;drained<16;drained++){
     n=0;
     rc=pn63_read(rx_frame,sizeof(rx_frame),&n);
     if(trace)(pn_debug ? Printf("DD_DEC S103: RX READ irq=%x rc=%x bytes=%x\n",
        (unsigned)events,(unsigned)rc,(unsigned)n) : 0);
     if(rc==1){
        if(!drained && ++empty>=8UL){(pn_debug ? Printf("DD_DEC S103: EMPTY IRQ GUARD\n") : 0);goto failed;}
        break;
     }else if(rc==0 || rc==-5){empty=0;}else goto failed;
     if(rc==0 && n>=14UL){
        actual_type=((PN65_U32)rx_frame[12]<<8)|(PN65_U32)rx_frame[13];
        ++recv_seen;
        pn65_lock();
        destination=app_receive_port;etype=rx_protocol;
        if(!thread_active || !client_port || !destination || !etype){++recv_drops;destination=0;}
        else if(etype!=0xffffUL && actual_type!=etype){++recv_filtered;destination=0;}
        else callback_busy=1;
        pn65_unlock();
        if(destination){
           if(trace)(pn_debug ? Printf("DD_DEC S103: CALLBACK ENTER port=%x size=%x type=%x\n",
              (unsigned)destination,(unsigned)n,(unsigned)actual_type) : 0);
           reply=0;
           rc=DD_LanReceive(destination,rx_frame,n,&reply);
           pn65_lock();
           if(!rc && !reply)++recv_ok;else ++recv_err;
           callback_busy=0;
           pn65_unlock();
           if(trace)(pn_debug ? Printf("DD_DEC S103: CALLBACK EXIT rc=%x reply=%x ok=%x err=%x\n",
              (unsigned)rc,(unsigned)reply,(unsigned)recv_ok,(unsigned)recv_err) : 0);
        }
     }
   }
   if(trace)(pn_debug ? Printf("DD_DEC S111: BATCH irq=%x descriptors=%x ok=%x err=%x\n",
      (unsigned)events,(unsigned)drained,(unsigned)recv_ok,(unsigned)recv_err) : 0);
   /* Do not clear CSR5 on rearm. RX may have completed during the RPC. */
   if(pn66_irq_enable())goto failed;
   if(trace)(pn_debug ? Printf("DD_DEC S103: REARM irq=%x\n",(unsigned)events) : 0);
 }
failed:
 (void)pn66_irq_mask();
 pn65_lock();irq_failed=1;thread_active=0;worker_alive=0;pn65_unlock();
 (pn_debug ? Printf("DD_DEC S103: IRQ STOP MASKED events=%x empty=%x\n",(unsigned)events,(unsigned)empty) : 0);
 return (void *)0;
}

int pn65_start(void){
 void *t;
 if(!pn63_ready())return 6;
 pn65_lock();
 if(irq_failed || !pn68_wait_port()){pn65_unlock();return 6;}
 if(worker_alive){pn65_unlock();return 0;}
 if(!client_port || !app_receive_port){pn65_unlock();return 6;}
 thread_active=1;
 worker_alive=1;
 pn65_unlock();
 t=cthread_fork(pn65_worker,(void *)0);
 if(!t){
   pn65_lock();thread_active=0;worker_alive=0;pn65_unlock();
   (pn_debug ? Printf("DD_DEC S103: cthread_fork failed\n") : 0);return 6;
 }
 cthread_detach(t);
 (pn_debug ? Printf("DD_DEC S103: background IRQ RX started\n") : 0);
 return 0;
}

PN65_U32 pn65_client(void){return client_port;}
