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

USB2TMC uses per-interface files in `ENV:USB2/` to keep bulk and USB488
status tags in sequence across Shell invocations for the current boot.
It also remembers when an interrupted vendor notification still has
packets to discard. Reconnect the instrument before retrying if USB2TMC
reports that it could not store this notification state.

## USB488

The base USBTMC commands and recovery apply to `FE/03/00` and `FE/03/01`.
USB488 instruments use `FE/03/01`. On those instruments, `CAPABILITIES`
also reports the USB488 version and capability bytes.

```text
USB2TMC STATUS DEVICE 0
USB2TMC WAITSRQ DEVICE 0
USB2TMC TRIGGER DEVICE 0
USB2TMC REN 1 DEVICE 0
USB2TMC LOCKOUT DEVICE 0
USB2TMC LOCAL DEVICE 0
USB2TMC REN 0 DEVICE 0
```

`STATUS` prints the IEEE 488 status byte as `$XX`. It uses the
interrupt response when the interface has an Interrupt-IN endpoint.
`WAITSRQ` waits for a service request while the tool owns the interface,
then prints the accompanying status byte. Both commands have a five-second
deadline. Ctrl-C cancels a pending interrupt wait. Service requests
received during `STATUS` are reported on the Shell error stream.

`TRIGGER` sends an IEEE 488 Group Execute Trigger. `REN 1` asserts Remote
Enable and `REN 0` de-asserts it. `LOCAL` requests a return to local control
and `LOCKOUT` requests local lockout. These operations and `WAITSRQ` require
the corresponding advertised capabilities. Physical instrument validation
is pending.

[USB-IF Test & Measurement Class Specification](https://www.usb.org/document-library/test-measurement-class-specification)
