# USB2TMC

Run `USB2TMC` from the archive's `Tools/` directory to list USB Test and
Measurement Class instruments. `DEVICE` selects a zero-based interface
index for an operation and defaults to 0. Indices can change when a device
is unplugged.

```text
USB2TMC
USB2TMC QUERY "**IDN?" DEVICE 0
USB2TMC WRITE "**CLS" DEVICE 0
USB2TMC QUERY "READ?" DEVICE 0 >RAM:reading.txt
USB2TMC READ DEVICE 0 TERMCHAR 10
USB2TMC CLEAR DEVICE 0
USB2TMC CAPABILITIES DEVICE 0
USB2TMC IDENTIFY DEVICE 0
```

A doubled asterisk in a quoted Shell argument sends one literal asterisk.
The tool claims the interface, verifies its capabilities, appends a newline
to the command if needed, and sends the command with an end-of-message flag.
The command argument can contain up to 4,083 bytes.
`QUERY` sends a command and reads its answer. `READ` requests data without
sending an instrument command first. Talk-only instruments use `READ`,
and listen-only instruments use `WRITE`. Reads copy up to 1 MiB to
standard output and stop at the end-of-message flag. If the instrument
advertises termination-character support, `TERMCHAR` accepts a byte
value from 0 to 255 and also lets the indicated matching byte end the
read. A failed read can leave partial output.

`CAPABILITIES` reports the base USBTMC capability bytes. `IDENTIFY`
pulses the instrument's indicator when the advertised capabilities allow it.

Normal USB transfers have a five-second timeout. On a bulk transfer
failure, USB2TMC attempts to abort that transfer and falls back to a class
clear when necessary. The failed command still returns failure. Use
`CLEAR` to discard pending instrument input and output before retrying.
If clear fails, the instrument may need a reconnect.

USB2TMC uses a per-interface tag file in `ENV:USB2/` to keep transfer tags
in sequence across Shell invocations for the current boot.

The base USBTMC commands and recovery apply to interfaces `FE/03/00` and
`FE/03/01`. USB488 adds its own service requests and triggers. Physical
instrument validation is pending.
[USB-IF Test & Measurement Class Specification](https://www.usb.org/document-library/test-measurement-class-specification)
