/* Stage 54: RPC setup and IBM HRM MMIO mapping diagnostic.
 * No device writes, DMA, or IRQ-handler installation. LAN callbacks remain stubs.
 */
#include "PNRPC.H"
#include "PNHRM.H"
#include "TULIP.H"
#include "PNPIO.H"
#include "PN65.H"
#include "PN66.H"
#include "PN67.H"
#include "PN68.H"
extern int dd_init_debug_log(unsigned long,unsigned long,unsigned long,unsigned long);
extern int Printf(const char *,...);
/* Read once before driver threads start; never changed thereafter. */
int pn_debug=0;

/* Keep the first non-option instance name; -d can precede or follow it. */
static const char *pn110_args(int argc,char **argv)
{
    const char *name=0,*arg;
    int i;
    pn_debug=0;
    for(i=1;argv && i<argc;i++){
        arg=argv[i];
        if(!arg || !arg[0])continue;
        if(arg[0]=='-' && arg[1]=='d' && arg[2]=='\0')pn_debug=1;
        else if(!name && arg[0]!='-')name=arg;
    }
    return name ? name : "dec0";
}
int main(int argc,char **argv,char **envp)
{
    PN24_U32 max_msg=0,rpc_port=0,receive_port=0;
    const char *stage;
    int rc;
    (void)envp;
    stage=pn110_args(argc,argv);
    /* Keep IBM library initialization in both modes. */
    dd_init_debug_log(4096UL,128UL,1UL,1UL);
    (pn_debug ? Printf("DD_DEC S110: debug enabled; argc=%x instance=%s\n",(unsigned)argc,stage) : 0);
    (pn_debug ? Printf("DD_DEC Stage 77: native startup OK, entering RPC setup\n") : 0);

    rc=pn24_register(&max_msg,&rpc_port);
    if (rc) {(pn_debug ? Printf("DD_DEC Stage 24: registration failed rc=%x\n",rc) : 0);return rc;}
    if (max_msg<8096UL) max_msg=8096UL; /* IBM DD_ET3 minimum */
    rc=pn24_ready(stage,rpc_port,&receive_port);
    if (rc) {(pn_debug ? Printf("DD_DEC Stage 24: DriverReady failed rc=%x\n",rc) : 0);return rc;}
    if (!receive_port) {
        (pn_debug ? Printf("DD_DEC Stage 24: no receive port; cannot enter server loop\n") : 0);
        return 1;
    }
    /* Continue boot even if HRM discovery or PIO mapping fails. */
    pn25_hrm_probe();
    pn37_pio_probe(rpc_port,receive_port,stage);
    (pn_debug ? Printf("DD_DEC S55: %s\n",tul_stage()) : 0);
    (pn_debug ? Printf("DD_DEC Stage 77: IRQ HRM attach deferred; RX worker OFF\n") : 0);
    rc=pn66_validate(); /* No interrupt registration until IBM ABI verified. */
    (pn_debug ? Printf("DD_DEC S66: IRQ resource check rc=%x\n",rc) : 0);
    rc=pn67_boot();
    (pn_debug ? Printf("DD_DEC S67: interrupt resource check rc=%x\n",rc) : 0);
    /* Stage74: do not attempt IRQ attach before the device manager's
     * generic Init and HRM_ObjectRequestInstance. This previously got
     * 0xf803c001. PN65.C attempts it only after a successful request. */
    (pn_debug ? Printf("DD_DEC S74: IRQ attach deferred to generic Init after HRM grant\n") : 0);
    rc=pn24_serve(max_msg,receive_port);
    (pn_debug ? Printf("DD_DEC Stage 24: mk_msg_server returned rc=%x\n",rc) : 0);
    return rc;
}
