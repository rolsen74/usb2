# USB Printer Class

`usb2.kmod` provides `usb2printer.device`. When a printer is plugged in,
`cls_Printer.Driver` reuses a matching unit held open across a disconnect or
registers the printer on the first free unit, normally unit 0.
The class driver supports unidirectional and bidirectional USB printing,
plus printing over the IEEE 1284.4 (DOT4) `PRINT` channel. DOT4 support
has been cross-compiled and awaits physical printer testing.

Set the device name to `usb2printer.device` in printer preferences.
Unit 0 answers `NSCMD_DEVICEQUERY` even with the printer unplugged. The
device reports `NSDEVTYPE_PRINTER` and accepts the parallel I/O commands
`CMD_WRITE` and `PDCMD_QUERY`. Buffered writes flush after 250 ms of idle
time and when the print job closes. Each unit keeps up to four buffers. Larger
writes wait for USB to free space. A successful buffered write confirms
that the driver accepted the data. If a pending write is aborted,
`io_Actual` reports bytes already accepted, which can still print.

For protocols 1 and 2, the driver reads `BUFFERSIZE` in KiB from
`ENV:USB2/USB2-Printer-Unit-N`. The default is 16 KiB per buffer. Set
`BUFFERSIZE=0` for direct writes. DOT4 always uses direct writes. On close,
the driver appends a form feed to a successful protocol 1 or 2 job that
sent data and did not already end in a form feed. `cls_Printer.Class`
matches printer interfaces (`07/01`) and the driver accepts protocols 1–3.

## Identify a printer

Run `USB2Legacy printer-id UNIT` with the printer attached and its
`usb2printer.device` unit available. The tool displays the IEEE 1284
manufacturer, model, and supported command sets on USB Printer protocols
1–3. It queries the printer through the bound class driver without sending
a print job. Printer identification has not been tested on hardware.

Applications can use `USB2PRINTER_CMD_GET_DEVICE_ID` and the response
format defined in `devices/usb2printer.h`.

## Build and install

```sh
make -C Drivers/Printer USBTYPE=USB2
```

Install the matching `usb2.kmod`. Copy `cls_Printer.Driver` and
`cls_Printer.Class` from `usb2/Libs/USB2/` in the archive to `LIBS:USB2/`.
Copy the archive's one-byte `usb2/Devs/usb2printer.device` file to
`DEVS:` for use in file pickers. This replaces the older standalone
printer device binary. Reboot to load the class rule. The matching
`usb2.kmod` registers the device.
