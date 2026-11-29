/* Stage 52: IBM imported I/O-control and pioAccess probe.
 * Uses port_create_set, port_create, port_insert_right, port_move_member.
 * HRM combo/descriptor queries are still experimental. MMIO mapping,
 * CSR0 read disabled until VM mapping ABI verified; IRQ and DMA disabled.
 */
#include "PNPIO.H"
#include "PN54.H"
#include "PN66.H"
#include "PN67.H"
#include "PN68.H"
#include "PNDMA53.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern unsigned long task_self(void);
/* DD_SCSI0.DYN ctlr_init() passes this imported OBJECT to HRM. */
extern unsigned long _mk_task_self_;
/* From LIBDDPIO.SO mapAccess at 0x270-0x280: task, 6, &port. */
extern int task_get_special_port(unsigned long,unsigned long,unsigned long *);
extern unsigned long _mk_portspace_self_;
extern int port_create(unsigned long,unsigned long,unsigned long *);
extern int port_move_member(unsigned long,unsigned long,unsigned long);
extern int port_create_set(unsigned long,unsigned long *);
extern int port_insert_right(unsigned long,unsigned long *,unsigned long,unsigned long);
extern int port_deallocate(unsigned long,unsigned long);
/* Stage90: dedicated blocking Mach message server on the HRM client port.
 * This is not a polling worker and does not change scheduler priority. */
extern void *cthread_fork(void *(*fn)(void *),void *);
extern void cthread_detach(void *);
extern int mk_msg_server(int (*demux)(void *,void *,unsigned long,unsigned long),
                         unsigned long,unsigned long);
extern int pn24_demux(void *,void *,unsigned long,unsigned long);
static volatile unsigned long pn90_client_running;
static unsigned long pn90_client_port;
static void *pn90_client_server(void *unused)
{
    int rc;
    (void)unused;
    (pn_debug ? Printf("DD_DEC S90: HRM CLIENT SERVER ENTER port=%x\n",(unsigned)pn90_client_port) : 0);
    rc=mk_msg_server(pn24_demux,8096UL,pn90_client_port);
    (pn_debug ? Printf("DD_DEC S90: HRM CLIENT SERVER EXIT rc=%x\n",(unsigned)rc) : 0);
    pn90_client_running=0UL;
    return (void *)0;
}
static int pn90_start_client(unsigned long port)
{
    void *thread;
    if(pn90_client_running)return 0;
    pn90_client_port=port;
    pn90_client_running=1UL;
    thread=cthread_fork(pn90_client_server,(void *)0);
    if(!thread){
       pn90_client_running=0UL;
       (pn_debug ? Printf("DD_DEC S90: HRM CLIENT SERVER FORK FAILED\n") : 0);
       return 6;
    }
    cthread_detach(thread);
    (pn_debug ? Printf("DD_DEC S90: HRM CLIENT SERVER FORKED port=%x\n",(unsigned)port) : 0);
    return 0;
}

extern int port_get_set_status(unsigned long,unsigned long,unsigned long **,unsigned long *);
extern int HRM_ObjectRequestInstance(unsigned long,unsigned long,unsigned long);
extern int HRM_ComboFindAndAddInst(const char *, const char *, const void *,
                                    unsigned long *, void **);
extern int HRM_ObjectIOAddress(void *,unsigned long,unsigned long,unsigned long,void **);
#define DEC37_DEVICE "pci1/21011:1"
#define DEC37_BAR     0x3EFFFE80UL
#define DEC37_SIZE    0x80UL
#define DEC37_FLAGS   0x0F000000UL
#define DEC37_MAXRES  16UL
#ifndef DEC40_DO_HRM
#define DEC40_DO_HRM 1
#endif
#ifndef DEC40_DO_MAP
#define DEC40_DO_MAP 1
#endif
#ifndef DEC40_DO_CSR
#define DEC40_DO_CSR 0
#endif

/* Exact three-word request argument read from DD_ET3.DYN at 02002724-
 * 02002778, and consumed by LIBHRMW.SO::get_instance at 00001bb0-1bbc:
 *   [0] name length, [1] name address, [2] existing client Mach port.
 */
struct dec37_req {
    unsigned long name_len;
    const char *name;
    unsigned long client_port;
};

/* Stage73: cache IBM's two HRM instance identity words for deferred
 * HRM_ObjectRequestInstance after the driver's generic Init RPC.
 * DD_ET3 lan_ctlr_init 0x020029b4-0x020029c4 uses root[0], root[4], 1.
 * Do not request here: device-manager generic Init should run first. */
static unsigned long pn73_instance_port;
static unsigned long pn73_instance_id;
static unsigned long pn73_instance_requested;
int pn37_request_instance(void)
{
    int rc;
    if (pn73_instance_requested) return 0;
    if (!pn73_instance_port || !pn73_instance_id) {
        (pn_debug ? Printf("DD_DEC S73: HRM request deferred: no valid instance identity port=%x id=%x\n",
               (unsigned)pn73_instance_port,(unsigned)pn73_instance_id) : 0);
        return 6;
    }
    (pn_debug ? Printf("DD_DEC S73: HRM_ObjectRequestInstance port=%x id=%x flags=1\n",
           (unsigned)pn73_instance_port,(unsigned)pn73_instance_id) : 0);
    rc=HRM_ObjectRequestInstance(pn73_instance_port,pn73_instance_id,1UL);
    (pn_debug ? Printf("DD_DEC S73: HRM_ObjectRequestInstance rc=%x\n",(unsigned)rc) : 0);
    if (!rc)pn73_instance_requested=1UL;
    return rc;
}

static unsigned long dec37_strlen(const char *s)
{
    unsigned long n=0;
    while(s[n] && n<64UL)++n;
    return n;
}

/* LIBMK.SO port_get_set_status: (portspace, set, &members, &count).
 * Only read the list if the kernel query succeeds. The reply buffer is
 * kept for the lifetime of this process (one boot-time probe). */
int pn37_port_in_set(unsigned long port_set,unsigned long port)
{
    unsigned long *members=0, count=0, i;
    int rc;
    if(!port_set || !port)return -1;
    rc=port_get_set_status(_mk_portspace_self_,port_set,&members,&count);
    (pn_debug ? Printf("DD_DEC S74: set-status rc=%x set=%x members=%x count=%x\n",
           (unsigned)rc,(unsigned)port_set,(unsigned)members,(unsigned)count) : 0);
    if(rc || (count && !members) || count>1024UL)return -1;
    for(i=0;i<count;++i){
        if(members[i]==port){
            (pn_debug ? Printf("DD_DEC S74: port=%x verified in DriverReady receive set\n",(unsigned)port) : 0);
            return 1;
        }
    }
    (pn_debug ? Printf("DD_DEC S74: port=%x NOT in DriverReady receive set\n",(unsigned)port) : 0);
    return 0;
}

void pn37_pio_probe(unsigned long rpc_class,unsigned long port_set,const char *instance_name)
{
    struct dec37_req req;
    unsigned long root_port=0, nchild, i, client_port=0;
#if DEC40_DO_MAP
    unsigned long task, api_task, map_port=0;
    int special_rc;
    unsigned long j;
#endif
    unsigned long *root, *child, *irq_candidate=0;
    unsigned long irq_count=0;
    void *instance=0, *selected=0;
#if DEC40_DO_MAP
    unsigned long *ctrl;
    void *mapped=0;
#endif
    unsigned long **children;
    int rc;
    if(!instance_name||!instance_name[0])instance_name="dec0";
    req.name_len=dec37_strlen(instance_name);
    req.name=instance_name;
    (pn_debug ? Printf("DD_DEC S47: HRM instance request, BAR=%x length=%x IRQ=HRM\n",
           (unsigned int)DEC37_BAR,(unsigned int)DEC37_SIZE) : 0);
    if(!rpc_class||!port_set||req.name_len==0||req.name_len>=64UL){
        (pn_debug ? Printf("DD_DEC S47: invalid RPC class/port set/name; no access\n") : 0);return;
    }
    /* Stage74: proven on PowerStack. Stage73 port_create(...,0,...)
     * returned rc=14. Stage72 port_create(...,rpc_class,...) returned
     * rc=0, and port_move_member returned 11 (already in a port set).
     * Check membership of DriverReady's receive set before doing any
     * move. Never put the instance port in an orphan port set. */
    (pn_debug ? Printf("DD_DEC S75: instance port create class=%x receive=%x\n",
           (unsigned)rpc_class,(unsigned)port_set) : 0);
    rc=port_create(_mk_portspace_self_,rpc_class,&client_port);
    (pn_debug ? Printf("DD_DEC S75: port_create rc=%x port=%x\n",
           (unsigned)rc,(unsigned)client_port) : 0);
    if(rc||!client_port)return;
    rc=port_insert_right(_mk_portspace_self_,&client_port,client_port,20UL);
    (pn_debug ? Printf("DD_DEC S75: port_insert_right rc=%x port=%x\n",
           (unsigned)rc,(unsigned)client_port) : 0);
    if(rc){ (void)port_deallocate(_mk_portspace_self_,client_port);return; }
    /* Stage75: port_create with the registered RPC class creates an
     * instance port already associated with the class receive mechanism.
     * Stage72/74 port_move_member returned 11; Stage74's set query also
     * returned 11. Neither failure establishes the port is unserviced.
     * Do not move, query, or gate HRM instance registration on membership.
     */
    (pn_debug ? Printf("DD_DEC S75: instance port=%x created with class=%x; no set move\n",
           (unsigned)client_port,(unsigned)rpc_class) : 0);
    /* Stage90: main mk_msg_server receives on DriverReady's set, not
     * necessarily this independently allocated instance client port.
     * Listen explicitly on the client port before HRM can notify it.
     * Do not claim the instance if this receiver cannot be started. */
    if(pn90_start_client(client_port)){
        (pn_debug ? Printf("DD_DEC S90: no HRM client receiver, aborting registration\n") : 0);
        return;
    }
    req.client_port=client_port;
    (pn_debug ? Printf("DD_DEC S47: client=%x instance=%s name_len=%x\n",
           (unsigned int)client_port,instance_name,(unsigned int)req.name_len) : 0);
    /* 'HRM_ROOT' is the exact root token used by DD_ET3; this call obtains
     * an IBM-created instance descriptor tree, not a synthetic descriptor.
     */
    rc=HRM_ComboFindAndAddInst("HRM_ROOT",DEC37_DEVICE,&req,&root_port,&instance);
    (pn_debug ? Printf("DD_DEC S47: ComboFindAndAddInst rc=%x root=%x descriptor=%x\n",
           (unsigned int)rc,(unsigned int)root_port,(unsigned int)(unsigned long)instance) : 0);
    if(rc||!instance){(pn_debug ? Printf("DD_DEC S47: instance unavailable; no mapping\n") : 0);return;}
    root=(unsigned long *)instance;
    /* Identity words as in IBM DD_ET3's HRM_ObjectRequestInstance call. */
    pn73_instance_port=root[0];
    pn73_instance_id=root[4];
    (pn_debug ? Printf("DD_DEC S73: HRM root identity port=%x id=%x (request in Init)\n",
           (unsigned)pn73_instance_port,(unsigned)pn73_instance_id) : 0);
    nchild=root[15];
    (pn_debug ? Printf("DD_DEC S47: descriptor type=%x children=%x array=%x\n",
           (unsigned int)root[8],(unsigned int)nchild,(unsigned int)root[16]) : 0);
    /* IBM DD_ET3 expects a combination descriptor type 11 at offset +32,
       with child count at +60 and array pointer at +64. */
    if(root[8]!=11UL || nchild==0UL || nchild>DEC37_MAXRES || !root[16]){
        (pn_debug ? Printf("DD_DEC S47: unexpected IBM descriptor layout; no mapping\n") : 0);return;
    }
    children=(unsigned long **)(unsigned long)root[16];
    for(i=0;i<nchild;++i){
        child=children[i];
        if(!child){(pn_debug ? Printf("DD_DEC S47: child %x NULL\n",(unsigned int)i) : 0);continue;}
        (pn_debug ? Printf("DD_DEC S47: child=%x descriptor=%x type=%x base=%x size=%x flags=%x\n",
          (unsigned int)i,(unsigned int)(unsigned long)child,
          (unsigned int)child[8],(unsigned int)child[11],
          (unsigned int)child[12],(unsigned int)child[13]) : 0);
        /* Stage 71: preserve MMIO and I/O child descriptors for the
         * complete IBM interrupt-registration resource array. */
        if(child[8]==1UL || child[8]==2UL)
           pn68_resource(child,(unsigned long *)0);
        if(child[8]==3UL){
           ++irq_count;
           irq_candidate=child;
        }
        if(child[8]==4UL){
           pn67_resource(child,(unsigned long *)0);pn68_resource(child,(unsigned long *)0);
        }
        if(child[8]==2UL && child[11]==DEC37_BAR &&
           child[12]==DEC37_SIZE && child[13]==DEC37_FLAGS)
           selected=child;
    }
    /* Only a unique type-3 instance descriptor may select the IRQ.
     * Raw subtype RPC reads are diagnostic, not authoritative. */
    if(irq_count!=1UL || !irq_candidate || !PN107_IRQ_VALID(irq_candidate[11])){
        (pn_debug ? Printf("DD_DEC S107: invalid or ambiguous IRQ resources count=%x level=%x; no mapping\n",
           (unsigned)irq_count,(unsigned)(irq_candidate?irq_candidate[11]:0UL)) : 0);
        return;
    }
    (pn_debug ? Printf("DD_DEC S107: SELECT IRQ=%x (decimal %d) descriptor=%x\n",
       (unsigned)irq_candidate[11],(unsigned)irq_candidate[11],(unsigned long)irq_candidate) : 0);
    pn66_irq_resource(irq_candidate);
    pn67_resource((unsigned long *)0,irq_candidate);
    pn68_resource((unsigned long *)0,irq_candidate);
    if(!selected){(pn_debug ? Printf("DD_DEC S47: no matching MMIO descriptor; no mapping\n") : 0);return;}
#if DEC40_DO_MAP
    /* DD_SCSI0.DYN, ctlr_init 0x02009944-0x0200995C:
     * GOT at 0x02023960 has R_PPC_GLOB_DAT -> _mk_task_self_.
     * lwz r4,0(r12) passes the VALUE of this imported data object.
     * No task_self() call is made at the HRM call site.
     */
    task=_mk_task_self_;
    api_task=task_self();
    (pn_debug ? Printf("DD_DEC S47: SCSI task object=%x task_self()=%x%s\n",
           (unsigned int)task,(unsigned int)api_task,
           (task==api_task)?" SAME":" DIFFERENT") : 0);
    if(!task){(pn_debug ? Printf("DD_DEC S47: SCSI task object is zero; no mapping\n") : 0);return;}
    /* LIBDDPIO.SO mapAccess(): task_get_special_port(task,6,&port)
     * then vm_map(port,...). Report the map port for the IBM SCSI task
     * value. This is a handle, not a VA; never dereference it.
     */
    special_rc=task_get_special_port(task,6UL,&map_port);
    (pn_debug ? Printf("DD_DEC S47: special_port task=%x which=6 rc=%x port=%x\n",
           (unsigned int)task,(unsigned int)special_rc,(unsigned int)map_port) : 0);
    if(special_rc || !map_port)
        (pn_debug ? Printf("DD_DEC S47: special-port query failed; HRM map attempted independently\n") : 0);
    (pn_debug ? Printf("DD_DEC S47: map begin task=%x resource_desc=%x via IBM HRM\n",
      (unsigned int)task,(unsigned int)(unsigned long)selected) : 0);
    /* The task input is now the same data symbol used by IBM SCSI.
     * DD_SCSI0.DYN ctlr_init 0x02009944-0x0200995C supplies
     * descriptor, *_mk_task_self_, 0, 2, output.
     */
    rc=HRM_ObjectIOAddress(selected,task,0UL,2UL,&mapped);
    (pn_debug ? Printf("DD_DEC S47: HRM_ObjectIOAddress rc=%x mapped=%x\n",
           (unsigned int)rc,(unsigned int)(unsigned long)mapped) : 0);
    if(rc||!mapped){(pn_debug ? Printf("DD_DEC S47: mapping failed; CSR untouched\n") : 0);return;}
    /* Returned object is an IBM PIO context, not necessarily the VA itself.
     * Only inspect the fields observed in the DD_ET3 path, then report the
     * suspected mapped CSR VA. Device memory is NOT dereferenced by default.
     */
    /* The HRM descriptor tree itself lives near 0x1D00 on this OS/2
     * PowerPC boot. Small, aligned user pointers are valid here; do not
     * reject the PIO context merely for being below 0x10000.
     */
    if(((unsigned long)mapped & 3UL)!=0UL){
        (pn_debug ? Printf("DD_DEC S47: unaligned context pointer; no access\n") : 0);return;
    }
    (pn_debug ? Printf("DD_DEC S47: context inspection begin ptr=%x\n",
           (unsigned int)(unsigned long)mapped) : 0);
    ctrl=(unsigned long *)mapped;
    /* Verified Stage41 behavior: ctx[7]=0x20E80 raised KERN_INVALID_ADDRESS
     * on a raw LWZ.  Never load from this address in Stage 47.  Report
     * all nine context dwords; these are readable RAM, not device MMIO.
     */
    for(j=0;j<9UL;++j)
        (pn_debug ? Printf("DD_DEC S47: ctx[%x]=%x\n",(unsigned int)j,(unsigned int)ctrl[j]) : 0);
    if(ctrl[0]!=0x10UL || (ctrl[1]&0x10UL)==0UL ||
       (ctrl[7]&3UL)!=0UL || !ctrl[7]){
        (pn_debug ? Printf("DD_DEC S47: unexpected PIO context; CSR0 untouched\n") : 0);return;
    }
    (pn_debug ? Printf("DD_DEC S47: map base=%x CSR candidate=%x\n",
           (unsigned int)ctrl[8],(unsigned int)ctrl[7]) : 0);
    if(special_rc || !map_port){
        (pn_debug ? Printf("DD_DEC S47: map port unavailable; VM probe skipped\n") : 0);return;
    }
    /* Independent IBM host/PIO path with the verified HRM resource.
     * Only the newly mapped region is VM-read; no CPU MMIO dereference.
     */
    rc=pn54_run(task,map_port);
    (pn_debug ? Printf("DD_DEC S54: hardware test completed rc=%x\n",(unsigned int)rc) : 0);
    /* DEC112: route PIRQ A before entering generic Init/HRM IRQ attach.
     * A failed route must not prevent OS/2 from booting; the RX worker
     * later refuses to arm CSR7 unless boot routing was verified. */
    if(!rc){
        rc=pn112_boot_route_irq9(irq_candidate[11]);
        (pn_debug ? Printf("DD_DEC S112: BOOT ROUTE rc=%x; CSR7 MASKED\n",(unsigned int)rc) : 0);
    }

#else
    (pn_debug ? Printf("DD_DEC S47: matched BAR descriptor; mapping disabled by build guard\n") : 0);
#endif
}
