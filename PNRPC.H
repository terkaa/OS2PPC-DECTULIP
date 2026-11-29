#ifndef PN_RPC24_H
#define PN_RPC24_H
/* OS/2 PowerPC native personality-neutral driver registration smoke test.
 * Four RPC service init signatures and demux ABI recovered from DD_ET3.DYN.
 * No DEC hardware functionality is implemented in this stage. */
typedef unsigned long PN24_U32;
typedef int (*PN24_DEMUX)(void *, void *, PN24_U32, PN24_U32);
int pn24_register(PN24_U32 *max_msg, PN24_U32 *rpc_port);
int pn24_demux(void *, void *, PN24_U32, PN24_U32);
int pn24_ready(const char *stage, PN24_U32 rpc_port, PN24_U32 *receive_port);
int pn24_serve(PN24_U32 max_msg, PN24_U32 receive_port);
#endif
