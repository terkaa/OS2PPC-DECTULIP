/* Stage 17: DD_ET3.DYN gomain() reconstruction.
 * Original sequence: libc_init, libc_init_routine, lock PN_ThreadBeginLock,
 * iterate PN_ArrayIndex pairs in PN_ThreadBeginArray, unlock, main,
 * cthread_exit. The per-entry workspace is allocated on the thread stack
 * by pn_begin_call() (PNBEGIN.S), not on a static buffer.
 */
#include "PNCRT.H"
typedef struct { void (*function)(void *); PNWORD size; } PNBEGENT;
extern void libc_init(PNWORD, PNWORD);
extern void cthread_exit(PNWORD);
extern PNHOOK libc_init_routine;
extern unsigned char PN_ThreadBeginLock[16];
extern PNWORD PN_ArrayIndex;
extern PNBEGENT PN_ThreadBeginArray[128];
extern void mutex_lock_solid(void *);
extern void mutex_unlock_solid(void *);
extern void pn_begin_call(void (*)(void *), PNWORD);
extern int main(int, char **, char **);
void pn_gomain(int argc, char **argv, char **envp)
{
    PNWORD i, count;
    int rc = 1;
    libc_init(0, 0);
    if (libc_init_routine) rc = (*libc_init_routine)(0, 0);
    if (rc == 1) {
        mutex_lock_solid(PN_ThreadBeginLock);
        count = PN_ArrayIndex;
        /* The original 1024-byte array has 128 x 8-byte entries.
         * Refuse overflow rather than invoking arbitrary addresses.
         */
        if (count > 128UL) {
            mutex_unlock_solid(PN_ThreadBeginLock);
            cthread_exit((PNWORD)1);
            return;
        }
        for (i = 0; i < count; ++i) {
            if (PN_ThreadBeginArray[i].function)
                pn_begin_call(PN_ThreadBeginArray[i].function,
                              PN_ThreadBeginArray[i].size);
        }
        mutex_unlock_solid(PN_ThreadBeginLock);
        rc = main(argc, argv, envp);
    } else {
        rc = 1;
    }
    cthread_exit((PNWORD)rc);
}
