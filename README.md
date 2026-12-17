# DummyMonitor

DummyMonitor is a minimal, headless XPDM video miniport for Windows 7 x64. It
binds to a root device (`ROOT\DUMMYDISPLAY`), exposes a static monitor EDID,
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
XPDM display driver.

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

On Windows 7 x64, use Device Manager's **Add Legacy Hardware** wizard to
create the root-enumerated adapter from the signed INF package (with
`DummyMonitor.sys` and `DummyMonitor.cat` alongside the INF). Alternatively,
use the x64 DevCon utility from the WDK in an elevated command prompt:

```text
devcon install "%CD%\DummyMonitor.inf" "ROOT\DUMMYDISPLAY"
```

Run the DevCon command from the package directory. It creates a new device
each time, so do not repeat it to update an existing adapter. Restart if
prompted. Check Device Manager for **Dummy Headless Display Adapter** under
Display adapters and its monitor under Monitors. Adding the INF with
`pnputil -i -a DummyMonitor.inf` alone stages the package but does not create
the root device.

XPDM is not supported by Windows 8 or later.

## Diagnostics

The miniport writes VideoPort error records to the System event log when
framebuffer allocation or video-memory mapping fails. Each record uses one of
these `UniqueId` values:

| Identifier | Meaning |
| ---: | --- |
| `0xD001` | Framebuffer allocation failed |
| `0xD002` | Video-memory mapping failed |
| `0xD003` | VideoPort returned an invalid mapped range |

These are failure reports, not informational trace messages. VideoPort's
`VideoPortLogError` API is intended for errors and does not provide a supported
informational event-log facility. It cannot report failures that prevent the
miniport from being loaded or called, such as a PnP service-key problem
(Device Manager Code 40); use `%SystemRoot%\inf\setupapi.dev.log` for device
installation diagnostics. For verbose callback tracing while the driver is
running, use a checked build with a kernel debugger.

This is a minimal legacy video miniport, not a WDDM driver or a host-side
framebuffer transport. Its software framebuffer is internal to the guest;
the driver does not transmit pixels to a host application. The largest mode
requires a 7.91 MiB contiguous physical allocation, which can fail if the
guest cannot provide a sufficiently large contiguous range.

## Attribution

This project adapts the purpose of the MIT-licensed
[Zero3K/boxvnt](https://github.com/Zero3K/boxvnt) project. The miniport in
this repository is a clean implementation for a resource-free virtual
adapter; it does not include the upstream Bochs/VirtualBox hardware routines.
The upstream MIT notice is retained in [LICENSE](LICENSE).