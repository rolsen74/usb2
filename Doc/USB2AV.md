# USB Audio/Video class

Install `cls_AVControl.Driver`, `cls_AVControl.Class`, and
`cls_AVControl_Legacy.Class` in `LIBS:USB2/` and reboot to load the
matching rules. The version 1.0 interface triples are `10 01 10` for
AVControl, `10 02 10` for video, and `10 03 10` for audio.
An AV Interface Association uses `10 00 00`. The Basic Device Profile
example also uses `10 00 00` on its control interface. The compatibility
rule requires the AV association, a version 1.0 class descriptor and
the active control bulk pair. The USB-IF class-code summary lists
interface protocol `00`, which the AVFunction specification calls
undefined. The SDK retains the original version 1 interface. The current
Shell tool uses version 2.
[USB-IF Audio/Video Device Class 1.0](https://usb.org/document-library/audiovideo-device-class-v10-spec-and-adopters-agreement) · [USB-IF class-code summary](https://usb.org/defined-class-codes) · [Basic Device Profile example](https://www.usb.org/sites/default/files/AV_BDP_v1.0.pdf#page=22)

```text
USB2AV list
USB2AV description 0 RAM:av-description.xml
USB2AV inspect 0
USB2AV watch 0 15
USB2AV streams 0 INTERFACE
USB2AV get 0 ENTITY SELECTOR RAM:reply.bin
USB2AV get 0 ENTITY SELECTOR RAM:reply.bin --address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL
USB2AV get 0 ENTITY SELECTOR RAM:reply.bin RAM:request.bin --address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL
USB2AV get-next 0 ENTITY SELECTOR RAM:reply.bin
USB2AV get-next 0 ENTITY SELECTOR RAM:reply.bin RAM:request.bin --address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL
USB2AV set 0 ENTITY SELECTOR RAM:request.bin
USB2AV set 0 ENTITY SELECTOR RAM:request.bin --address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL
USB2AV set-next 0 ENTITY SELECTOR RAM:request.bin --address INPUT-PIN INPUT-CHANNEL OUTPUT-CHANNEL
USB2AV commit 0
USB2AV commit 0 --synchronized
USB2AV capture 0 INTERFACE ALTERNATE 1024 RAM:packets.bin
USB2AV capture-mode 0 INTERFACE ENTITY MODE MINBYTES 1024 RAM:packets.bin
USB2AV playback 0 INTERFACE ALTERNATE 1024 RAM:packets.bin
USB2AV bulk-send 0 ENTITY RAM:video-payload.bin
USB2AV bulk-receive 0 ENTITY 15 RAM:wire-frame.bin
USB2AV audio-pcm RAM:packets.bin RAM:audio.pcm SLOTBYTES
USB2AV audio-pcm RAM:packets.bin RAM:audio.pcm SLOTBYTES extended-clear [CONTROLBYTES]
USB2AV video-frames RAM:packets.bin RAM:frame FRAMEBYTES PAYLOADBYTES
```

`list` shows device numbers and their matching AVControl interfaces.
List them again if the connected devices change. `description` saves
the AV Description Document (AVDD). `inspect` fetches it and lists
entity IDs and stream mode numbers. Read the AVDD or the Legacy View in
USB2Analyzer for full format geometry, channel layout, and timing.
`streams` lists alternate settings, USB endpoint directions, capacities,
and the Legacy View entity ID when available. Numeric arguments accept
decimal or a `0x` hexadecimal prefix.

`get` and `set` address the current property at pin and channel zero by
default. Pass `--address` with the input pin, input channel, and output
channel from the device description. Each value may be 0 through 65535.
For `get`, place it after the output file or optional request payload file.
For `set`, place it after the required payload file and select a writable
property from the device description.

`get-next` reads the staged NEXT property with the same arguments as
`get`. Use a control that supports NEXT in the device description. The
command leaves the staged and current values in place.
Use `set-next` with the same arguments as `set` to write a writable
NEXT property. This stages the value on the device. Run `commit DEVICE`
to apply the staged values immediately across the entire AVFunction.
Commit is required on functions that expose at least one NEXT property.
If the acknowledgment is lost, the command returns an error because
the current values could not be confirmed.

On a function that advertises Commit value 1, use `--synchronized` to
request application of staged values at its next synchronization event.
The acknowledgment confirms that the device accepted the request. The
event occurs separately.

## Events and framebuffer data

`watch` prints asynchronous control and configuration notifications.
`bulk-send` wraps a prepared Format 1 video payload in a 32-byte AVHeader,
pads the payload to 16 bytes, and writes SourceData. Select the device's
framebuffer mode and enable its active setting first. Prepare the payload
according to that mode, including any update-region or compression data.

`bulk-receive` saves one matching SinkData notification as a raw wire
frame. The file includes the AVHeader and padding. It may contain
protected media if the device sent it. Use one event reader per
AVFunction because `watch` and `bulk-receive` consume the same bounded
queue. The tool reports events lost to queue limits.

## Isochronous audio and video

`capture` takes an explicit active alternate. `capture-mode` takes an
entity and one-based mode number from the AVDD plus the minimum payload
capacity per service interval. It disables the interface for Stream
Selector negotiation and chooses the smallest advertised USB bandwidth
that meets the minimum. If the selector is read-only, set the requested
mode on the device before capture. AVDD changes and matching selector
notifications terminate the active capture so the caller can refresh the
description and select again.

Capture and preframed playback support Full, High and SuperSpeed
endpoint layouts. Each file record starts with a little-endian 16-bit
length followed by the payload for one queued interval. Capture uses
`0xffff` for a failed interval and zero for an empty one. Playback needs
exactly the requested record count, and zero-length writes require
xHCI. Capture saves any valid prefix after a later transfer error.
Ctrl-C requests cancellation. Only one stream runs per AVFunction, and
ordinary control exchanges return busy while stream I/O is active. The event queue remains active during capture.
The packet limit is 4096. Reduce the count to lower capture buffer usage.

`audio-pcm` extracts simple Format 2 PCM slots in their wire byte order.
Pass the full AudioSlot size across all channels. For extended Type I
input known to be unprotected, pass `extended-clear` and the size of any
per-slot vendor control word. An arbitrary short recording cannot prove
its protection state because HDCP subheaders are periodic. The extractor
does not synthesize missing audio intervals.

`video-frames` reconstructs unprotected Format 3 frames from a recording.
Supply the unpadded frame size and the unpadded video payload per normal
SIP, derived from the mode's sample and subslot geometry. The advertised
`videoSIPSize` includes the 32-byte AVHeader and may include padding.
The tool detects incomplete frames, checks optional sequence and frame
IDs when present, and saves each complete frame as `PREFIX.NNNNNN.raw`.

Support is partial and hardware validation is pending. Format 2 feedback
for adaptive capture and asynchronous playback, full AVDD schema and
clock handling, simultaneous A/V streams, and application integration
through AHI or video APIs remain open.
