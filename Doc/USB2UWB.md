# USB2UWB

The driver binds USB class `E0 01 02`. It submits radio-control commands
over endpoint zero and receives confirmations and indications on the
interface's interrupt IN endpoint.

Install `cls_UWB.Class` and `cls_UWB.Driver` from the archive's `Libs/USB2`
directory into `LIBS:USB2/`, then reboot. Connect the adapter and run the
tool from the archive's `Tools/` directory.

```text
USB2UWB
USB2UWB 0 ie
USB2UWB 0 event
```

The first command lists controllers and their attach-time address and
information-element summaries. Use the displayed controller index to
request its current information elements or read the next queued
indication. Both commands display raw event bytes.

Native applications obtain the `main` version 1 interface defined in
`usb2/C/interfaces/usb2uwb.h`. Check that `Data.PositiveSize` is at least
`sizeof(struct USB2UWBIFace)` before calling its UWB methods. Use the
function ID and interface number from `GetControllers` with `Command`
and `ReadEvent`. `Command` accepts a raw RCCB and
returns a complete RCEB, including the controller's wire result. The driver
assigns regular command contexts. At attachment, the driver tries
interrupt event alternates in ascending order until it obtains a usable
endpoint resource or the stack requires port recovery.
A caller can set the context byte to `0xFF` for a
notification response. That command completes on the control transfer
and returns zero reply bytes. Commands are serialized per interface. The
command timeout starts after receive recovery, when the RCCB is dispatched. Zero uses 2000 ms. A short
reply buffer reports the required length after sending the command.
`ReadEvent` polls one shared queue per interface. A short event buffer
leaves the queued event available. Timed-out commands keep their context
until the reply arrives. If every context has an uncertain reply,
`Command` returns `USB2_UWB_CONTEXT_EXHAUSTED`. Reconnecting clears the
contexts. The queue holds eight indications,
drops the oldest on overflow, and reports capture loss once. General
events and the known extended type 1 DAA energy and filter events can be
split from following records in the same transfer. An unrecognized record format can only be delivered as the final record in
a transfer because its length is controller-specific.

Wireless USB host connections, UWB networking, and ranging still require
additional protocol support.
[USB-IF class definitions](https://www.usb.org/defined-class-codes) · [Wireless USB 1.0 §8.6](https://studylib.net/doc/18886786/wireless-universal-serial-bus-specification)
