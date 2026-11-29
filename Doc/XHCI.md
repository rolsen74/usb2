# xHCI Host Controller (Experimental)

xHCI manages USB ports across low, full, high, and SuperSpeed links. The
driver includes control, bulk, interrupt, and isochronous transfer paths.
SuperSpeed isochronous transfers support one packet per service interval.
Continuous isochronous delivery across requests remains unverified on hardware.

Root ports use the controller's Supported Protocol and Speed ID tables.
A trained SuperSpeed link can proceed directly to addressing. USB2
enumeration serializes the reset and address steps on each controller.

Recoverable isochronous errors are reported per interval when a read
supplies packet lengths. Reads without that array return the valid bytes
contiguously and report the loss as an I/O error. Isochronous writes retain
the supplied lengths and report loss through the request status. The
controller schedules one request per endpoint at a time.

## Build and use

The default `usb2.kmod` build includes xHCI through `DRV_XHCI=1`.
Run `make` from the repository root, then follow the
[stack installation steps](../README.md#install). For a clean build without xHCI,
run `make clean` followed by `make DRV_XHCI=0`.
