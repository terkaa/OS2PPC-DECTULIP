/* Stage 9: kernel-callsite-matched callback prototypes.
 * Safe ABI laboratory callbacks. Not registered, no PCI I/O in callback.
 * Construct's eighth argument is used as an output pointer by IBM IDE;
 * its meaning is NOT fully established. Do not write to it here.
 */
#include "IKDDABI.H"
extern int dec_probe_run(void);
static IK_U32 dec_context[8];
static unsigned int call_count;
IK_U32 dec_construct(IK_U32 a,IK_U32 b,IK_U32 c,IK_U32 d,
                     IK_U32 e,IK_U32 f,IK_U32 g,IK_U32 h)
{
 (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;
 ++call_count;
 return (IK_U32)(unsigned long)dec_context;
}
int dec_destruct(IK_U32 context) { (void)context; return 0; }
int dec_initialize(IK_U32 context,IK_U32 b,IK_U32 c,IK_U32 d)
{ (void)context;(void)b;(void)c;(void)d; return 0; }
int dec_intr(IK_U32 context,IK_U32 irq)
{ (void)context;(void)irq; return 0; }
int dec_connect_client(IK_U32 context,IK_U32 b,IK_U32 c,
                       IK_U32 d,IK_U32 e,IK_U32 f)
{ (void)context;(void)b;(void)c;(void)d;(void)e;(void)f; return 0; }
int dec_disconnect_client(IK_U32 context,IK_U32 b)
{ (void)context;(void)b; return 0; }
int dec_quiesce(IK_U32 context) { (void)context; return 0; }
/* Explicit entry; only call from privileged kernel context with exclusive
 * access to PCI CONFIG_ADDRESS (0xCF8) and CONFIG_DATA (0xCFC).
 */
int dec_probe_manual(void) { return dec_probe_run(); }
