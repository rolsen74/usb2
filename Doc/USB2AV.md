# USB Audio/Video class

Install `cls_AVControl.Driver` and `cls_AVControl.Class` in `LIBS:USB2/`
and reboot to load the matching rule. `Tools/USB2AV` works with class
`10 01 10` (AVControl protocol 1.0). The two associated streaming
interfaces are `10 02 10` for video and `10 03 10` for audio.
[USB-IF Audio/Video Device Class 1.0 specification](https://usb.org/document-library/audiovideo-device-class-v10-spec-and-adopters-agreement)

```text
USB2AV list
USB2AV description 0 RAM:av-description.xml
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
```

`list` shows device numbers and the matching AVControl interface.
`description` saves the device's AV Description Document (AVDD).
Use the document to find entity IDs, controls, and stream configurations.
Numbers can be written in decimal or with a `0x` hexadecimal prefix.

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

Payloads use the binary layout for the chosen control. That includes the
payloads of Video over Bulk framebuffer controls on devices that expose them.

For isochronous capture, select the stream configuration through the
device's Stream Selector control if needed. Pass the associated USB
interface number and an active alternate setting with an input endpoint.
The output contains one little-endian 16-bit length per service interval,
followed by that interval's payload. Length `0xffff` records an interval
error with no payload. Length zero records an empty interval.

Capture covers raw full-speed and high-speed input. This implementation
does not provide AV media decoding, playback, or automatic mode selection.
Hardware validation is pending.
