#ifndef DEC_TULIP_H
#define DEC_TULIP_H
/* DEC DC21040 engine. All DMA addresses must be *bus* addresses. */
typedef unsigned int TUL_U32;
typedef unsigned char TUL_U8;
#define TUL_RX_COUNT 4
#define TUL_TX_COUNT 4
#define TUL_BUF_SIZE 1536
#define TUL_IRQ_EXPECTED 9
#define TUL_VENDOR 0x1011U
#define TUL_DEVICE 0x0002U

typedef struct {
    volatile TUL_U32 status;
    volatile TUL_U32 control;
    volatile TUL_U32 buffer1;
    volatile TUL_U32 buffer2;
} TUL_DESC;

typedef struct {
    /* Verified PCI BAR mapping and OS/2 PPC driver-service functions
     * must supply ALL callbacks. No assumptions about physical mapping. */
    void *cookie;
    TUL_U32 (*reg_read)(void *, TUL_U32 csr_offset);
    void (*reg_write)(void *, TUL_U32 csr_offset, TUL_U32 value);
    /* DMA allocator returns CPU pointer + 32-bit bus-visible address.
     * Memory must be nonpageable/coherent and correctly aligned. */
    int (*dma_alloc)(void *, TUL_U32 size, TUL_U32 align,
                     void **cpu, TUL_U32 *bus);
    void (*dma_free)(void *, void *cpu, TUL_U32 size);
    void (*dma_sync_device)(void *, void *, TUL_U32);
    void (*dma_sync_cpu)(void *, void *, TUL_U32);
    void (*barrier)(void *);
    /* Registers the *actual* IRQ 9 handler before unmasking. */
    /* PCI command register: enable/disable bus mastering through HRM. */
    int (*pci_busmaster)(void *, int enabled);
    int (*irq_attach)(void *, unsigned int irq,
                      void (*handler)(void *), void *argument);
    void (*irq_detach)(void *, unsigned int irq);
    void (*rx_frame)(void *, const TUL_U8 *, unsigned int);
} TUL_OPS;

typedef struct {
    TUL_OPS ops;
    TUL_DESC *rx;
    TUL_DESC *tx;
    TUL_U8 *rx_data[TUL_RX_COUNT];
    TUL_U8 *tx_data[TUL_TX_COUNT];
    TUL_U32 rx_bus, tx_bus;
    TUL_U32 rx_data_bus[TUL_RX_COUNT];
    TUL_U32 tx_data_bus[TUL_TX_COUNT];
    unsigned int rx_next, tx_next, tx_reclaim;
    unsigned int irq_registered, running, busmaster_enabled;
    TUL_U32 interrupts, rx_packets, tx_packets, errors;
} TUL_DEV;

/* No hardware access until tul_init receives complete verified operations. */
int tul_init(TUL_DEV *, const TUL_OPS *);
int tul_start(TUL_DEV *);
void tul_irq(void *);
int tul_transmit(TUL_DEV *, const void *, unsigned int);
void tul_stop(TUL_DEV *);
void tul_destroy(TUL_DEV *);
const char *tul_stage(void);
#endif
