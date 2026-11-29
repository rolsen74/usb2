# USB Hub Driver

The hub driver powers and scans downstream ports, monitors port changes, and
enumerates attached USB devices. It also removes devices from the stack when
they disconnect. Each downstream device uses the driver for its own USB
interface or function. On xHCI, the hub driver sets the depth of external
SuperSpeed hubs and enumerates their downstream devices.

## Build and use

The default `usb2.kmod` build includes hub support through `DRV_HUB=1`.
Run `make` from the repository root, then follow the
[stack installation steps](../README.md#install).
[USB2Analyzer](USB2Analyzer.md) can display the hub
and its attached devices.
