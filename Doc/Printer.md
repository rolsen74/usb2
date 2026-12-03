# USB Printer Class

`usb2.kmod` provides `usb2printer.device`. When a printer is plugged in,
`cls_Printer.Driver` reuses a matching unit held open across a disconnect or
registers the printer on the first free unit, normally unit 0.
The class driver supports unidirectional and bidirectional USB printing,
plus printing and reverse data over the IEEE 1284.4 (DOT4) `PRINT`
channel. The channel opens on the first write or reverse read, so
IEEE 1284 identification and port status can still be queried when the
channel is unavailable. The driver keeps a usable active alternate.
If it needs another alternate, it prefers bidirectional, then DOT4,
then unidirectional. Physical printer testing is pending.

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
sent data and did not already end in a form feed. Set `NOFORMFEED` in
the same preferences file to keep an already-rendered stream byte for
byte. `cls_Printer.Class`
matches printer interfaces (`07/01`) and the driver accepts protocols 1–3.

## Identify a printer

Run `USB2Legacy printer-id UNIT` with the printer attached and its
`usb2printer.device` unit available. The tool displays the IEEE 1284
manufacturer, model, and supported command sets on USB Printer protocols
1–3. It queries the printer through the bound class driver without sending
a print job. Printer identification has not been tested on hardware.

Applications can use `USB2PRINTER_CMD_GET_DEVICE_ID` and the response
format defined in `devices/usb2printer.h`.

## Job completion and reverse data

Send the following commands with an `IOStdReq` on an open printer unit.

- `USB2PRINTER_CMD_DRAIN` waits for earlier writes and reports their
  transfer result. Set `io_Data` to NULL. Length 0 flushes the current
  job and keeps it open. Length 1 finishes the job, includes any
  enabled form feed, and clears the job state after returning its
  outcome. A printed page can still depend on the printer processing
  the delivered bytes.
- `USB2PRINTER_CMD_SOFT_RESET` waits for earlier transfers to retire,
  then soft-resets a protocol 01 or 02 printer and resets the host's
  endpoint state. Set `io_Data` to NULL and `io_Length` to zero. A
  successful reset clears the current job error.
- `USB2PRINTER_CMD_READ_BACK` waits for earlier writes before reading
  reverse data. Supply a buffer of 1 to 65536 bytes. `io_Actual` is
  the number read. Protocol 02 reads Bulk IN. DOT4 reads the `PRINT`
  channel when its reverse packet size allows data. An idle DOT4 read
  can return zero bytes. Use `PDCMD_QUERY` for USB port status.

These commands report transfer and queue status through `io_Error`.
Protocol 04 uses the Shell IPP client for pre-rendered documents.
[USB2Legacy IPP commands](USB2Legacy.md#ipp-over-usb)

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
