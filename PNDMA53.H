#ifndef PNDMA53_H
#define PNDMA53_H
/* OS/2 PowerPC: wired DMA memory contract. Values are 32-bit. */
typedef unsigned long D53_U32;
typedef struct {
    void *cpu;
    D53_U32 length;
    D53_U32 bus;
    D53_U32 wirelist[100];
    D53_U32 wirecount;
    D53_U32 wireinfo;
    unsigned int allocated;
    unsigned int wired;
    void *raw;
    D53_U32 vmport;
    unsigned int heap;
    D53_U32 wireport;
    D53_U32 physport;
} D53_BLOCK;
/* All calls return nonzero on failure and never invent bus addresses. */
void d53_vmport(D53_U32 port);
int d53_alloc(D53_BLOCK *b,D53_U32 bytes,D53_U32 alignment);
void d53_free(D53_BLOCK *b);
int d53_check(D53_BLOCK *b);
#endif
