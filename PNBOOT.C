/* Stage 15: native executable startup derived from DD_ET3.DYN.
 * Unlike Stage 14, the seven-address vector is LOCAL .data, not
 * supplied by the loader. No PCI I/O or driver registration here.
 */
#include "PNCRT.H"
extern int pn_stub_create(void), pn_stub_getid(void), pn_stub_atexit(void);
extern void pn_stub_exit(void);
extern PNWORD pn_stub_getstack(void), pn_stub_getsize(void);
extern void CslThreadCreateInit(PNWORD);
extern void CslThreadExitInit(PNWORD);
extern void CslThreadGetIdInit(PNWORD);
extern void CslThreadGetStackInit(PNWORD);
extern void CslThreadGetStackSizeInit(PNWORD);
extern void CslThreadAtExitInit(PNWORD);
extern void mk_init(PNWORD, PNWORD);
extern void pns_init(PNWORD, PNWORD);
extern PNWORD cthread_init(PNWORD, PNWORD);
extern PNWORD cthread_stack_size;
/* DD_ET3.__start clears the cthread exit hook and installs envp. */
extern PNHOOK _cthread_exit_routine;
extern char **environ;

/* Map the seven values from DD_ET3.DYN .data at 0x020171C8. */
const PNVEC pnvec = {
  (void (*)(void))pn_stub_create,
  (void (*)(void))pn_stub_exit,
  (void (*)(void))pn_stub_getid,
  (void (*)(void))pn_stub_getstack,
  (void (*)(void))pn_stub_getsize,
  (void (*)(void))pn_stub_atexit,
  pn_gomain
};

/* These zero-initialized hooks are present in the original executable. */
PNHOOK server_init_routine = 0;
PNHOOK pnlib_init_routine = 0;

void pn_native_start(PNWORD *initial)
{
    int argc;
    char **argv;
    char **envp;
    PNWORD stack;
    if (!initial) return;
    argc = (int)initial[0];
    argv = (char **)(initial + 1);
    envp = argv + argc + 1;
    _cthread_exit_routine = 0;
    environ = envp;
    CslThreadCreateInit((PNWORD)pnvec.create);
    CslThreadExitInit((PNWORD)pnvec.exit);
    CslThreadGetIdInit((PNWORD)pnvec.getid);
    CslThreadGetStackInit((PNWORD)pnvec.getstack);
    CslThreadGetStackSizeInit((PNWORD)pnvec.getsize);
    CslThreadAtExitInit((PNWORD)pnvec.atexit);
    mk_init(0,0);
    if (server_init_routine) (*server_init_routine)(0,0);
    pns_init(0,0);
    stack = cthread_init((PNWORD)pnlib_init_routine,cthread_stack_size);
    pn_stack(argc,argv,envp,stack,pnvec.entry);
}
