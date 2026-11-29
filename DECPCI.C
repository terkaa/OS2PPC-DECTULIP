/* DEC 21040 PCI configuration scanner; IBM PowerStack/OS2 PPC.
 * PCI Mechanism #1 from the uploaded IBM MK_TEST.PPC disassembly.
 * No BAR sizing writes, controller reset, interrupts or DMA.
 * Requires a privileged, serialized PCI configuration access context.
 */
#include "DECPCI.H"
extern U32 inl(U32 port);
extern void outl(U32 port, U32 value);
extern void pci_eieio(void);
#define ADDRPORT 0xCF8U
#define DATAPORT 0xCFCU
#define ENABLE   0x80000000U
#define VENDOR   0x1011U
#define DEVICE   0x0002U

static U32 readcfg(U32 addr, U32 reg)
{
    U32 value;
    outl(ADDRPORT, addr | (reg & 0xFCU));
    pci_eieio();
    value = inl(DATAPORT);
    pci_eieio();
    return value;
}
static int matches(U32 id)
{
    return ((id & 65535U) == VENDOR && ((id >> 16) & 65535U) == DEVICE);
}
static void collect(DECINFO *item, U32 address, U32 id)
{
    item->bus = (address >> 16) & 255U;
    item->slot = (address >> 11) & 31U;
    item->function = (address >> 8) & 7U;
    item->id = id;
    item->cmdstat = readcfg(address, 0x04U);
    item->classrev = readcfg(address, 0x08U);
    item->hdr = readcfg(address, 0x0CU);
    item->bar0 = readcfg(address, 0x10U);
    item->bar1 = readcfg(address, 0x14U);
    item->irq = readcfg(address, 0x3CU);
}
int dec_scan(DECINFO *items, unsigned int capacity)
{
    U32 oldaddr, addr, id, hdr, slot, fn;
    unsigned int found = 0;
    oldaddr = inl(ADDRPORT);
    pci_eieio();
    for (slot = 0; slot < 32U; ++slot) {
        addr = ENABLE | (slot << 11); /* bus zero */
        id = readcfg(addr, 0U);
        if (id == 0xFFFFFFFFU || (id & 65535U) == 65535U)
            continue;
        if (matches(id)) {
            if (items != 0 && found < capacity)
                collect(&items[found], addr, id);
            ++found;
        }
        hdr = readcfg(addr, 0x0CU);
        if (((hdr >> 16) & 0x80U) == 0U)
            continue;
        for (fn = 1; fn < 8U; ++fn) {
            U32 faddr = addr | (fn << 8);
            id = readcfg(faddr, 0U);
            if (matches(id)) {
                if (items != 0 && found < capacity)
                    collect(&items[found], faddr, id);
                ++found;
            }
        }
    }
    outl(ADDRPORT, oldaddr);
    pci_eieio();
    return (int)found;
}
