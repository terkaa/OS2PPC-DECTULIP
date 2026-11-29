#ifndef PN54_H
#define PN54_H
int pn54_run(unsigned long task,unsigned long map_port);
void pn54_sync(void);
int pn63_poll(void);
int pn63_write(const void *packet,unsigned long length);
int pn63_read(void *packet,unsigned long capacity,unsigned long *actual);
int pn63_ready(void);
int pn65_get_mac(unsigned char *out);
int pn66_irq_mask(void);
int pn66_irq_enable(void);
int pn66_irq_snapshot(unsigned long *status);
int pn66_irq_ack(unsigned long causes);
int pn105_snapshot(unsigned long *,unsigned long *,unsigned long *,int);
void pn106_pic_sample(unsigned long sample);
int pn112_boot_route_irq9(unsigned long irq);
int pn108_route_irq9(unsigned long irq);
#endif
