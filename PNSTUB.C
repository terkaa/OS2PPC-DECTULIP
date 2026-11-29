/* Stage 16: IBM DD_ET3.DYN native PN fallback callbacks.
 * Confirmed from PPC disassembly at 0x020003c0..0x02000474.
 * All but GetId call LIBCW abort(); GetId returns 0.
 * Returning -1 in Stage 15 was NOT the IBM behavior.
 * The aborting functions are intentionally not usable thread services: they
 * are failure traps for callbacks that should have been replaced at runtime.
 */
extern void abort(void);
int pn_stub_create(void) { abort(); return 0; }
void pn_stub_exit(void) { abort(); }
int pn_stub_getid(void) { return 0; }
unsigned long pn_stub_getstack(void) { abort(); return 0; }
unsigned long pn_stub_getsize(void) { abort(); return 0; }
int pn_stub_atexit(void) { abort(); return 0; }
