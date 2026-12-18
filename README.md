# DummyMonitor

DummyMonitor is a minimal headless WDDM indirect display driver for Windows 11.
It uses IddCx to create a virtual HDMI monitor with two fixed 32-bit, 60 Hz
modes:

| Resolution | Refresh |
| --- | ---: |
| 1920 × 1080 | 60 Hz |
| 1280 × 720 | 60 Hz |

The driver is a UMDF 2 indirect display adapter. IddCx supplies the WDDM
integration and render swap chain; DummyMonitor consumes and discards each
presented frame. It therefore creates a usable display target for headless
systems without requiring physical display hardware or a contiguous guest
framebuffer.

## Build

Open `DummyMonitor.vcxproj` with Visual Studio and the Windows 11 Driver Kit,
then build the **x64 Release** configuration. The project targets Windows 11
22H2 and later and produces:

- `DummyMonitor.dll`
- `DummyMonitor.inf`

Create and sign the driver catalog before installation.

## Install

Install the signed package in an elevated prompt:

```text
pnputil /add-driver DummyMonitor.inf /install
```

The package installs the root-enumerated `ROOT\DUMMYDISPLAY` device. Windows
then discovers the static EDID and creates the virtual display. The driver
supports display creation, mode selection, power transitions, and normal
WDDM frame presentation. Presented pixels are intentionally discarded; this
driver does not transport them to a host application.
