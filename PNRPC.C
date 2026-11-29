/* IBM DD_ET3.DYN reference:
 *   dd_rpc_init 0x02004db0, hrm 0x02004f8c, demux 0x02004ec0
 *   main 0x020021c0 and 0x02002354..78.
 * Library callbacks: LIBDDDRV.SO, LIBLAND.SO, LIBHRMW.SO.
 * No MMIO, PCI config, IRQ or DMA is performed here.
 */
#include "PNRPC.H"
#include "PN54.H"
#include "PN65.H"
extern int Printf(const char *, ...);
extern int pn_debug;
extern int dd_rpc_init_kernel(PN24_U32,PN24_U32 *,PN24_U32 *,void *);
extern int dd_rpc_init_generic(PN24_U32,PN24_U32 *,PN24_U32 *,void *);
extern int dd_rpc_init_lan(PN24_U32,PN24_U32 *,PN24_U32 *,void *);
extern int dd_gen_drv_server(void *,void *,PN24_U32,PN24_U32);
extern int dd_lan_drv_server(void *,void *,PN24_U32,PN24_U32);
extern int ddhrmsrv_server(void *,void *,PN24_U32,PN24_U32);
extern int notify_server(void *,void *,PN24_U32,PN24_U32);
extern void ddhrmsrv_signature(PN24_U32 *,PN24_U32 *);
extern PN24_U32 ddhrmsrv_buffer_size(void);
extern int ddhrmsrv_server_init(void *);
extern int port_create_portclass(PN24_U32,PN24_U32,PN24_U32,PN24_U32,PN24_U32 *);
extern PN24_U32 _mk_portspace_self_;
extern int DriverReady(PN24_U32,const char *,PN24_U32 *);
extern int mk_msg_server(PN24_DEMUX,PN24_U32,PN24_U32);

/* LIBLAND.SO verified PPC ABI, 2026-11-10:
 * _XLanWrite: callback(port, request_word0, request_word1),
 *   the two words are the caller's frame pointer and byte count.
 * _XLanProbe: callback(port, request_word0, request_word1).
 * _XLanRead: callback(port, request_word0, &reply_word1),
 *   response holds a scalar, NOT a packet byte array.
 * DD_ET3.DYN's own LAN callback table at 0x02017adc is
 * [do_dd_LanWrite, do_dd_LanProbe, NULL].
 * Therefore do not claim that DD_LanRead is RX frame delivery.
 * Successful RX delivery needs the separate DD_LanReceive service.
 */
/* Stage72: HRM notification ABI, recovered from LIBHRMW.SO
 * _XObjectNotifyClient(0x02F0):
 *   callback(r3=port,r4=payload[0],r5=payload[1],
 *            r6=payload[2],r7=&replyword).
 * IBM DD_ET3.DYN dd_ObjectNotifyClient at 0x020034DC uses r6 as the
 * event selector; event 0x10000 writes zero to the output word.
 * Previously this callback always returned 6 (unsupported), including
 * for valid notifications. The serviced port fix is in PNPIO.C.
 */
static unsigned long pn72_notify_count;
static int pn72_hrm_notify(PN24_U32 port,PN24_U32 object,
                           PN24_U32 detail,PN24_U32 event,
                           PN24_U32 *reply)
{
    pn72_notify_count++;
    if(reply)*reply=0;
    if(pn72_notify_count<=16UL || !(pn72_notify_count&63UL))
      (pn_debug ? Printf("DD_DEC S72: HRM notify port=%x object=%x detail=%x event=%x count=%x\n",
             (unsigned)port,(unsigned)object,(unsigned)detail,
             (unsigned)event,(unsigned)pn72_notify_count) : 0);
    /* DD_ET3 handles 0x10000 as a successful zero-output query. */
    if(event==0x10000UL)return 0;
    /* Keep the lifecycle notifications observable; full controller
       teardown is deliberately NOT performed during initialization. */
    if(event==0x4000UL || event==0x8000UL)return 0;
    return 5;
}
static unsigned long pn65_info_calls;
/* LIBDDDRV _XGetInfo six-argument callback ABI verified in binary.
 * Do not fabricate Ethernet attributes until MAC and layout are known. */
static int pn65_getinfo(PN24_U32 port,PN24_U32 selector,
                        PN24_U32 *scalar,PN24_U32 *words,
                        PN24_U32 *buffer,PN24_U32 *bytes)
{
    (void)port;
    if(scalar)*scalar=0;
    if(words)*words=0;
    if(buffer)*buffer=0;
    if(bytes)*bytes=0;
    pn65_info_calls++;
    if(pn65_info_calls<=16UL)
       (pn_debug ? Printf("DD_DEC S65: GetInfo selector=%x unsupported\n",(unsigned)selector) : 0);
    return 5;
}
static int pn65_setinfo(PN24_U32 port,PN24_U32 selector,
                        PN24_U32 *value,PN24_U32 words,
                        PN24_U32 *filter,PN24_U32 bytes)
{
    /* DD_ET3.DYN 0x02004708..0x02004768: selector 3 stores a
     * receive callback Mach port (indirect value) and one EtherType.
     * _XSetInfo divides input byte count by 4 before dispatch. */
    if(selector==3UL)
        return pn65_set_receive(port,value,words,filter,bytes);
    (pn_debug ? Printf("DD_DEC S97: SetInfo selector=%x unsupported\n",(unsigned)selector) : 0);
    return 5;
}
static int pn24_notice() { return 0; }
static unsigned long pn64_calls, pn64_sent, pn64_busy;
static int pn64_lan_write(PN24_U32 port,PN24_U32 ptr,PN24_U32 len)
{
    int rc;
    (void)port;
    pn64_calls++;
    if(!pn63_ready()) return 6;
    if(!ptr || len<14UL || len>1514UL) return 6;
    pn65_lock();
    rc=pn63_write((const void *)ptr,len);
    pn65_unlock();
    if(!rc) pn64_sent++;
    else pn64_busy++;
    if(pn64_calls<=8UL || !(pn64_calls&63UL))
       (pn_debug ? Printf("DD_DEC S64: LanWrite count=%x len=%x rc=%x accepted=%x rejected=%x\n",
              (unsigned int)pn64_calls,(unsigned int)len,(unsigned int)rc,
              (unsigned int)pn64_sent,(unsigned int)pn64_busy) : 0);
    /* Return the transport status, never false success on a busy DMA ring. */
    return rc;
}
static int pn64_lan_probe(PN24_U32 port,PN24_U32 a,PN24_U32 b)
{
    (void)port;(void)a;(void)b;
    return pn63_ready()?0:6;
}
static int pn64_lan_read(PN24_U32 port,PN24_U32 a,PN24_U32 *reply)
{
    (void)port;(void)a;
    if(reply)*reply=0;
    /* LIBLAND read returns one 32-bit scalar. This is not an RX frame
     * endpoint; do not expose arbitrary DMA buffers in the reply. */
    return 6;
}
static void *kernel_table[3] = {
    (void *)pn24_notice,(void *)pn24_notice,(void *)pn24_notice
};
static void *hrm_table[1] = {(void *)pn72_hrm_notify};
static void *generic_table[19] = {
    (void *)pn65_getinfo, /* GetInfo */
    (void *)pn65_setinfo, /* SetInfo */
    (void *)pn65_dev_init, /* Init */
    (void *)pn65_dev_term, /* Terminate */
    0, 0,
    (void *)pn65_open, /* Open */
    (void *)pn65_close, /* Close */
    0,0,0,0,0,0,0,0,0,0,0
};
static void *lan_table[3] = {
    (void *)pn64_lan_write, /* LIBLAND _XLanWrite */
    (void *)pn64_lan_probe, /* LIBLAND _XLanProbe */
    (void *)pn64_lan_read /* LIBLAND _XLanRead: unsupported scalar */
};

static int pn24_hrm_init(PN24_U32 prev,PN24_U32 *msg,
                         PN24_U32 *next,void *handlers)
{
    PN24_U32 sig1=0,sig2=0,port=0;
    int rc;
    ddhrmsrv_signature(&sig1,&sig2);
    rc=port_create_portclass(_mk_portspace_self_,prev,sig1,sig2,&port);
    if (rc) return rc;
    rc=ddhrmsrv_server_init(handlers);
    if (rc) return rc;
    *msg=ddhrmsrv_buffer_size();
    *next=port;
    return 0;
}

int pn24_register(PN24_U32 *max_msg,PN24_U32 *rpc_port)
{
    PN24_U32 msg=0,port=0,max=0;
    int rc;
    if (!max_msg || !rpc_port) return -1;
    (pn_debug ? Printf("DD_DEC S24: register kernel RPC\n") : 0);
    rc=dd_rpc_init_kernel(0,&msg,&port,kernel_table);
    if (rc) {(pn_debug ? Printf("DD_DEC S24: kernel RPC failed rc=%x\n",rc) : 0);return rc;}
    max=msg;
    (pn_debug ? Printf("DD_DEC S24: kernel OK, register HRM\n") : 0);
    rc=pn24_hrm_init(port,&msg,&port,hrm_table);
    if (rc) {(pn_debug ? Printf("DD_DEC S24: HRM RPC failed rc=%x\n",rc) : 0);return rc;}
    if (msg>max) max=msg;
    (pn_debug ? Printf("DD_DEC S24: HRM OK, register generic\n") : 0);
    rc=dd_rpc_init_generic(port,&msg,&port,generic_table);
    if (rc) {(pn_debug ? Printf("DD_DEC S24: generic RPC failed rc=%x\n",rc) : 0);return rc;}
    if (msg>max) max=msg;
    (pn_debug ? Printf("DD_DEC S24: generic OK, register LAN\n") : 0);
    rc=dd_rpc_init_lan(port,&msg,&port,lan_table);
    if (rc) {(pn_debug ? Printf("DD_DEC S24: LAN RPC failed rc=%x\n",rc) : 0);return rc;}
    if (msg>max) max=msg;
    *max_msg=max;
    *rpc_port=port;
    (pn_debug ? Printf("DD_DEC S24: RPC registration complete, max=%x port=%x\n",max,port) : 0);
    (pn_debug ? Printf("DD_DEC S75: HRM notifier installed; LAN and generic callbacks active\n") : 0);
    return 0;
}

int pn24_demux(void *req,void *reply,PN24_U32 a,PN24_U32 b)
{
    if (dd_gen_drv_server(req,reply,a,b)==1) return 1;
    if (dd_lan_drv_server(req,reply,a,b)==1) return 1;
    if (ddhrmsrv_server(req,reply,a,b)==1) return 1;
    if (notify_server(req,reply,a,b)==1) return 1;
    return 0;
}
int pn24_ready(const char *stage,PN24_U32 rpc_port,PN24_U32 *receive_port)
{
    /* DD_ET3 passes its portClass global, argv[1] and output port.
     * Here the registered class port is supplied explicitly. */
    int rc=DriverReady(rpc_port,stage,receive_port);
    (pn_debug ? Printf("DD_DEC S24: DriverReady rc=%x receive=%x\n",rc,*receive_port) : 0);
    if(!rc && receive_port && *receive_port)pn65_init(rpc_port,*receive_port);
    return rc;
}
int pn24_serve(PN24_U32 max_msg,PN24_U32 receive_port)
{
    (pn_debug ? Printf("DD_DEC S24: entering mk_msg_server max=%x receive=%x\n",max_msg,receive_port) : 0);
    return mk_msg_server(pn24_demux,max_msg,receive_port);
}
