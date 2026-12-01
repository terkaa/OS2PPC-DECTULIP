# OS2PPC-DECTULIP

DEC21040 Tulip 10BASE-T Ethernet driver for IBM OS/2 Warp PowerPC on Motorola PowerStack (Blackhawk).

## Current version: DEC114 (experimental)

- Interrupt-driven RX on IRQ9; two RX descriptors and one TX descriptor.
- Both RX descriptors and their buffers fit within the existing DMA pages; no additional DMA allocations.
- RX worker drains up to four completions per interrupt and returns descriptor ownership before the receive callback.
- With `-d`, S114 reports drained counts and raw read-to-clear CSR8 diagnostics.
- Four wired 4 KiB DMA pages.
- PIRQ A is routed from IRQ10 to IRQ9 during driver initialization, before HRM interrupt-handler registration. Other PIRQ routes are preserved.
- Device interrupts remain masked until TCPSTACK registers its receive callback. The RX worker verifies routing without writing the bridge.
- Silent by default; `-d` enables diagnostics.

DEC114 is based directly on DEC112, not DEC113. DEC114 has not been independently verified on the PowerStack for this release. See [READ114.TXT](READ114.TXT) for details. The previous [DEC112 baseline](https://github.com/terkaa/OS2PPC-DECTULIP/tree/8f2ea588825776b25650670ca95e316420cf17da) was tested successfully on the PowerStack with XK47FOC and remains the fallback. Long-term stability has not yet been established. DEC113 used eight RX descriptors but did not demonstrate a throughput improvement and is retained in Git history as an experimental version. A kernel virtual-memory assertion occurred during DEC113 testing; its root cause has not been established.

## Build

Use the MetaWare PowerPC cross-toolchain and NMAKE on OS/2:

```cmd
NMAKE /F TULIP.MAK
python POST15B.PY DD_DEC.DYN DECBOOT.DYN
```

The post-link script is compatible with Python 1.5. Apply the transformation once to the raw linked driver. Back up the original driver and configuration files before installation. Install the transformed driver as the Ethernet driver at the existing bootstrap path. Preserve DOS 8.3 source and build filenames.

## Configuration

The included RDF.STZ is the IRQ9 version. The supplied LOGDEV.STZ is the tested configuration from the PowerStack, including `pci1/21011:1` and `driver_args = "-d"` in the `et0` stanza. Change this argument to `""` for silent operation. Review both configuration files against your hardware before replacing existing files. ET0.TXT is an illustrative configuration excerpt.

No changes to TCPSTACK are included. Third-party rights remain with their respective owners; no new license is assigned here.
