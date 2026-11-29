# UHCI Host Controller

UHCI handles low- and full-speed USB 1.1. The driver includes control, bulk,
interrupt, and full-speed isochronous transfer paths.

## Build and use

The default `usb2.kmod` build includes UHCI through `DRV_UHCI=1`.
Run `make` from the repository root, then follow the
[stack installation steps](../README.md#install).
