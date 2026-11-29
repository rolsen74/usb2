# USB2CAMD

USB2CAMD exposes USB MIDI 1.0 devices as named ports in AmigaOS 4's
`camd.library`. CAMDPlay and other CAMD applications can use these ports to
send MIDI to a device or receive MIDI from one. Sound comes from the
synthesizer connected to the MIDI output.

## Run

Start USB2 and have `camd.library` installed. Open a Shell in the extracted USB2
archive's directory and run:

```text
Tools/USB2CAMD
```

The bridge runs from that directory without writing to AmigaOS system files.
It lists ports for connected USB MIDI devices and waits for devices attached
later.

- Choose a printed `.out` port in CAMDPlay to play a MIDI file through the USB
  device.
- Choose a printed `.in` port in a CAMD application to receive MIDI from the
  USB device.

Port names identify the USB connection, interface, endpoint, and virtual cable.
When USB2 can report the physical port path, reconnecting to the same USB port
uses the same name. The bridge shows only the directions provided by each
device. A device must expose a MIDI 1.0 streaming setting.

Press **Ctrl-C** in the bridge Shell to close its ports and release the USB MIDI
interfaces. The bridge holds each interface while its ports are open. Stop the
bridge before sending or receiving raw packets on the same interface with
[USB2MIDI](USB2MIDI.md).

USB2CAMD supports ordinary MIDI messages and SysEx messages up to 16 KiB.
Use USB2MIDI with `UMP` for raw USB MIDI 2.0 packets.

Physical MIDI playback, input, and reconnect behavior still need verification
on AmigaOS 4 with USB MIDI hardware.
