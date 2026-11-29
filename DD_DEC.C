/* Kernel-context library entry. Not an IBM driver loader callback. */
#include "DECPCI.H"
extern int _kprintf(const char *fmt, ...);
int dec_probe_run(void)
{
    DECINFO found[4];
    int n, i, limit;
    _kprintf("DD_DEC: scan bus 0 for DEC 1011:0002\n");
    n = dec_scan(found, 4U);
    limit = n < 4 ? n : 4;
    for (i = 0; i < limit; ++i) {
        DECINFO *p = &found[i];
        _kprintf("DD_DEC: bus=%u slot=%u fn=%u id=%08x\n",
                 p->bus, p->slot, p->function, p->id);
        _kprintf("DD_DEC: classrev=%08x cmdstat=%08x\n",
                 p->classrev, p->cmdstat);
        _kprintf("DD_DEC: BAR0=%08x BAR1=%08x IRQ=%08x\n",
                 p->bar0, p->bar1, p->irq);
    }
    _kprintf("DD_DEC: matches=%d (max 4 shown)\n", n);
    return n;
}
