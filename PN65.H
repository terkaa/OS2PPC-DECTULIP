#ifndef PN65_H
#define PN65_H
typedef unsigned long PN65_U32;
void pn65_init(PN65_U32 class_port,PN65_U32 receive_set);
int pn65_open(PN65_U32 port,PN65_U32 flags,PN65_U32 *reply);
int pn65_close(PN65_U32 port);
int pn65_dev_init(PN65_U32 port,PN65_U32 resource);
int pn65_dev_term(PN65_U32 port,PN65_U32 resource);
int pn65_start(void);
void pn65_lock(void);
void pn65_unlock(void);
int pn65_ready(void);
PN65_U32 pn65_client(void);
int pn65_set_receive(PN65_U32 opened,const PN65_U32 *port_word,
                     PN65_U32 words,const PN65_U32 *types,
                     PN65_U32 byte_count);
#endif
