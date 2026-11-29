# USB2TMC

Run `USB2TMC` from the archive's `Tools/` directory to list USB Test and
Measurement Class instruments. For `WRITE` or `QUERY`, `DEVICE` selects
a zero-based interface index and defaults to 0. Indices can change when a
device is unplugged.

```text
USB2TMC
USB2TMC QUERY "**IDN?" DEVICE 0
USB2TMC WRITE "**CLS" DEVICE 0
USB2TMC QUERY "READ?" DEVICE 0 >RAM:reading.txt
```

A doubled asterisk in a quoted Shell argument sends one literal asterisk.
The tool claims the interface, verifies its capabilities, appends a newline
to the command if needed, and sends the command with an end-of-message flag.
The command argument can contain up to 4,083 bytes.
`QUERY` writes the response bytes to standard output through the final
end-of-message flag, up to 1 MiB. A failed query can leave partial output.
Each USB transfer has a five-second timeout.
If a failed query leaves an instrument unresponsive, reconnect it before
retrying.

The common USBTMC bulk protocol works with interfaces `FE/03/00` and
`FE/03/01`. USB488-specific service requests and triggers, and class abort
and clear recovery requests, are outside this implementation. Physical
validation is pending.
[USB-IF Test & Measurement Class Specification](https://www.usb.org/document-library/test-measurement-class-specification)
