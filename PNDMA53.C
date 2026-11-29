/* Stage 59: IBM OS/2 PPC wiring-list lifetime and DMA allocator.
 * Verified argument positions from DD_SCSI0.DYN my_kmemalloc and
 * my_kvtophys at 02008d08 and 02008e1c.
 * Stage 59: IBM SCSI wiring_init() at 0x0200FDC8 first calls
 * io_wiring_list_allocate() at 0x0200FEE8, then passes its handle as
 * the second argument of io_wire() (wiring_alloc_com, 0x02010464).
 * The input capability to io_wiring_list_allocate() is not proven for
 * our driver; test actual privileged ports and log each result.
 * DMA continues only after wiring and physical-contiguity checks.
 */
#include "PNDMA53.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern void *malloc(unsigned int);
extern void free(void *);
static D53_U32 alt_vmport;
void d53_vmport(D53_U32 p){alt_vmport=p;}
extern D53_U32 _mk_vmspace_self_;
extern D53_U32 io_control_port;
extern D53_U32 dma_control_port;
extern D53_U32 host_control_port;
extern int vm_allocate(D53_U32,D53_U32 *,D53_U32,int);
extern int vm_deallocate(D53_U32,D53_U32,D53_U32);
extern int io_wiring_list_allocate(D53_U32,D53_U32 *);
extern int io_wiring_list_destroy(D53_U32);
extern int io_wire(D53_U32,D53_U32,D53_U32,D53_U32,D53_U32,
                   D53_U32 *,D53_U32 *,D53_U32 *);
extern int io_unwire(D53_U32,D53_U32,D53_U32);
extern int io_virt_to_phys(D53_U32,D53_U32,D53_U32,
                           D53_U32 *,D53_U32 *,D53_U32 *);
#define D53_PAGE 4096UL
#define D53_MAX  65536UL
static void clear(D53_BLOCK *b){unsigned int i;unsigned char *v=(unsigned char*)b;
 for(i=0;i<sizeof(*b);i++)v[i]=0;}
/* This translates a 1-byte span and reconstructs physical address
 * from offset+base exactly as IBM my_kvtophys does. */
static int phys(D53_U32 port,D53_U32 va,D53_U32 *out){
 D53_U32 offset=0,size=100UL,base=0;
 int rc;
 if(!port||!out)return -1;
 rc=io_virt_to_phys(port,va,1UL,&offset,&size,&base);
 if(rc)return rc; /* Propagate the exact Mach RPC error to the log. */
 if(!size||base>0xffffffffUL-offset)return -2;
 /* Blackhawk PReP Raven inbound PCI DRAM window begins at 0x80000000.
 * io_virt_to_phys returns CPU physical RAM coordinates.
 * Convert to PCI bus address once, consistently for rings and buffers. */
 *out=(base+offset)|0x80000000UL;return 0;
}
int d53_check(D53_BLOCK *b){
 D53_U32 va,pa,pn,n,first;
 if(!b||!b->allocated||!b->wired||!b->cpu||!b->length)return -1;
 va=(D53_U32)b->cpu;
 if(phys(b->physport,va,&first))return -2;
 if(first!=b->bus)return -3;
 /* Check page boundaries AND last byte; reject noncontiguous runs. */
 for(n=D53_PAGE-(va&(D53_PAGE-1));n<b->length;n+=D53_PAGE){
   if(phys(b->physport,va+n,&pn)||pn!=first+n)return -4;
 }
 if(phys(b->physport,va+b->length-1,&pa)||pa!=first+b->length-1)return -5;
 return 0;
}
void d53_free(D53_BLOCK *b){
 if(!b)return;
 if(b->wired && b->vmport){
   int rc=io_unwire(b->vmport,(D53_U32)b->cpu,b->length);
   (pn_debug ? Printf("DD_DEC S59: io_unwire rc=%x VA=%x\n",(unsigned)rc,(unsigned)b->cpu) : 0);
 }
 if(b->wireport){
   int rc=io_wiring_list_destroy(b->wireport);
   (pn_debug ? Printf("DD_DEC S59: wiring_list_destroy rc=%x port=%x\n",
          (unsigned)rc,(unsigned)b->wireport) : 0);
 }
 if(b->allocated){
   if(b->heap){if(b->raw)free(b->raw);}
   else if(b->vmport){
     int rc=vm_deallocate(b->vmport,(D53_U32)b->cpu,b->length);
     (pn_debug ? Printf("DD_DEC S59: vm_deallocate rc=%x port=%x\n",(unsigned)rc,(unsigned)b->vmport) : 0);
   }
 }
 clear(b);
}
int d53_alloc(D53_BLOCK *b,D53_U32 bytes,D53_U32 alignment){
 D53_U32 va=0,pa=0,orig=bytes,rc1=0,rc2=0;
 D53_U32 cap[4],pport[4],handle=0;
 unsigned int k,j,attempt,duplicate,ok;
 int rc;
 if(!b||!bytes||bytes>D53_MAX||alignment>D53_PAGE||
    (alignment&(alignment-1))||!io_control_port)return -1;
 clear(b);
 bytes=(bytes+D53_PAGE-1)&~(D53_PAGE-1);
 (pn_debug ? Printf("DD_DEC S59: allocation size=%x vmspace=%x special6=%x dm=%x\n",
       (unsigned)bytes,(unsigned)_mk_vmspace_self_,(unsigned)alt_vmport,
       (unsigned)dma_control_port) : 0);
 if(_mk_vmspace_self_){
   rc1=vm_allocate(_mk_vmspace_self_,&va,bytes,1);
   (pn_debug ? Printf("DD_DEC S59: vm_allocate(vmspace) rc=%x VA=%x\n",(unsigned)rc1,(unsigned)va) : 0);
   if(!rc1&&va)b->vmport=_mk_vmspace_self_;
 }
 if(!b->vmport && alt_vmport && alt_vmport!=_mk_vmspace_self_){
   va=0;
   rc2=vm_allocate(alt_vmport,&va,bytes,1);
   (pn_debug ? Printf("DD_DEC S59: vm_allocate(special6) rc=%x VA=%x\n",(unsigned)rc2,(unsigned)va) : 0);
   if(!rc2&&va)b->vmport=alt_vmport;
 }
 if(b->vmport){
   b->cpu=(void*)va;b->length=bytes;b->allocated=1;
 }else{
   D53_U32 ptr;
   /* Experimental fallback: page-align a libc allocation, then validate
    * every bus address with io_virt_to_phys before allowing card DMA.
    * Do NOT free the original pointer while it is wired. */
   b->raw=malloc(bytes+D53_PAGE);
   (pn_debug ? Printf("DD_DEC S59: malloc fallback raw=%x requested=%x\n",
          (unsigned)b->raw,(unsigned)(bytes+D53_PAGE)) : 0);
   if(!b->raw)return -2;
   ptr=((D53_U32)b->raw+D53_PAGE-1)&~(D53_PAGE-1);
   b->cpu=(void*)ptr;b->length=bytes;b->allocated=1;b->heap=1;
   b->vmport=_mk_vmspace_self_? _mk_vmspace_self_:alt_vmport;
 }
 va=(D53_U32)b->cpu;
 if((va&(alignment-1))!=0){d53_free(b);return -3;}
 /* SCSI wiring_init creates a wiring-list port BEFORE io_wire. */
 cap[0]=dma_control_port;
 cap[1]=io_control_port;
 cap[2]=b->vmport?b->vmport:_mk_vmspace_self_;
 cap[3]=host_control_port;
 ok=0;
 for(k=0;k<4 && !ok;k++){
   if(!cap[k])continue;
   duplicate=0;
   for(j=0;j<k;j++)if(cap[k]==cap[j])duplicate=1;
   if(duplicate)continue;
   handle=0;
   rc=io_wiring_list_allocate(cap[k],&handle);
   (pn_debug ? Printf("DD_DEC S59: list_alloc source=%x rc=%x handle=%x\n",
          (unsigned)cap[k],(unsigned)rc,(unsigned)handle) : 0);
   if(rc || !handle)continue;
   b->wirecount=100UL;
   b->wireinfo=0;
   rc=io_wire(b->vmport?b->vmport:_mk_vmspace_self_,handle,
              va,bytes,3UL,b->wirelist,&b->wirecount,&b->wireinfo);
   (pn_debug ? Printf("DD_DEC S59: io_wire vm=%x handle=%x rc=%x count=%x info=%x\n",
          (unsigned)b->vmport,(unsigned)handle,(unsigned)rc,
          (unsigned)b->wirecount,(unsigned)b->wireinfo) : 0);
   if(!rc){ b->wireport=handle; b->wired=1;ok=1; }
   else {
     int drc=io_wiring_list_destroy(handle);
     (pn_debug ? Printf("DD_DEC S59: list_destroy_failed_wire rc=%x handle=%x\n",
            (unsigned)drc,(unsigned)handle) : 0);
   }
 }
 if(!ok){d53_free(b);return -4;}
 if(b->wirecount>100UL){d53_free(b);return -7;}
 /* The SCSI helper takes a caller-supplied translation port. Try the
  * allocated list port before the two global privileges. */
 pport[0]=b->wireport;
 pport[1]=dma_control_port;
 pport[2]=io_control_port;
 pport[3]=b->vmport;
 ok=0;
 for(attempt=0;attempt<4 && !ok;attempt++){
   if(!pport[attempt])continue;
   duplicate=0;
   for(j=0;j<attempt;j++)if(pport[attempt]==pport[j])duplicate=1;
   if(duplicate)continue;
   pa=0;
   rc=phys(pport[attempt],va,&pa);
   (pn_debug ? Printf("DD_DEC S59: virt_to_phys port=%x rc=%x VA=%x PA=%x\n",
          (unsigned)pport[attempt],(unsigned)rc,(unsigned)va,(unsigned)pa) : 0);
   if(!rc){b->physport=pport[attempt];ok=1;}
 }
 if(!ok){d53_free(b);return -5;}
 b->bus=pa;
 rc=d53_check(b);
 (pn_debug ? Printf("DD_DEC S59: DMA continuity rc=%x PA=%x alignment=%x origin=%x\n",
        (unsigned)rc,(unsigned)pa,(unsigned)alignment,(unsigned)b->heap) : 0);
 if((pa&(alignment-1))!=0 || rc){d53_free(b);return -6;}
 (pn_debug ? Printf("DD_DEC S59: wired DMA VA=%x bus=%x size=%x origin=%s\n",
        (unsigned)va,(unsigned)pa,(unsigned)bytes,b->heap?"heap":"vm") : 0);
 (void)orig;(void)rc1;(void)rc2;
 return 0;
}
