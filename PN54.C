/* Stage 62 Blackhawk DEC21040 DMA TX ownership and TU recovery.
 * Stage 54 experimental DEC21040 DMA and interrupt instrumentation.
 * IBM PIO mapping from known-working Stage51 and wired memory from Stage53.
 * Attempts CSR software reset, RX/TX descriptors, PCI-visible DMA and a
 * broadcast EtherType 88B5 test frame. No speculative PCI config RPCs.
 * Interrupt attachment is not enabled until the handler delivery contract
 * can be established; ring processing is polled on this first live test.
 */
#include "PN54.H"
#include "PNDMA53.H"
#include "PNIRQ54.H"
extern int Printf(const char *,...);
extern int pn_debug;
extern unsigned long io_control_port;
extern unsigned long _mk_vmspace_self_;
extern int pioAccess(unsigned long,unsigned long,unsigned long,unsigned long,
                     unsigned long,unsigned long,unsigned long,unsigned long *);
extern unsigned long foo_pioProcVirtAddr(unsigned long *,unsigned long);
extern void foo_vmRegWrite32(unsigned long *,unsigned long,unsigned long);
extern int vm_read(unsigned long,unsigned long,unsigned long,void **,unsigned long *);
extern int vm_deallocate(unsigned long,unsigned long,unsigned long);
#define R0 0x00UL
#define R1 0x08UL
#define R2 0x10UL
#define R3 0x18UL
#define R4 0x20UL
#define R5 0x28UL
#define R6 0x30UL
#define R7 0x38UL
#define R8 0x40UL
#define R9 0x48UL
#define R13 0x68UL
#define R14 0x70UL
#define R15 0x78UL
#define OWN 0x80000000UL
#define TXFIRST 0x20000000UL
#define TXLAST 0x40000000UL
#define TXINT 0x80000000UL
#define TXEND 0x02000000UL
#define RXCHAIN 0x01000000UL
#define RX_SLOTS 8UL
#define RX_STRIDE 32UL
#define RX_SIZE 1536UL
#define RX_PAGES (RX_SLOTS/2UL)
#define SWRESET 1UL
#define RXSTART 2UL
#define TXSTART 0x2000UL
#define RX_PROMISC 0x40UL
#define N_POLL 250000UL
#define MMIOBASE 0x3efffe80UL
#define MMIOLEN 0x80UL
#define MMIOFLAGS 0x0f000000UL

typedef unsigned long U32;
typedef struct {volatile U32 status,control,buf1,buf2;} DESC;
static U32 pio[32];
static D53_BLOCK rxring,txring,rxbuf[RX_PAGES],txbuf;
static U32 rx_next;
static volatile U32 *rx, *tx;
static unsigned int active;
static unsigned int live;
static U32 tx_count, rx_count, tx_busy, rx_drops;
static unsigned int mapped;
static U32 map_port;
static void write32(U32 off,U32 v);
static int read32(U32 off,U32 *value);
static void fence(void);
static unsigned char pn65_mac[6];
static unsigned int pn65_mac_ok;
int pn65_get_mac(unsigned char *out){
 unsigned int i;
 if(!out||!pn65_mac_ok)return 0;
 for(i=0;i<6;i++)out[i]=pn65_mac[i];
 return 1;
}
static int pn65_rom_mac(void){
 U32 v=0;unsigned int i,j,bad=0;unsigned int allzero=1,allff=1;
 /* DEC21040 ROMCmd: write zero to reset serial ROM pointer, then
  * read six successive bytes. Bit31 busy. Bounded Mach reads. */
 write32(R9,0UL);fence();
 for(i=0;i<6;i++){
   for(j=0;j<256U;j++){
     if(read32(R9,&v))return -1;
     if(!(v&0x80000000UL))break;
   }
   if(j==256U){bad++;break;}
   pn65_mac[i]=(unsigned char)(v&0xffUL);
   if(pn65_mac[i])allzero=0;
   if(pn65_mac[i]!=0xffU)allff=0;
 }
 if(bad || allzero || allff || (pn65_mac[0]&1U)){
    (pn_debug ? Printf("DD_DEC S65: CSR9 MAC unavailable or invalid (bad=%x)\n",bad) : 0);
    pn65_mac_ok=0;return -1;
 }
 pn65_mac_ok=1;
 (pn_debug ? Printf("DD_DEC S65: ROM MAC=%x:%x:%x:%x:%x:%x\n",
        (unsigned)pn65_mac[0],(unsigned)pn65_mac[1],(unsigned)pn65_mac[2],
        (unsigned)pn65_mac[3],(unsigned)pn65_mac[4],(unsigned)pn65_mac[5]) : 0);
 return 0;
}

static int read32(U32 off,U32 *value){
 void *cp=0;U32 length=0,va;int rc;
 if(!mapped||!value||off+4UL>MMIOLEN||(off&7UL))return -1;
 va=foo_pioProcVirtAddr(pio,off);
 if(!va)return -2;
 rc=vm_read(map_port,va,4UL,&cp,&length);
 if(rc||length!=4UL||!cp){
   (pn_debug ? Printf("DD_DEC S54: CSR read off=%x rc=%x len=%x\n",(unsigned int)off,(unsigned int)rc,(unsigned int)length) : 0);
   if(!rc&&cp&&length) (void)vm_deallocate(_mk_vmspace_self_,(U32)cp,length);
   return -3;
 }
 *value=*(volatile U32 *)cp;
 (void)vm_deallocate(_mk_vmspace_self_,(U32)cp,length);
 return 0;
}
static void write32(U32 off,U32 v){
 /* IBM function performs the actual PPC stwx to mapped register. */
 foo_vmRegWrite32(pio,off,v);
}
static void fence(void){
#if defined(__GNUC__) && defined(__powerpc__)
 __asm__ __volatile__("sync" ::: "memory");
#else
 /* The MetaWare build uses a separate assembly fence implementation. */
 pn54_sync();
#endif
}
extern void pn54_dcbf(void *);
extern void pn54_dcbst(void *);
extern void pn54_dcbi(void *);
static void cacheout(void *p,U32 n){
 U32 a=((U32)p)&~31UL,end=((U32)p)+n;
 for(;a<end;a+=32UL)pn54_dcbst((void *)a);
 fence();
}
/* Only use on cache lines already cleaned before handing ownership to DMA.
 * dcbf is unprivileged but may write back dirty lines. The descriptor
 * cache line must not be modified by the CPU while the device owns it. */
static void cachein(void *p,U32 n){
 U32 a=((U32)p)&~31UL,end=((U32)p)+n;
 for(;a<end;a+=32UL)pn54_dcbi((void *)a);
 fence();
}
static void zero(void *p,U32 n){unsigned char *q=(unsigned char *)p;while(n--)*q++=0;}
static void release_all(void){
 U32 i;
 if(mapped && active){write32(R7,0);write32(R6,0);}
 d53_free(&txbuf);
 for(i=0;i<RX_PAGES;i++)d53_free(&rxbuf[i]);
 d53_free(&txring); d53_free(&rxring);
 active=0;
}
static int alloc_all(void){
 int rc;U32 i;
 rc=d53_alloc(&rxring,4096UL,32UL);if(rc){(pn_debug ? Printf("DD_DEC S55: RX ring alloc error=%x\n",(unsigned)rc) : 0);return -1;}
 rc=d53_alloc(&txring,4096UL,32UL);if(rc){(pn_debug ? Printf("DD_DEC S55: TX ring alloc error=%x\n",(unsigned)rc) : 0);return -2;}
 rc=d53_alloc(&rxbuf[0],4096UL,32UL);if(rc){(pn_debug ? Printf("DD_DEC S55: RX buffer alloc error=%x\n",(unsigned)rc) : 0);return -3;}
 rc=d53_alloc(&txbuf,4096UL,32UL);if(rc){(pn_debug ? Printf("DD_DEC S55: TX buffer alloc error=%x\n",(unsigned)rc) : 0);return -4;}
 /* Each RX payload page is independently wired: no multi-page
  * physical contiguity requirement. Preserve original first four allocations. */
 for(i=1;i<RX_PAGES;i++){
   rc=d53_alloc(&rxbuf[i],4096UL,32UL);
   if(rc){(pn_debug ? Printf("DD_DEC S111: RX page alloc failed i=%x rc=%x\n",(unsigned)i,(unsigned)rc) : 0);return -3;}
 }
 return 0;
}
/* Explicit RDES3 chaining, one descriptor per 32-byte cache line.
 * TX retains its original single descriptor and CSR0 stays unchanged. */
static volatile U32 *rx_desc(U32 i){
 return (volatile U32 *)((unsigned char *)rxring.cpu+i*RX_STRIDE);
}
static unsigned char *rx_data(U32 i){
 return (unsigned char *)rxbuf[i/2UL].cpu+(i%2UL)*RX_SIZE;
}
static U32 rx_bus(U32 i){
 return rxbuf[i/2UL].bus+(i%2UL)*RX_SIZE;
}
static void rx_init(void){
 U32 i;volatile U32 *d;
 rx_next=0;rx=rx_desc(0);
 for(i=0;i<RX_PAGES;i++)zero(rxbuf[i].cpu,4096UL);
 for(i=0;i<RX_SLOTS;i++){
   d=rx_desc(i);
   d[0]=OWN;d[1]=RX_SIZE|RXCHAIN;d[2]=rx_bus(i);
   d[3]=rxring.bus+((i+1UL)%RX_SLOTS)*RX_STRIDE;
   cacheout(rx_data(i),RX_SIZE);
   cacheout((void *)d,16UL);
 }
 (pn_debug ? Printf("DD_DEC S111: RX ring slots=%x stride=%x pages=%x\n",(unsigned)RX_SLOTS,(unsigned)RX_STRIDE,(unsigned)RX_PAGES) : 0);
}
static void frame_init(unsigned char *f){
 unsigned int i;
 /* Broadcast frame for monitoring on a connected Ethernet host.
  * Locally administered test source; custom EtherType 88B5.
  * 60 bytes without FCS; controller inserts FCS. */
 for(i=0;i<6;i++)f[i]=0xff;
 f[6]=0x02;f[7]=0x00;f[8]=0x00;f[9]=0x21;f[10]=0x04;f[11]=0x00;
 f[12]=0x88;f[13]=0xb5;
 for(i=14;i<60;i++)f[i]=0;
 f[14]='O';f[15]='S';f[16]='/';f[17]='2';
 f[18]=' ';f[19]='P';f[20]='P';f[21]='C';
 f[22]=' ';f[23]='S';f[24]='5';f[25]='4';
}
/* DEC106: read-only PReP interrupt-controller diagnostic mappings.
 * LIBDDPIO pioInit/getMemClass uses 1 for ISA I/O, with little-endian
 * sparse port addressing; foo_pioProcVirtAddr computes each byte address.
 * DD_SCSI0.DYN fix_sio uses pioAccess(0x800,0xff,0x100,0x0f000000,...)
 * for the SIO bridge config aperture. Kernel picinit accesses 0x80800860..63.
 * Keep mappings for driver lifetime; do not map/unmap during RX/TX.
 */
static U32 pn106_ctx[4][32];
static const U32 pn106_base[4]={0x20UL,0xa0UL,0x4d0UL,0x800UL};
static const U32 pn106_len[4]={2UL,2UL,2UL,0xffUL};
static unsigned int pn106_ok[4];
static U32 pn106_byte(unsigned int n,U32 off){
 U32 va,base,len;
 if(n>=4U || !pn106_ok[n] || off>=pn106_len[n])return 0xffffffffUL;
 va=foo_pioProcVirtAddr(pn106_ctx[n],off);
 base=pn106_ctx[n][8];len=pn106_ctx[n][9];
 if(!va || !base || va<base || va-base>=len)return 0xffffffffUL;
 fence();
 return (U32)*(volatile unsigned char *)va;
}
/* DEC112: program PIRQ A at boot after the existing MMIO mappings,
 * before HRM registers/attaches the handler. CSR7 stays masked.
 * At RX start verify only: never write bridge routing from the worker.
 * Require the tested bridge identity, IRQ9, trigger mode and routing.
 */
static int pn112_route_ready;
static int pn112_route(U32 irq,int boot){
 U32 a,b,c,d,pcicon,m,s,e,va,base,len,csrva,csr7,after;
 if(!boot && !pn112_route_ready){(pn_debug ? Printf("DD_DEC S112: REFUSE boot route not verified\n") : 0);return -10;}
 if(irq!=9UL){(pn_debug ? Printf("DD_DEC S112: REFUSE IRQ=%x (requires RDF IRQ9)\n",(unsigned)irq) : 0);return -1;}
 if(!mapped || !live || !pn106_ok[3]){
   (pn_debug ? Printf("DD_DEC S112: REFUSE missing hardware mapping\n") : 0);return -2;
 }
 csrva=foo_pioProcVirtAddr(pio,R7);
 if(!csrva || (csrva&3UL))return -2;
 fence();csr7=*(volatile U32 *)csrva;fence();
 if(csr7&0x1ffffUL){(pn_debug ? Printf("DD_DEC S112: REFUSE CSR7 not masked=%x\n",(unsigned)csr7) : 0);return -3;}
 if(pn106_byte(3U,0UL)!=0x86UL || pn106_byte(3U,1UL)!=0x80UL ||
    pn106_byte(3U,2UL)!=0x84UL || pn106_byte(3U,3UL)!=0x04UL){
   (pn_debug ? Printf("DD_DEC S112: REFUSE wrong SIO identity\n") : 0);return -4;
 }
 a=pn106_byte(3U,0x60UL);b=pn106_byte(3U,0x61UL);
 c=pn106_byte(3U,0x62UL);d=pn106_byte(3U,0x63UL);
 pcicon=pn106_byte(3U,0x40UL);
 m=pn106_byte(0U,1UL);s=pn106_byte(1U,1UL);e=pn106_byte(2U,1UL);
 (pn_debug ? Printf("DD_DEC S112: %s A=%x B=%x C=%x D=%x PCICON=%x IMR1=%x IMR2=%x ELCR1=%x\n",
    boot?"BOOT BEFORE":"RX VERIFY",(unsigned)a,(unsigned)b,(unsigned)c,(unsigned)d,(unsigned)pcicon,
    (unsigned)m,(unsigned)s,(unsigned)e) : 0);
 if((a!=0x0aUL && a!=9UL) || b!=0x0bUL || c!=0x0eUL || d!=0x0fUL){
   (pn_debug ? Printf("DD_DEC S112: REFUSE unexpected PIRQ routing\n") : 0);return -5;
 }
 if(pcicon>0xffUL || !(pcicon&0x20UL)){
   (pn_debug ? Printf("DD_DEC S112: REFUSE PCI interrupt enable absent\n") : 0);return -6;
 }
 /* IRQ9 and cascade may be masked until HRM grants the resource.
  * At RX start require both unmasked and the boot route still intact. */
 if(m>0xffUL || s>0xffUL || e>0xffUL || !(e&2UL) ||
    (!boot && ((m&4UL) || (s&2UL)))){
   (pn_debug ? Printf("DD_DEC S112: REFUSE IRQ9 PIC mask/trigger state\n") : 0);return -7;
 }
 if(!boot){
   if(a!=9UL){(pn_debug ? Printf("DD_DEC S112: REFUSE boot route changed; no write\n") : 0);return -11;}
   (pn_debug ? Printf("DD_DEC S112: RX ROUTE VERIFIED IRQ9 (read only)\n") : 0);return 0;
 }
 if(a==9UL){(pn_debug ? Printf("DD_DEC S112: BOOT PIRQ A already IRQ9; no write\n") : 0);return 0;}
 /* Do not reroute into an already-enabled IRQ9 before our handler exists. */
 if(!(s&2UL)){(pn_debug ? Printf("DD_DEC S112: REFUSE boot IRQ9 already unmasked\n") : 0);return -12;}
 /* The same mapped byte address has already been read successfully.
  * A byte store cannot overwrite the adjacent SCSI routing byte.
  * sync before/after the MMIO store; read back before CSR7 arm. */
 va=foo_pioProcVirtAddr(pn106_ctx[3],0x60UL);
 base=pn106_ctx[3][8];len=pn106_ctx[3][9];
 if(!va || !base || va<base || va-base>=len)return -8;
 (pn_debug ? Printf("DD_DEC S112: WRITE PIRQ A a -> 9 va=%x\n",(unsigned)va) : 0);
 fence();*(volatile unsigned char *)va=9U;fence();
 after=pn106_byte(3U,0x60UL);
 b=pn106_byte(3U,0x61UL);c=pn106_byte(3U,0x62UL);d=pn106_byte(3U,0x63UL);
 (pn_debug ? Printf("DD_DEC S112: AFTER A=%x B=%x C=%x D=%x PCICON=%x\n",
    (unsigned)after,(unsigned)b,(unsigned)c,(unsigned)d,
    (unsigned)pn106_byte(3U,0x40UL)) : 0);
 if(after!=9UL || b!=0x0bUL || c!=0x0eUL || d!=0x0fUL ||
    pn106_byte(3U,0x40UL)!=pcicon){
   /* Restore just A on failed verification; do not touch other bytes. */
   fence();*(volatile unsigned char *)va=(unsigned char)a;fence();
   (pn_debug ? Printf("DD_DEC S112: VERIFY FAIL restored A readback=%x; CSR7 MASKED\n",
      (unsigned)pn106_byte(3U,0x60UL)) : 0);return -9;
 }
 (pn_debug ? Printf("DD_DEC S112: BOOT ROUTE VERIFIED IRQ9\n") : 0);return 0;
}
int pn112_boot_route_irq9(U32 irq){
 int rc;
 pn112_route_ready=0;
 rc=pn112_route(irq,1);
 if(!rc)pn112_route_ready=1;
 return rc;
}
/* Keep the DEC110 worker interface, now strictly read-only. */
int pn108_route_irq9(U32 irq){return pn112_route(irq,0);}
void pn106_pic_sample(U32 sample){
 U32 m,s,e0,e1,mc,sc,v0,v1,d0,d1;
 U32 r0,r1,r2,r3;
 /* OCW3 is deliberately not written: CMD reads reflect the kernel's
  * existing IRR/ISR selection. Mask and ELCR reads are unambiguous. */
 m=pn106_byte(0U,1UL);s=pn106_byte(1U,1UL);
 e0=pn106_byte(2U,0UL);e1=pn106_byte(2U,1UL);
 mc=pn106_byte(0U,0UL);sc=pn106_byte(1U,0UL);
 (pn_debug ? Printf("DD_DEC S106: PIC sample=%x IMR1=%x IMR2=%x ELCR0=%x ELCR1=%x CMD1=%x CMD2=%x\n",
    (unsigned)sample,(unsigned)m,(unsigned)s,(unsigned)e0,(unsigned)e1,(unsigned)mc,(unsigned)sc) : 0);
 v0=pn106_byte(3U,0UL);v1=pn106_byte(3U,1UL);
 d0=pn106_byte(3U,2UL);d1=pn106_byte(3U,3UL);
 /* Verify the 82378IB identity before interpreting routing registers. */
 if(v0!=0x86UL || v1!=0x80UL || d0!=0x84UL || d1!=0x04UL){
   (pn_debug ? Printf("DD_DEC S106: SIO sample=%x ID bytes=%x:%x:%x:%x ROUTE NOT READ\n",
      (unsigned)sample,(unsigned)v0,(unsigned)v1,(unsigned)d0,(unsigned)d1) : 0);
   return;
 }
 r0=pn106_byte(3U,0x60UL);r1=pn106_byte(3U,0x61UL);
 r2=pn106_byte(3U,0x62UL);r3=pn106_byte(3U,0x63UL);
 (pn_debug ? Printf("DD_DEC S106: SIO sample=%x ID=8086:0484 PIRQ A=%x B=%x C=%x D=%x\n",
    (unsigned)sample,(unsigned)r0,(unsigned)r1,(unsigned)r2,(unsigned)r3) : 0);
}
static void pn106_map(U32 task){
 unsigned int n;
 U32 i,kind;
 int rc;
 for(n=0;n<4U;n++){
   for(i=0;i<32UL;i++)pn106_ctx[n][i]=0UL;
   pn106_ok[n]=0U;
   kind=(n==3U)?0x100UL:1UL;
   (pn_debug ? Printf("DD_DEC S106: MAP ENTER port=%x len=%x kind=%x\n",
      (unsigned)pn106_base[n],(unsigned)pn106_len[n],(unsigned)kind) : 0);
   rc=pioAccess(pn106_base[n],pn106_len[n],kind,MMIOFLAGS,task,0UL,
                io_control_port,pn106_ctx[n]);
   if(!rc && (pn106_ctx[n][1]&0x10UL) && pn106_ctx[n][8] && pn106_ctx[n][9])pn106_ok[n]=1U;
   (pn_debug ? Printf("DD_DEC S106: MAP EXIT port=%x rc=%x class=%x phys=%x va=%x size=%x ok=%x\n",
      (unsigned)pn106_base[n],(unsigned)rc,(unsigned)pn106_ctx[n][0],
      (unsigned)pn106_ctx[n][6],(unsigned)pn106_ctx[n][8],
      (unsigned)pn106_ctx[n][9],pn106_ok[n]) : 0);
 }
 pn106_pic_sample(0UL);
}

int pn54_run(U32 task,U32 port){
 U32 csr0=0,csr5=0,csr6=0,rv=0;
 U32 spins=0,i;int rc;
 U32 csr7=0;
 unsigned char *txb;
 map_port=port;active=0;mapped=0;live=0;tx_busy=0;tx_count=0;rx_count=0;rx_drops=0;
 d53_vmport(port);
 if(!task||!port||!io_control_port){
  (pn_debug ? Printf("DD_DEC S54: no task/map/IO capability\n") : 0);return -1;
 }
 for(i=0;i<32UL;i++)pio[i]=0;
 rc=pioAccess(MMIOBASE,MMIOLEN,0x10UL,MMIOFLAGS,task,0,io_control_port,pio);
 (pn_debug ? Printf("DD_DEC S54: pioAccess rc=%x ctx0=%x ctx1=%x\n",(unsigned int)rc,(unsigned int)pio[0],(unsigned int)pio[1]) : 0);
 if(rc||!(pio[1]&0x10UL))return -2;
 mapped=1;
 if(read32(R0,&csr0)||read32(R5,&csr5)||read32(R6,&csr6))return -3;
 (void)read32(R7,&csr7); pnirq_log("BEFORE",csr5,csr7);
 (pn_debug ? Printf("DD_DEC S54: BEFORE CSR0=%x CSR5=%x CSR6=%x VA=%x\n",(unsigned int)csr0,(unsigned int)csr5,(unsigned int)csr6,(unsigned int)foo_pioProcVirtAddr(pio,0)) : 0);
 /* The initial S51 read proves MMIO works. Hardware reset is now intentional. */
 write32(R7,0); write32(R6,0);fence();
 write32(R0,SWRESET);fence();
 for(spins=0;spins<100000UL;spins++){
  if(read32(R0,&rv))break;
  if(!(rv&SWRESET))break;
 }
 (pn_debug ? Printf("DD_DEC S54: RESET polls=%x CSR0=%x\n",(unsigned int)spins,(unsigned int)rv) : 0);
 if(spins==100000UL || (rv&SWRESET))return -4;
 /* Nonzero CSR0 configuration: use default little-endian descriptors.
  * The host is PPC little-endian as confirmed by running ELF binaries. */
 if(read32(R5,&csr5))return -5;
 (void)read32(R7,&csr7); pnirq_log("RESET",csr5,csr7);
 (pn_debug ? Printf("DD_DEC S54: RESET status CSR5=%x\n",(unsigned int)csr5) : 0);
 (void)pn65_rom_mac();
 rc=alloc_all();
 (pn_debug ? Printf("DD_DEC S55: DMA alloc rc=%x\n",(unsigned int)rc) : 0);
 if(rc){release_all();return -6;}
 if(d53_check(&rxring)||d53_check(&txring)||d53_check(&txbuf)){
  (pn_debug ? Printf("DD_DEC S54: DMA contiguity FAIL\n") : 0);release_all();return -7;
 }
 for(i=0;i<RX_PAGES;i++){
   if(d53_check(&rxbuf[i])){release_all();return -7;}
 }
 (pn_debug ? Printf("DD_DEC S54: DMA RXring=%x TXring=%x RXbuf=%x TXbuf=%x\n",
  (unsigned int)rxring.bus,(unsigned int)txring.bus,(unsigned int)rxbuf[0].bus,(unsigned int)txbuf.bus) : 0);
 zero(rxring.cpu,4096UL);zero(txring.cpu,4096UL);
 zero(txbuf.cpu,4096UL);
 tx=(volatile U32 *)txring.cpu;txb=(unsigned char *)txbuf.cpu;
 rx_init();
 tx[0]=0; tx[1]=60UL|TXFIRST|TXLAST|TXINT|TXEND;
 tx[2]=txbuf.bus;tx[3]=0;
 frame_init(txb);
 /* Flush RX and TX payloads before handing their descriptors to DMA.
  * The RX buffer remains CPU-clean until the controller releases OWN. */
 cacheout((void *)txb,60UL); cacheout((void *)tx,16UL);
 fence();
 (pn_debug ? Printf("DD_DEC S62: TX prepared status=%x ctrl=%x buffer=%x ring=%x\n",
        (unsigned)tx[0],(unsigned)tx[1],(unsigned)tx[2],(unsigned)txring.bus) : 0);
 /* Stage65 service mode: leave TX unowned until first DD_LanWrite.
  * Earlier startup self-test left OWN=1 when link was unavailable and
  * blocked every subsequent RPC write with TX_BUSY. */
 (pn_debug ? Printf("DD_DEC S65: TX descriptor idle for LAN requests status=%x\n",(unsigned)tx[0]) : 0);
 /* CSR3/CSR4 take bus-visible physical ring addresses. */
 write32(R3,rxring.bus);write32(R4,txring.bus);fence();
 (void)read32(R5,&csr5);(void)read32(R7,&csr7);pnirq_log("RINGS",csr5,csr7);
 (void)read32(R3,&rv);
 (pn_debug ? Printf("DD_DEC S54: CSR3=%x expected=%x\n",(unsigned int)rv,(unsigned int)rxring.bus) : 0);
 (void)read32(R4,&rv);
 (pn_debug ? Printf("DD_DEC S54: CSR4=%x expected=%x\n",(unsigned int)rv,(unsigned int)txring.bus) : 0);
 /* WARNING: PCI_COMMAND memory + bus mastering must already be enabled
  * by firmware/HRM. No verified config-write binding is available here. */
 (pn_debug ? Printf("DD_DEC S65: programming DEC21040 10BASE-T SIA (Linux verified values)\n") : 0);
 /* Linux de2104x: 21040 10BASE-T half-duplex:
  * CSR13=0x8f01, CSR14=0xffff, CSR15=0. Reset SIA before selecting.
  * Do not apply 21041-specific autonegotiation values. */
 write32(R13,0UL);fence();
 write32(R14,0xffffUL);write32(R15,0UL);fence();
 write32(R13,0x8f01UL);fence();
 /* CSR6 promiscuous reception; mask interrupts and use polling first. */
 active=1;
 /* CSR5 is write-one-to-clear. Keep interrupts masked during polling. */
 (void)read32(R5,&csr5);(void)read32(R7,&csr7);
 pnirq_log("PRESTART",csr5,csr7);
 write32(R7,0);write32(R5,0x1ffffUL);fence();
 (void)read32(R5,&csr5);(void)read32(R7,&csr7);
 pnirq_log("CLEARED",csr5,csr7);
 write32(R6,RXSTART|TXSTART|RX_PROMISC);fence();
 (void)read32(R5,&csr5);(void)read32(R7,&csr7);pnirq_log("ENGINE",csr5,csr7);
 /* Stage65 keeps RX/TX engines running. Do not consume a test frame
  * or halt DMA before generic Init/Open and LAN RPCs can arrive. */
 write32(R2,0);fence();
 (void)read32(R5,&csr5);(void)read32(R7,&csr7);
 pnirq_log("S65LIVE",csr5,csr7);
 { U32 sia=0;
   if(!read32(0x60UL,&sia))(pn_debug ? Printf("DD_DEC S65: CSR12 SIA status=%x\n",(unsigned)sia) : 0);
   if(!read32(R13,&sia))(pn_debug ? Printf("DD_DEC S65: CSR13 SIA connectivity=%x\n",(unsigned)sia) : 0);
   if(!read32(R14,&sia))(pn_debug ? Printf("DD_DEC S65: CSR14 SIA transmit=%x\n",(unsigned)sia) : 0);
   if(!read32(R15,&sia))(pn_debug ? Printf("DD_DEC S65: CSR15 SIA general=%x\n",(unsigned)sia) : 0);
 }
 live=1;tx_busy=0;
 (pn_debug ? Printf("DD_DEC S65: LAN active TX idle RX armed device IRQ masked\n") : 0);
 pn106_map(task);
 return 0;
}

/* Stage 63: persistent, interrupt-free DC21040 packet transport.
 * Single-descriptor test rings. Calls serialized by the LAN RPC server;
 * Device IRQ remains masked. These functions are deliberately NOT exported as
 * IBM DDlan callbacks until the LIBLAND callback ABI is verified. */
int pn63_poll(void){
 U32 status;
 if(!live || !active) return -1;
 /* Do not call vm_read/vm_deallocate for every completed/idle TX.
  * CSR5 is needed only if the controller still owns the TX descriptor
  * (TU recovery, fatal DMA error).  Descriptor completion needs no CSR. */
 if(!tx_busy) return 0;
 cachein((void *)tx,16UL);
 status=tx[0];
 if(!(status&OWN)){
   tx_busy=0;tx_count++;
   if(status&0x8000UL) (pn_debug ? Printf("DD_DEC S63: TX error status=%x\n",(unsigned)status) : 0);
   return 0;
 }
 if(!read32(R5,&status)){
   if(status&0x4UL){write32(R5,0x4UL);write32(R1,0);}
   if(status&0x2000UL){(pn_debug ? Printf("DD_DEC S63: fatal DMA bus error=%x\n",(unsigned)status) : 0);return -2;}
 }
 return 0;
}
int pn63_write(const void *packet,U32 length){
 unsigned char *dest=(unsigned char *)txbuf.cpu;
 const unsigned char *source=(const unsigned char *)packet;
 U32 i;
 if(!packet || length<14UL || length>1514UL) return -3;
 if(pn63_poll()) return -4;
 if(tx_busy) return -5;
 for(i=0;i<length;i++)dest[i]=source[i];
 if(length<60UL){for(i=length;i<60UL;i++)dest[i]=0;length=60UL;}
 cacheout((void *)dest,length);
 tx[0]=0;
 tx[1]=length|TXFIRST|TXLAST|TXINT|TXEND;
 tx[2]=txbuf.bus;tx[3]=0;
 cacheout((void *)tx,16UL);
 tx[0]=OWN;cacheout((void *)tx,16UL);fence();
 tx_busy=1;
 write32(R5,0x4UL);write32(R1,0);fence();
 return 0;
}
int pn63_read(void *out,U32 capacity,U32 *actual){
 U32 st,n,i;
 unsigned char *dst=(unsigned char *)out;
 unsigned char *src;
 volatile U32 *d;
 if(actual)*actual=0;
 if(!out||!actual||capacity==0UL) return -3;
 /* Stage98: RX and TX run on different threads.  Never invoke the TX
  * descriptor poll/CSR5 service from the RX worker.  The TX RPC path
  * retains its established pn63_poll() call unchanged. */
 if(!live || !active) return -4;
 d=rx_desc(rx_next);src=rx_data(rx_next);
 cachein((void *)d,16UL);st=d[0];
 if(st&OWN) return 1; /* no packet yet */
 /* Tulip RX status contains frame length including 4-byte FCS. */
 n=(st>>16)&0x3fffUL;
 if(n>=4UL)n-=4UL;else n=0UL;
 if((st&0x8000UL)||(st&0x300UL)!=0x300UL||n<14UL||n>1514UL){rx_drops++;n=0;}
 if(n>capacity){rx_drops++;n=0;}
 if(n){cachein((void *)src,n);for(i=0;i<n;i++)dst[i]=src[i];*actual=n;rx_count++;}
 /* The CPU never changes chain pointers after initialization.
  * Return only the completed descriptor; adjacent lines are independent. */
 d[0]=OWN;cacheout((void *)d,16UL);
 rx_next=(rx_next+1UL)%RX_SLOTS;
 write32(R2,0);fence();
 return n?0:-5;
}
int pn63_ready(void){return live?1:0;}

/* Stage 66 IRQ controller operations. Only the IBM interrupt-delivery
 * thread may call pn66_irq_drain(); never call from a hard IRQ context.
 * Attach CSR7 last after kernel registration succeeds. */
int pn66_irq_mask(void){
 if(!mapped)return -1;
 write32(R7,0UL);fence();return 0;
}
int pn66_irq_enable(void){
 if(!mapped||!live)return -1;
 /* Stage103: RI/RU and summaries only. No CSR5 clear on rearm,
  * no CSR readback. TX path is unchanged; no TX IRQ requested. */
 write32(R7,0x180c0UL);fence();return 0;
}
int pn66_irq_snapshot(unsigned long *status){
 if(!mapped || !status)return -1;
 return read32(R5,status);
}
int pn66_irq_ack(unsigned long causes){
 if(!mapped)return -1;
 /* Only documented W1C sources, never process-state fields. */
 write32(R5,causes&0x1ffffUL);fence();return 0;
}

/* Stage105 read-only snapshot: direct loads from the SAME mapped address
 * as IBM foo_vmRegRead32/Write32 (LIBDDPIO +0x1580 and +0x1a28).
 * No vm_read, vm_deallocate, W1C or RX descriptor ownership changes.
 * Only invalidate the RX descriptor when no ISR entry was observed. */
int pn105_snapshot(U32 *csr5,U32 *csr7,U32 *rxstatus,int sample_rx){
 U32 a5,a7;
 if(!live || !mapped || !rx)return -1;
 a5=foo_pioProcVirtAddr(pio,R5);
 a7=foo_pioProcVirtAddr(pio,R7);
 if(!a5 || !a7 || ((a5|a7)&3UL))return -2;
 fence();
 *csr5=*(volatile U32 *)a5;
 *csr7=*(volatile U32 *)a7;
 fence();
 *rxstatus=0xffffffffUL;
 if(sample_rx){cachein((void *)rx,16UL);*rxstatus=rx[0];} /* slot 0 */
 return 0;
}
