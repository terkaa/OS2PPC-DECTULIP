/* Stage 39 host-only IBM SCSI Mach call sequencing test. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
static int count=0, scenario=0, combos=0, maps=0;
unsigned long _mk_portspace_self_=5;
static void check(int value){if(!value)abort();}
int port_create_set(unsigned long s,unsigned long *out){check(s==5&&count++==0);*out=0x40;return scenario==1?0x11:0;}
int port_create(unsigned long s,unsigned long cls,unsigned long *out){check(s==5&&cls==0x11&&count++==1);*out=0x41;return 0;}
int port_insert_right(unsigned long s,unsigned long *ref,unsigned long value,unsigned long type){check(s==5&&ref&&*ref==0x41&&value==0x41&&type==20&&count++==2);return scenario==2?0x11:0;}
int port_move_member(unsigned long s,unsigned long port,unsigned long set){check(s==5&&port==0x41&&set==0x40&&count++==3);return scenario==3?0x11:0;}
int Printf(const char *fmt,...){(void)fmt;return 0;}
unsigned long task_self(void){return 8;}
int HRM_ComboFindAndAddInst(const char *r,const char *p,const void *req,unsigned long *rport,void **instance){
const unsigned long *v=(const unsigned long *)req;
check(!strcmp(r,"HRM_ROOT")&&!strcmp(p,"pci1/21011:1")&&v[0]==4&&v[2]==0x41);
combos++;*rport=0;*instance=0;return 1;
}
int HRM_ObjectIOAddress(void *desc,unsigned long task,unsigned long z,unsigned long mode,void **out){(void)desc;(void)task;(void)z;(void)mode;(void)out;maps++;return -1;}
extern void pn37_pio_probe(unsigned long,unsigned long,const char *);
int main(void){int i; for(i=0;i<4;i++){
scenario=i;count=0;combos=0;maps=0;pn37_pio_probe(0x11,0x1c,"dec0");
check(count==(i==1?1:i==2?3:4));check(combos==(i==0?1:0));check(maps==0);
}puts("TEST39 PASS");return 0;}
