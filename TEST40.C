/* Host-only call/branch test. Not an IBM PPC ABI validation. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
static int count=0, scenario=0, combos=0, maps=0;
static unsigned long root[20], bar[16], *children[1], ctx[12];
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
 combos++;*rport=0;
 if(scenario==0){*instance=0;return 1;}
 memset(root,0,sizeof(root));memset(bar,0,sizeof(bar));
 root[8]=11;root[15]=1;children[0]=bar;root[16]=(unsigned long)children;
 bar[8]=2;bar[11]=0x3efffe80UL;bar[12]=0x80;bar[13]=0x0f000000UL;
 *instance=root;return 0;
}
int HRM_ObjectIOAddress(void *desc,unsigned long task,unsigned long z,unsigned long mode,void **out){
 check(desc==bar&&task==8&&z==0&&mode==2);maps++;
 if(scenario==4){*out=0;return 5;}
 memset(ctx,0,sizeof(ctx));ctx[7]=0xdead0000UL;ctx[8]=0xdead0000UL;
 *out=ctx;return 0;
}
extern void pn37_pio_probe(unsigned long,unsigned long,const char *);
int main(void){int i;for(i=0;i<6;i++){
 scenario=i;count=0;combos=0;maps=0;pn37_pio_probe(0x11,0x1c,"dec0");
 check(count==(i==1?1:i==2?3:4));
 check(combos==((i==1||i==2||i==3)?0:1));
 check(maps==(i>=4?1:0));
 }puts("TEST40 PASS");return 0;}
