/* Stage 52: use the SCSI driver's imported I/O-control capability.
 * DD_SCSI0.DYN::get_priv_ports reads io_control_port as an imported
 * 4-byte data object, without a host RPC.
 * LIBDDPIO.SO pioAccess at 0xe4c:
 *   r3=BAR, r4=length, r5=class, r6=flags,
 *   r7=task, r8=0, r9=io_control, r10=pio_context.
 * pioAccess -> pioInit -> io_get_io_memory -> mapAccess -> vm_map.
 * For MMIO, class 0x10 agrees with HRM_ObjectIOAddress's context.
 */
#include "PNMAP52.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern PN52_U32 io_control_port;
extern PN52_U32 _mk_vmspace_self_;
extern int pioAccess(PN52_U32,PN52_U32,PN52_U32,PN52_U32,
                     PN52_U32,PN52_U32,PN52_U32,PN52_U32 *);
extern PN52_U32 foo_pioProcVirtAddr(PN52_U32 *,PN52_U32);
extern int vm_read(PN52_U32,PN52_U32,PN52_U32,void **,PN52_U32 *);
extern int vm_deallocate(PN52_U32,PN52_U32,PN52_U32);
#define PN52_MMIO_CLASS 0x10UL
#define PN52_MAX_LEN 0x100000UL
/* Keep descriptor alive after this function returns. */
static PN52_U32 pn52_ctx[32];
int pn52_probe(PN52_U32 task, PN52_U32 map_port,
               PN52_U32 physical, PN52_U32 length, PN52_U32 flags)
{
    PN52_U32 io_port=0UL, va=0UL, read_size=0UL;
    void *read_data=0;
    unsigned int i;
    int rc;
    if(!task || !map_port || !physical || (physical & 3UL) ||
       length<4UL || length>PN52_MAX_LEN || flags!=0x0F000000UL){
        (pn_debug ? Printf("DD_DEC S52: invalid HRM BAR, size, flags or task; not mapping\n") : 0);
        return -1;
    }
    /* Use IBM SCSI's supplied global, not an invalid host RPC. */
    io_port=io_control_port;
    (pn_debug ? Printf("DD_DEC S52: imported io_control_port=%x task=%x\n",
           (unsigned int)io_port,(unsigned int)task) : 0);
    if(!io_port || io_port==(PN52_U32)-1){
        (pn_debug ? Printf("DD_DEC S52: no supplied I/O capability; skip PIO\n") : 0);
        return -3;
    }
    for(i=0U;i<32U;++i)pn52_ctx[i]=0UL;
    (pn_debug ? Printf("DD_DEC S52: pioAccess begin BAR=%x len=%x flags=%x task=%x\n",
           (unsigned int)physical,(unsigned int)length,
           (unsigned int)flags,(unsigned int)task) : 0);
    rc=pioAccess(physical,length,PN52_MMIO_CLASS,flags,
                 task,0UL,io_port,pn52_ctx);
    (pn_debug ? Printf("DD_DEC S52: pioAccess rc=%x ctx0=%x ctx1=%x\n",
           (unsigned int)rc,(unsigned int)pn52_ctx[0],
           (unsigned int)pn52_ctx[1]) : 0);
    if(rc){
        (pn_debug ? Printf("DD_DEC S52: map failed; no CSR access\n") : 0);
        return rc;
    }
    va=foo_pioProcVirtAddr(pn52_ctx,0UL);
    (pn_debug ? Printf("DD_DEC S52: mapped VA=%x ctx[3]=%x ctx[6]=%x ctx[7]=%x ctx[8]=%x\n",
           (unsigned int)va,(unsigned int)pn52_ctx[3],
           (unsigned int)pn52_ctx[6],(unsigned int)pn52_ctx[7],
           (unsigned int)pn52_ctx[8]) : 0);
    if((pn52_ctx[1]&0x10UL)==0UL || !va || (va&3UL)){
        (pn_debug ? Printf("DD_DEC S52: missing map flag or invalid VA; no read\n") : 0);
        return -4;
    }
    /* Read every register independently through the verified Mach VM
     * mapping. CSR offsets are eight-byte spaced on the DEC 21040.
     * Never dereference MMIO with a raw PPC load here. */
    {
        static const PN52_U32 off[] = {
             0x00UL,0x18UL,0x20UL,0x28UL,0x30UL,0x38UL,0x40UL
        };
        PN52_U32 values[7];
        unsigned int n, good=0U;
        for(n=0U;n<7U;++n){
            PN52_U32 thisva=foo_pioProcVirtAddr(pn52_ctx,off[n]);
            read_data=0;
            read_size=0;
            if(!thisva || (thisva&3UL) || off[n]+4UL>length){
                (pn_debug ? Printf("DD_DEC S52: CSR offset=%x invalid VA/bounds\n",
                       (unsigned int)off[n]) : 0);
                continue;
            }
            rc=vm_read(map_port,thisva,4UL,&read_data,&read_size);
            (pn_debug ? Printf("DD_DEC S52: CSR@%x VM rc=%x size=%x VA=%x\n",
                   (unsigned int)off[n],(unsigned int)rc,
                   (unsigned int)read_size,(unsigned int)thisva) : 0);
            if(!rc && read_data && read_size==4UL &&
               (((PN52_U32)read_data&3UL)==0UL)){
                values[n]=*(const PN52_U32 *)read_data;
                good++;
                (pn_debug ? Printf("DD_DEC S52: CSR@%x raw=%x\n",
                       (unsigned int)off[n],(unsigned int)values[n]) : 0);
            }
            if(!rc && read_data && read_size && _mk_vmspace_self_){
                int drc=vm_deallocate(_mk_vmspace_self_,
                                       (PN52_U32)read_data,read_size);
                (pn_debug ? Printf("DD_DEC S52: VM release rc=%x\n",(unsigned int)drc) : 0);
            }
        }
        if(good==7U)
            (pn_debug ? Printf("DD_DEC S52: step1/2 register snapshot PASS, spacing=8\n") : 0);
        else
            (pn_debug ? Printf("DD_DEC S52: step1/2 INCOMPLETE good=%x/7\n",good) : 0);
        /* This is a check of the virtual mapping and register spacing,
         * not a verified PCI vendor/device-id read. */
        (pn_debug ? Printf("DD_DEC S52: step3 PCI_COMMAND requires verified config read/write binding\n") : 0);
        (pn_debug ? Printf("DD_DEC S52: step4 SW reset not performed without verified MMIO write/flush\n") : 0);
        (pn_debug ? Printf("DD_DEC S52: step5 RX/TX DMA and IRQ9 require verified OS/2 platform callbacks\n") : 0);
    }
    rc=0;
    (pn_debug ? Printf("DD_DEC S52: no direct CSR loads/writes; IRQ9 and DMA disabled\n") : 0);
    return rc;
}
