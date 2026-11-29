# OS2PPC-DECTULIP

DEC21040 Tulip 10BASE-T Ethernet driver for IBM OS/2 Warp PowerPC on the Motorola PowerStack (Blackhawk).

## DEC113

- Interrupt-driven reception using IRQ9 and an eight-descriptor chained RX DMA ring, with one TX descriptor.
- PIRQ A is routed to IRQ9 during driver initialization, before HRM interrupt-handler registration. Other PIRQ routes are preserved.
- Device interrupts remain masked until the network receive worker starts. The worker verifies routing without writing the bridge.
- Up to 16 RX completions per interrupt wakeup; synchronous DD_LanReceive callback.
- Silent by default; `-d` enables diagnostics.

## Build

Use the MetaWare PowerPC cross-toolchain (`HCOPPC`, `ASPPC`, `LDPPC`) and NMAKE on OS/2. The full DEC113 source tree is required; if it is not yet present, extract the DEC113 source distribution into the repository root.

```cmd
NMAKE /F TULIP.MAK
python POST15B.PY DD_DEC.DYN DECBOOT.DYN
```

POST15B.PY is compatible with Python 1.5. Run the post-link transformation once on the raw linked file, not on an already transformed driver. Back up the original `/mk/dd_eth` and configuration files before installing the transformed driver in its place. Preserve DOS 8.3 filenames.

## Configuration

The included RDF.STZ is the IRQ9 version used for development. The `21011` resource must specify `setting = "irq:dec_irq:9"`. Review differences against your existing hardware configuration before replacing the file.

For LOGDEV.STZ, the `et0` stanza must refer to the DEC Ethernet driver and the correct PCI resource (`pci1/21011:1` on the tested system). Set `driver_args = ""` for silent operation or `driver_args = "-d"` for diagnostics. See ET0.TXT for an illustrative stanza; it is not a complete or hardware-verified LOGDEV.STZ replacement.

## Test status

DEC113 boot diagnostics confirm eight RX descriptors, successful PIRQ A correction from IRQ10 to IRQ9, IRQ handler registration and HRM resource grant. FTP operation has been reported, with occasional initial connection failures in the separate TCPSTACK software. No performance improvement from the larger RX ring has been established. No changes to TCPSTACK are included here.

The full modified LOGDEV.STZ and source import should be checked against the tested installation. No new license is assigned here; third-party rights remain with their respective owners.
