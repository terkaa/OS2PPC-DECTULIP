/* Stage 32: typed resource and PCI-bus information from IBM HRM objects.
 * IBM binaries analysed: LIBHRMW.SO and HRM.DYN.
 * The RPC wrappers for the two read calls use:
 *   DO_subtypeIOAddress(r3=obj,r4=instance,r5=key,r6=&a,
 *                       r7=&b,r8=&c,r9=operation)
 *   DO_subtypeIrqLevel(r3=obj,r4=instance,r5=key,r6=&irq,
 *                      r7=operation)
 * In HRM.DYN server functions do_subtypeIOAddress and
 * do_subtypeIrqLevel, operation 5 reads stored subtype fields.
 * No direct PCI access, DMA or IRQ attachment is performed.
 * NOTE: RPC return status alone does not prove the child's subtype;
 * logs deliberately report candidates, not asserted assignments.
 */
#include "PNHRM.H"
extern int Printf(const char *, ...);
extern int pn_debug;
extern int HRM_ObjectLookupPortByName(unsigned long, const char *, unsigned long *);
extern int DO_getListOfChildrenPorts(unsigned long, unsigned long *, unsigned long *);
extern int DO_subtypeIOAddress(unsigned long, unsigned long, unsigned long,
                               unsigned long *, unsigned long *, unsigned long *,
                               unsigned long);
extern int DO_subtypeIrqLevel(unsigned long, unsigned long, unsigned long,
                              unsigned long *, unsigned long);
/* IBM LIBHRM.SO DO_getObjectTypeInfo at 0xF68 saves arguments r4-r7
 * as four pointer outputs. The HRM server do_getObjectTypeInfo
 * at 0x0200CB74 uses object fields +100,+104,+108 and a fourth
 * type-related output. Treat all fields as raw until decoded.
 */
extern int DO_getObjectTypeInfo(unsigned long, unsigned long *,
                                unsigned long *, unsigned long *,
                                unsigned long *);
/* ABI established from LIBHRMW.SO 0x954: r3 port, r4/r5 keys,
 * r6/r7 output pointers, r8 operation (5 = read). */
extern int DO_subtypeBusPCI(unsigned long, unsigned long, unsigned long,
                            unsigned long *, unsigned long *, unsigned long);
/* ABI from LIBHRM.SO 0x444: r3 service port, r4..r7 output pointers.
 * All outputs are raw information and must NOT be treated as mapped VA. */
extern int DO_getIOAddressTargets(unsigned long, unsigned long *,
                                  unsigned long *, unsigned long *,
                                  unsigned long *);
#define DEC_HRM_NAME "pci1/21011:1"
#define MAX_CHILDREN 12UL
#define READ_SUBTYPE 5UL

/* Read-only candidate decoding. All outputs initialized, no state changes.
 * 'instance' and 'key' are zero for the stored-object read operation;
 * this follows the read-global path at HRM.DYN 0200f548 and 0200f9dc.
 */
static void pn30_decode(unsigned long obj, unsigned long index)
{
    unsigned long type0=0UL,type1=0UL,type2=0UL,type3=0UL;
    unsigned long pcia=0UL,pcib=0UL;
    unsigned long first=0UL, second=0UL, third=0UL, irq=0UL;
    int type_rc, pci_rc, io_rc, irq_rc;
    type_rc=DO_getObjectTypeInfo(obj,&type0,&type1,&type2,&type3);
    (pn_debug ? Printf("DD_DEC S32: child=%x port=%x TYPE rc=%x a=%x b=%x c=%x d=%x\n",
           (unsigned int)index,(unsigned int)obj,(unsigned int)type_rc,
           (unsigned int)type0,(unsigned int)type1,
           (unsigned int)type2,(unsigned int)type3) : 0);
    pci_rc=DO_subtypeBusPCI(obj,0UL,0UL,&pcia,&pcib,READ_SUBTYPE);
    (pn_debug ? Printf("DD_DEC S32: child=%x PCI-read rc=%x v0=%x v1=%x\n",
           (unsigned int)index,(unsigned int)pci_rc,
           (unsigned int)pcia,(unsigned int)pcib) : 0);
    /* The subtype reads below remain diagnostic. Even a success rc=0
     * does not establish resource type, as Stage 30 demonstrated. */
    io_rc=DO_subtypeIOAddress(obj,0UL,0UL,&first,&second,&third,READ_SUBTYPE);
    (pn_debug ? Printf("DD_DEC S32: child=%x port=%x IO-read rc=%x v0=%x v1=%x v2=%x\n",
           (unsigned int)index,(unsigned int)obj,(unsigned int)io_rc,
           (unsigned int)first,(unsigned int)second,(unsigned int)third) : 0);
    irq_rc=DO_subtypeIrqLevel(obj,0UL,0UL,&irq,READ_SUBTYPE);
    (pn_debug ? Printf("DD_DEC S32: child=%x port=%x IRQ-read rc=%x level=%x\n",
           (unsigned int)index,(unsigned int)obj,(unsigned int)irq_rc,
           (unsigned int)irq) : 0);
    if (irq_rc==0 && type_rc==0 && type1==3UL)
        (pn_debug ? Printf("DD_DEC S32: child=%x IRQ=%x candidate; instance descriptor will confirm\n",
               (unsigned int)index,(unsigned int)irq) : 0);
    if (io_rc==0 && first!=0UL && second!=0UL)
        (pn_debug ? Printf("DD_DEC S32: child=%x I/O candidate; mapping NOT enabled\n",
               (unsigned int)index) : 0);
}

void pn25_hrm_probe(void)
{
    unsigned long device=0UL, array=0UL, count=0UL, n, k;
    unsigned long t0=0UL,t1=0UL,t2=0UL,t3=0UL;
    int targets_rc;
    const unsigned long *ports;
    int rc;
    (pn_debug ? Printf("DD_DEC S32: lookup %s\n",DEC_HRM_NAME) : 0);
    rc=HRM_ObjectLookupPortByName(0UL,DEC_HRM_NAME,&device);
    (pn_debug ? Printf("DD_DEC S32: lookup rc=%x device_port=%x\n",
           (unsigned int)rc,(unsigned int)device) : 0);
    if (rc!=0 || device==0UL) return;
    (pn_debug ? Printf("DD_DEC S107: IRQ selected from HRM instance descriptor\n") : 0);
    targets_rc=DO_getIOAddressTargets(device,&t0,&t1,&t2,&t3);
    (pn_debug ? Printf("DD_DEC S32: I/O targets rc=%x p0=%x n0=%x p1=%x n1=%x (RAW)\n",
           (unsigned int)targets_rc,(unsigned int)t0,(unsigned int)t1,
           (unsigned int)t2,(unsigned int)t3) : 0);
    rc=DO_getListOfChildrenPorts(device,&array,&count);
    (pn_debug ? Printf("DD_DEC S32: children rc=%x count=%x array=%x\n",
           (unsigned int)rc,(unsigned int)count,(unsigned int)array) : 0);
    if (rc!=0 || !array || !count) return;
    n=count;
    if (n>MAX_CHILDREN) {n=MAX_CHILDREN;(pn_debug ? Printf("DD_DEC S32: truncating child list\n") : 0);}
    ports=(const unsigned long *)array;
    for (k=0UL;k<n;++k) {
        unsigned long port=ports[k];
        (pn_debug ? Printf("DD_DEC S32: child=%x port=%x\n",
               (unsigned int)k,(unsigned int)port) : 0);
        if (port!=0UL) pn30_decode(port,k);
    }
    (pn_debug ? Printf("DD_DEC S33: resource decoding complete; IRQ and DMA not activated\n") : 0);
}
