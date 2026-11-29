# MetaWare ASPPC comments use # or !, not semicolon
        .text
        .globl pci_eieio
pci_eieio:
        eieio
        blr
