#ifndef PNPIO_H
#define PNPIO_H
void pn37_pio_probe(unsigned long rpc_class,unsigned long port_set,const char *instance_name);
int pn37_request_instance(void);
int pn37_port_in_set(unsigned long port_set,unsigned long port);
#endif
