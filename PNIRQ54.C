/* IRQ9 diagnostic decoder for DEC21040 CSR5/CSR7.
 * Pre-acknowledgment CSR5 MUST be sampled; bits are write-one-to-clear.
 * This module does not pretend polling is a delivered Mach interrupt.
 */
#include "PNIRQ54.H"
extern int Printf(const char *,...);
extern int pn_debug;
#define TI 0x1UL
#define TPS 0x2UL
#define TU 0x4UL
#define TJT 0x8UL
#define UNF 0x20UL
#define RI 0x40UL
#define RU 0x80UL
#define RPS 0x100UL
#define RWT 0x200UL
#define ETI 0x400UL
#define GTE 0x800UL
#define FBE 0x2000UL
#define AIS 0x8000UL
#define NIS 0x10000UL
void pnirq_log(const char *point,unsigned long st,unsigned long mask)
{
 (pn_debug ? Printf("DD_DEC IRQ54: %s CSR5=%x CSR7=%x pending=%x enabled=%x\n",
       point,(unsigned int)st,(unsigned int)mask,
       (unsigned int)(st&0x1ffffUL),(unsigned int)(st&mask)) : 0);
 (pn_debug ? Printf("DD_DEC IRQ54: %s TI=%x TPS=%x TU=%x TJT=%x UNF=%x RI=%x RU=%x RPS=%x RWT=%x ETI=%x GTE=%x FBE=%x AIS=%x NIS=%x TS=%x RS=%x\n",
       point,(unsigned int)!!(st&TI),(unsigned int)!!(st&TPS),
       (unsigned int)!!(st&TU),(unsigned int)!!(st&TJT),
       (unsigned int)!!(st&UNF),(unsigned int)!!(st&RI),
       (unsigned int)!!(st&RU),(unsigned int)!!(st&RPS),
       (unsigned int)!!(st&RWT),(unsigned int)!!(st&ETI),
       (unsigned int)!!(st&GTE),(unsigned int)!!(st&FBE),
       (unsigned int)!!(st&AIS),(unsigned int)!!(st&NIS),
       (unsigned int)((st>>20)&7UL),(unsigned int)((st>>17)&7UL)) : 0);
}
