# Entry receives original OS/2 PPC PN stack descriptor in r3.
# Preserve the original pointer and dispatch to C startup.
        .text
        .globl __start
        .globl pn_native_start
__start:
        b pn_native_start
