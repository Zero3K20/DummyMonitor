# DummyMonitor

DummyMonitor is a minimal, headless XPDM video miniport for Windows 7 x64. It
enumerates a root device (`ROOT\DUMMYDISPLAY`), exposes a static monitor EDID,
and offers two fixed 32-bit, 60 Hz modes:

| Resolution | Stride | Framebuffer |
| --- | ---: | ---: |
| 1920 × 1080 | 7680 bytes | 8,294,400 bytes |
| 1280 × 720 | 5120 bytes | 3,686,400 bytes |

The framebuffer is a physically contiguous, noncached allocation of guest
system RAM and is mapped using `VideoPortMapMemory`. No Bochs `0x1CE/0x1CF`
registers, PCI IDs, bus resources, or physical display hardware are used.
The EDID advertises 1920 × 1080 as the preferred timing and 1280 × 720 as an
alternate timing. The built-in Windows `framebuf.dll` is selected as the
XPDM display driver. If the driver cannot allocate enough contiguous memory
for 1920 × 1080, it falls back to advertising only the 1280 × 720 mode.

## Build

Use the **Windows 7.1 WDK Build Environment for x64** on a Windows build
machine, change to this directory, and run:

```text
build -cZ
```

The resulting `DummyMonitor.sys` is in the WDK object output directory. The
package INF targets `NTamd64.6.1`; create a catalog and sign the driver package
with a certificate trusted by the target Windows 7 system before installation.
Windows 7 x64 enforces kernel-mode driver-signing policy unless the system is
configured for test signing.

## Install and limitations

Install the signed package on Windows 7 x64 using Device Manager or
`pnputil -i -a DummyMonitor.inf`; the root hardware ID is
`ROOT\DUMMYDISPLAY`. XPDM is not supported by Windows 8 or later.

This is a minimal legacy video miniport, not a WDDM driver or a host-side
framebuffer transport. Its software framebuffer is internal to the guest;
the driver does not transmit pixels to a host application. The largest mode
requires a 7.91 MiB contiguous physical allocation, which can fail if the
guest cannot provide a sufficiently large contiguous range. In that case,
the driver retries with a 1280 × 720 framebuffer and advertises only that mode.

## Attribution

This project adapts the purpose of the MIT-licensed
[Zero3K/boxvnt](https://github.com/Zero3K/boxvnt) project. The miniport in
this repository is a clean implementation for a resource-free virtual
adapter; it does not include the upstream Bochs/VirtualBox hardware routines.
The upstream MIT notice is retained in [LICENSE](LICENSE).