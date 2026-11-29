/* IBM OS/2 PPC personality-neutral native startup. C89. */
#ifndef PNCRT_H
#define PNCRT_H
typedef unsigned long PNWORD;
typedef int (*PNHOOK)(PNWORD,PNWORD);
typedef struct pnvec {
    void (*create)(void);
    void (*exit)(void);
    void (*getid)(void);
    void (*getstack)(void);
    void (*getsize)(void);
    void (*atexit)(void);
    void (*entry)(int,char **,char **);
} PNVEC;
extern const PNVEC pnvec;
void pn_native_start(PNWORD *initial);
void pn_gomain(int argc,char **argv,char **envp);
void pn_stack(int argc,char **argv,char **envp,PNWORD sp,
              void (*entry)(int,char **,char **));
#endif
