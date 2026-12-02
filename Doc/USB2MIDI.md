# USB2MIDI

Run `USB2MIDI` from the archive's `Tools/` directory to list USB MIDI 1.0
streaming interfaces. For `SEND` or `RECEIVE`, `DEVICE` chooses the
zero-based index and defaults to 0. Indices can change when a device is
unplugged.

```text
USB2MIDI
USB2MIDI RECEIVE DEVICE 0
USB2MIDI SEND "09 90 3C 64"
USB2MIDI SEND "08 80 3C 00"
```

`RECEIVE` prints four hexadecimal bytes per USB MIDI event packet. Ctrl+C
ends the session. `SEND` accepts up to 256 complete event packets as hex
pairs with optional whitespace. The tool rejects the reserved Code Index
Numbers 0 and 1 on send and skips them on receive. The first byte holds the
cable number in the high nibble and the Code Index Number in the low nibble.
Choose a cable provided by the device. The remaining bytes hold MIDI data
and any required zero padding. The examples send note-on and note-off for
middle C on cable 0.

Use [USB2CAMD](USB2CAMD.md) to connect USB MIDI 1.0 devices to CAMD applications.

## MIDI 2.0

Add `UMP` to select a USB MIDI 2.0 streaming alternate setting.
Send each 32-bit word as eight hex digits in display order. The tool packs
each word least-significant byte first on USB and prints one complete
message per line on receive.

```text
USB2MIDI UMP
USB2MIDI UMP GROUPS DEVICE 0
USB2MIDI UMP INFO DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP NAME DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP IDENTITY DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP PRODUCTID DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP STREAMCONFIG DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP FUNCTIONBLOCK=0 DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP FUNCTIONBLOCKNAME=0 DEVICE 0 OUTENDPOINT=0x01 INENDPOINT=0x82
USB2MIDI UMP RECEIVE DEVICE 0
USB2MIDI UMP RECEIVE DEVICE 0 ENDPOINT=0x82
USB2MIDI UMP SEND "40903C00 FFFF0000"
USB2MIDI UMP SEND "40803C00 00000000"
```

The examples send note-on and note-off on the first UMP group and channel.
`UMP GROUPS` reads the selected interface's Group Terminal Block descriptors.
It lists each associated USB endpoint, the zero-based UMP group field range,
and the advertised default protocol. The ranges apply to each endpoint.
Without `ENDPOINT`, `SEND` and `RECEIVE` select the first usable endpoint in their respective
directions, preferring bulk. Set `ENDPOINT=0xNN` to choose an address
from `GROUPS`. Use an OUT address for `SEND` and an IN address for
`RECEIVE`. Use UMP groups associated with that endpoint. The tool validates
the block mapping during the exclusive claim and uses the selected address.
Explicit endpoint sessions restore the previous alternate setting afterward.
`UMP INFO` reports the endpoint's UMP version, available MIDI protocols,
JR timestamp capabilities, and Function Block count. Use `UMP GROUPS` to
choose an OUT and IN endpoint that share a bidirectional Group Terminal
Block on the same streaming alternate. Both commands use the first
MIDI 2.0 alternate by default and accept `ALTERNATE=number` to choose another.
The query reads through unrelated UMP traffic on its exclusively opened
IN endpoint and leaves the stream's protocol unchanged. Devices that use
the original UMP 1.0 specification may not answer within the five-second
discovery window.
[MIDI Association UMP specification](https://midi.org/universal-midi-packet-ump-and-midi-2-0-protocol-specification)

`UMP NAME` uses the same endpoint pair and alternate setting. It requests
the UMP Endpoint Name and assembles up to 98 UTF-8 bytes within the
five-second discovery window. It displays the name in quotes and escapes
non-ASCII bytes, controls, quotes, and backslashes as `\xHH`.

`UMP PRODUCTID` requests the Product Instance ID using the same endpoint
pair and deadline. It assembles up to 42 printable ASCII bytes and
displays the ID in quotes. Quotes and backslashes within the ID
are escaped as `\xHH`. [UMP specification, §7.1.5](https://amei-music.github.io/midi2.0-docs/amei-pdf/M2-104-UM_v1-1-2_UMP_and_MIDI_2-0_Protocol_Specification.pdf#page=36)

`UMP STREAMCONFIG` reads the endpoint's current MIDI 1.0 or MIDI 2.0
protocol and whether its receive and transmit Jitter Reduction Timestamps
are enabled. It uses the same endpoint selection as `UMP INFO` and
sends an Endpoint Discovery request.
[UMP specification §7.1.6](https://amei-music.github.io/midi2.0-docs/amei-pdf/M2-104-UM_v1-1-2_UMP_and_MIDI_2-0_Protocol_Specification.pdf#page=38)

`UMP IDENTITY` requests the Device Identity Notification through the same
endpoint pair. It shows the manufacturer SysEx ID, family and model IDs,
and software revision as hexadecimal values in message order.

`FUNCTIONBLOCK=0-31` queries one UMP Function Block. It reports whether
the block is active, its direction from the endpoint's perspective, and
its zero-based first group and group count. Use `INFO` to see how many
blocks the endpoint declares. The query uses the same endpoint pair
and timeout as the other discovery commands.
[UMP Function Block discovery specification](https://amei-music.github.io/midi2.0-docs/amei-pdf/M2-104-UM_v1-1-2_UMP_and_MIDI_2-0_Protocol_Specification.pdf#page=39)

`FUNCTIONBLOCKNAME=0-31` requests the name of one Function Block through
the same endpoint pair. It assembles up to 91 UTF-8 bytes within the
discovery timeout and displays the name with the same escaping as
`UMP NAME`.
[UMP specification §7.1.9](https://amei-music.github.io/midi2.0-docs/amei-pdf/M2-104-UM_v1-1-2_UMP_and_MIDI_2-0_Protocol_Specification.pdf#page=42)

USB2MIDI supports UMP over
bulk or interrupt endpoints. It exposes packet I/O to the Shell. MIDI-CI
negotiation is outside the tool. Physical validation is pending.
[USB MIDI 1.0 specification](https://www.usb.org/sites/default/files/midi10.pdf) ·
[USB MIDI 2.0 specification](https://www.usb.org/sites/default/files/USB%20MIDI%20v2_0.pdf)
