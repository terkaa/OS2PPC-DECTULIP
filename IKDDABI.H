#ifndef IKDDABI_H
#define IKDDABI_H
/* Reconstructed from MK_TEST.PPC and DD_IDE.SO; NOT IBM SDK declarations.
 * Pointer/word ABI: 32-bit little-endian PowerPC.
 */
typedef unsigned int IK_U32;
typedef struct {
 IK_U32 bytes;            /* +0 */
 IK_U32 construct;        /* +4 */
 IK_U32 destruct;         /* +8 */
 IK_U32 initialize;       /* +12 */
 IK_U32 unknown_10;       /* +16 */
 IK_U32 unknown_14;       /* +20 */
 IK_U32 unknown_18;       /* +24 */
 IK_U32 interrupt;        /* +28 */
 IK_U32 connect_client;   /* +32 */
 IK_U32 disconnect_client;/* +36 */
 IK_U32 quiesce;          /* +40 */
 IK_U32 unknown_2c;       /* +44 */
 IK_U32 unknown_30;       /* +48 */
 IK_U32 other[7];         /* +52..+79 */
} IK_CB80;
/* Raw machine-register arguments recovered from call sites. */
typedef IK_U32 (*IK_CONSTRUCT)(IK_U32,IK_U32,IK_U32,IK_U32,
                               IK_U32,IK_U32,IK_U32,IK_U32);
typedef int (*IK_DESTRUCT)(IK_U32 private_context);
typedef int (*IK_INITIALIZE)(IK_U32 private_context,IK_U32,IK_U32,IK_U32);
typedef int (*IK_INTERRUPT)(IK_U32 private_context, IK_U32 interrupt_id);
typedef int (*IK_CONNECT)(IK_U32 private_context,IK_U32,IK_U32,IK_U32,IK_U32,IK_U32);
typedef int (*IK_DISCONNECT)(IK_U32 private_context,IK_U32);
typedef int (*IK_QUIESCE)(IK_U32 private_context);
#endif
