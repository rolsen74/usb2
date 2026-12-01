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
USB2MIDI UMP RECEIVE DEVICE 0
USB2MIDI UMP SEND "40903C00 FFFF0000"
USB2MIDI UMP SEND "40803C00 00000000"
```

The examples send note-on and note-off on the first UMP group and channel.
`UMP GROUPS` reads the selected interface's Group Terminal Block descriptors.
It lists each associated USB endpoint, the zero-based UMP group field range,
and the advertised default protocol. The ranges apply to each endpoint.
`SEND` and `RECEIVE` select the first usable endpoint in their respective
directions, preferring bulk. The query claims the interface for the read.
USB2MIDI supports UMP over
bulk or interrupt endpoints. It exposes packet I/O to the Shell. MIDI-CI
negotiation is outside the tool. Physical validation is pending.
[USB MIDI 1.0 specification](https://www.usb.org/sites/default/files/midi10.pdf) ·
[USB MIDI 2.0 specification](https://www.usb.org/sites/default/files/USB%20MIDI%20v2_0.pdf)
