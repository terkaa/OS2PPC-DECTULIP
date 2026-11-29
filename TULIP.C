/* DEC DC21040 Tulip 10 Mbit/s controller, Stage 26 hardware engine.
 * Source-level hardware implementation, NOT an OS/2 HRM/PCI API adapter.
 * Requires correct PCI BAR, IRQ 9, physical DMA address translation and
 * PowerPC endian/coherency handling supplied by platform callbacks.
 * DO NOT call tul_start until the platform layer is verified.
 *
 * CSR offsets and descriptor scheme: DEC 21040 databook and Linux Tulip.
 * This module deliberately contains no PCI config writes or unsafe inl/outl.
 */
#include "TULIP.H"

#define CSR0  0x00U
#define CSR1  0x08U
#define CSR2  0x10U
#define CSR3  0x18U
#define CSR4  0x20U
#define CSR5  0x28U
#define CSR6  0x30U
#define CSR7  0x38U
#define CSR0_SWR 0x00000001U
#define CSR6_SR  0x00000002U
#define CSR6_ST  0x00002000U
#define CSR5_TI  0x00000001U
#define CSR5_TU  0x00000004U
#define CSR5_RI  0x00000040U
#define CSR5_RU  0x00000080U
#define CSR5_NIS 0x00010000U
#define CSR5_AIS 0x00008000U
#define CSR7_MASK (CSR5_NIS | CSR5_AIS | CSR5_TI | CSR5_TU | CSR5_RI | CSR5_RU)
#define DES_OWN 0x80000000U
#define RX_EOR  0x02000000U
#define TX_EOR  0x02000000U
#define TX_FS   0x20000000U
#define TX_LS   0x40000000U
#define TX_IC   0x80000000U
#define RX_ERR  0x00008000U
#define RX_LEN_SHIFT 16U
#define RX_LEN_MASK  0x3FFFU
#define RX_SIZE  (TUL_U32)(sizeof(TUL_DESC) * TUL_RX_COUNT)
#define TX_SIZE  (TUL_U32)(sizeof(TUL_DESC) * TUL_TX_COUNT)

static void tul_copy(void *to, const void *from, unsigned int count)
{
    TUL_U8 *d=(TUL_U8 *)to;
    const TUL_U8 *s=(const TUL_U8 *)from;
    while (count--) *d++=*s++;
}
static void tul_zero(void *to, TUL_U32 count)
{
    TUL_U8 *d=(TUL_U8 *)to;
    while(count--) *d++=0;
}
static TUL_U32 rd(TUL_DEV *d, TUL_U32 reg)
{
    return d->ops.reg_read(d->ops.cookie,reg);
}
static void wr(TUL_DEV *d, TUL_U32 reg, TUL_U32 value)
{
    d->ops.reg_write(d->ops.cookie,reg,value);
}
static void sync_dev(TUL_DEV *d, void *p, TUL_U32 n)
{
    d->ops.dma_sync_device(d->ops.cookie,p,n);
    d->ops.barrier(d->ops.cookie);
}
static void sync_cpu(TUL_DEV *d, void *p, TUL_U32 n)
{
    d->ops.dma_sync_cpu(d->ops.cookie,p,n);
    d->ops.barrier(d->ops.cookie);
}
static int alloc(TUL_DEV *d,TUL_U32 size,void **ptr,TUL_U32 *bus)
{
    *ptr=0;
    *bus=0;
    if (d->ops.dma_alloc(d->ops.cookie,size,32U,ptr,bus)) return -1;
    if (!*ptr || !*bus || ((*bus)&15U)) return -1;
    tul_zero(*ptr,size);
    return 0;
}
static void cleanup(TUL_DEV *d)
{
    unsigned int i;
    for(i=0;i<TUL_RX_COUNT;i++) {
        if(d->rx_data[i]) d->ops.dma_free(d->ops.cookie,d->rx_data[i],TUL_BUF_SIZE);
        d->rx_data[i]=0;
    }
    for(i=0;i<TUL_TX_COUNT;i++) {
        if(d->tx_data[i]) d->ops.dma_free(d->ops.cookie,d->tx_data[i],TUL_BUF_SIZE);
        d->tx_data[i]=0;
    }
    if(d->rx) d->ops.dma_free(d->ops.cookie,(void *)d->rx,RX_SIZE);
    if(d->tx) d->ops.dma_free(d->ops.cookie,(void *)d->tx,TX_SIZE);
    d->rx=0; d->tx=0;
}
int tul_init(TUL_DEV *d,const TUL_OPS *ops)
{
    unsigned int i;
    void *ptr;
    if(!d || !ops || !ops->reg_read || !ops->reg_write ||
       !ops->dma_alloc || !ops->dma_free || !ops->dma_sync_device ||
       !ops->dma_sync_cpu || !ops->barrier || !ops->pci_busmaster || !ops->irq_attach ||
       !ops->irq_detach || !ops->rx_frame) return -1;
    tul_zero(d,(TUL_U32)sizeof(*d));
    d->ops=*ops;
    ptr=0;
    if(alloc(d,RX_SIZE,&ptr,&d->rx_bus)) goto fail;
    d->rx=(TUL_DESC *)ptr;
    ptr=0;
    if(alloc(d,TX_SIZE,&ptr,&d->tx_bus)) goto fail;
    d->tx=(TUL_DESC *)ptr;
    for(i=0;i<TUL_RX_COUNT;i++) {
        ptr=0;
        if(alloc(d,TUL_BUF_SIZE,&ptr,&d->rx_data_bus[i])) goto fail;
        d->rx_data[i]=(TUL_U8 *)ptr;
    }
    for(i=0;i<TUL_TX_COUNT;i++) {
        ptr=0;
        if(alloc(d,TUL_BUF_SIZE,&ptr,&d->tx_data_bus[i])) goto fail;
        d->tx_data[i]=(TUL_U8 *)ptr;
    }
    for(i=0;i<TUL_RX_COUNT;i++) {
        d->rx[i].buffer1=d->rx_data_bus[i];
        d->rx[i].buffer2=0;
        d->rx[i].control=TUL_BUF_SIZE | ((i==TUL_RX_COUNT-1)?RX_EOR:0);
        d->rx[i].status=DES_OWN;
    }
    for(i=0;i<TUL_TX_COUNT;i++) {
        d->tx[i].buffer1=d->tx_data_bus[i];
        d->tx[i].buffer2=0;
        d->tx[i].control=(i==TUL_TX_COUNT-1)?TX_EOR:0;
        d->tx[i].status=0;
    }
    sync_dev(d,(void *)d->rx,RX_SIZE);
    sync_dev(d,(void *)d->tx,TX_SIZE);
    return 0;
fail:
    /* Unlike an actual device reset, this path only frees allocated memory. */
    cleanup(d);
    return -2;
}
/* Bring-up order: all DMA buffers are created/synchronised in tul_init;
 * attach IRQ BEFORE enabling card interrupts and enable PCI bus mastering
 * ONLY after the valid DMA descriptor bus addresses exist. */
int tul_start(TUL_DEV *d)
{
    unsigned int spin;
    if(!d || !d->rx || !d->tx || d->running) return -1;
    if(d->ops.irq_attach(d->ops.cookie,TUL_IRQ_EXPECTED,tul_irq,d)) return -2;
    d->irq_registered=1;
    /* Device interrupts remain masked until PCI mastering is authorized. */
    wr(d,CSR7,0);
    wr(d,CSR6,0);
    wr(d,CSR0,CSR0_SWR);
    for(spin=0;spin<100000U;spin++) {
        if(!(rd(d,CSR0)&CSR0_SWR)) break;
    }
    if(spin==100000U) { tul_stop(d); return -3; }
    wr(d,CSR3,d->rx_bus);
    wr(d,CSR4,d->tx_bus);
    d->ops.barrier(d->ops.cookie);
    if(d->ops.pci_busmaster(d->ops.cookie,1)) {
        tul_stop(d);
        return -4;
    }
    d->busmaster_enabled=1;
    wr(d,CSR5,CSR7_MASK);
    d->running=1;
    wr(d,CSR7,CSR7_MASK);
    wr(d,CSR6,CSR6_SR|CSR6_ST);
    wr(d,CSR2,0);
    return 0;
}
static void reclaim_tx(TUL_DEV *d)
{
    unsigned int n;
    for(n=0;n<TUL_TX_COUNT;n++) {
        TUL_DESC *p=&d->tx[d->tx_reclaim];
        sync_cpu(d,(void *)p,(TUL_U32)sizeof(*p));
        if(p->status & DES_OWN) break;
        if(!(p->control & TX_FS)) break;
        if(p->status & 0x00008000U) d->errors++;
        else d->tx_packets++;
        p->control=(d->tx_reclaim==TUL_TX_COUNT-1)?TX_EOR:0;
        d->tx_reclaim=(d->tx_reclaim+1)%TUL_TX_COUNT;
    }
}
static void drain_rx(TUL_DEV *d)
{
    unsigned int count;
    for(count=0;count<TUL_RX_COUNT;count++) {
        TUL_DESC *p=&d->rx[d->rx_next];
        TUL_U32 length,status;
        sync_cpu(d,(void *)p,(TUL_U32)sizeof(*p));
        status=p->status;
        if(status & DES_OWN) break;
        length=(status>>RX_LEN_SHIFT)&RX_LEN_MASK;
        /* FCS is included in 21040 DMA receive frame length. */
        if((status&RX_ERR) || length<4U || length>TUL_BUF_SIZE) d->errors++;
        else {
            sync_cpu(d,d->rx_data[d->rx_next],length);
            d->ops.rx_frame(d->ops.cookie,d->rx_data[d->rx_next],(unsigned int)(length-4U));
            d->rx_packets++;
        }
        p->status=DES_OWN;
        sync_dev(d,(void *)p,(TUL_U32)sizeof(*p));
        d->rx_next=(d->rx_next+1)%TUL_RX_COUNT;
    }
}
void tul_irq(void *argument)
{
    TUL_DEV *d=(TUL_DEV *)argument;
    TUL_U32 status;
    unsigned int pass;
    if(!d || !d->running) return;
    for(pass=0;pass<8U;pass++) {
        status=rd(d,CSR5)&CSR7_MASK;
        if(!status) break;
        wr(d,CSR5,status);
        d->interrupts++;
        if(status&(CSR5_RI|CSR5_RU)) drain_rx(d);
        if(status&(CSR5_TI|CSR5_TU)) reclaim_tx(d);
        if(status&CSR5_RU) wr(d,CSR2,0);
    }
}
int tul_transmit(TUL_DEV *d,const void *data,unsigned int length)
{
    TUL_DESC *p;
    unsigned int n;
    if(!d || !d->running || !data || length<14U || length>TUL_BUF_SIZE) return -1;
    n=d->tx_next;
    p=&d->tx[n];
    sync_cpu(d,(void *)p,(TUL_U32)sizeof(*p));
    if((p->status&DES_OWN) || (p->control&TX_FS)) return -2;
    tul_copy(d->tx_data[n],data,length);
    sync_dev(d,d->tx_data[n],(TUL_U32)length);
    p->control=(TUL_U32)length|TX_FS|TX_LS|TX_IC|
               ((n==TUL_TX_COUNT-1)?TX_EOR:0);
    p->status=DES_OWN;
    sync_dev(d,(void *)p,(TUL_U32)sizeof(*p));
    d->tx_next=(n+1)%TUL_TX_COUNT;
    wr(d,CSR1,0);
    return 0;
}
void tul_stop(TUL_DEV *d)
{
    if(!d || !d->ops.reg_write) return;
    wr(d,CSR7,0);
    wr(d,CSR6,0);
    d->running=0;
    if(d->busmaster_enabled) {
        (void)d->ops.pci_busmaster(d->ops.cookie,0);
        d->busmaster_enabled=0;
    }
    if(d->irq_registered) {
        d->ops.irq_detach(d->ops.cookie,TUL_IRQ_EXPECTED);
        d->irq_registered=0;
    }
}
void tul_destroy(TUL_DEV *d)
{
    if(!d) return;
    if(d->irq_registered || d->running || d->busmaster_enabled) tul_stop(d);
    if(d->ops.dma_free) cleanup(d);
}
const char *tul_stage(void)
{
    return "DC21040 DMA/IRQ activation logic linked; IBM bindings required";
}
