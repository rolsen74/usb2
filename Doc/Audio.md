# USB Audio (Experimental)

The stack registers `usb2audio.device` at startup. The Audio class driver
adds stream units when compatible USB hardware attaches. Applications can
open `USB2_MEDIA_QUERY_UNIT` and issue `NSCMD_DEVICEQUERY` without a stream
attached. Direct device access supports integer PCM on compatible UAC1, UAC2,
UAC3 and UAC4 interfaces. The UAC3 BADD path supports fixed 48 kHz mono and
stereo PCM16 and packed PCM24. AHI retains its stereo playback and capture
interface. On xHCI, SuperSpeed audio can use multiple packets per service
interval, up to 49,152 bytes for a USB 3.x SuperSpeed isochronous companion.
Legacy PCM16 capture units start at 0 and playback units start at 16.
Native-only interfaces use slots starting at 32 for capture and 48 for
playback. Use `AUDIO_CMD_QUERY` to get the selected format. `CMD_READ`
and `CMD_WRITE` transfer interleaved little-endian PCM in whole sample frames.
`AUDIO_CMD_QUEUE_WRITE` accepts up to three playback requests and replies in
submission order. Aborting an active queued write stops the pending playback
queue and returns the completed PCM byte count for each request.
Playback and EHCI/OHCI capture use up to three USB transfers. The third can
wait in the host controller's queue while two are scheduled. Capture can
refill a free slot between application reads while space remains in the ring.
`AUDIO_ERR_SHORT_READ` reports lost intervals or a capture overrun. A read
returns the valid PCM up to the gap. A timed read returns the duration of
lost intervals in microseconds via `io_Offset`. A zero duration indicates
that the duration is unknown, for example when all capture buffers filled
before the application requested more data. Closing a stream drains its
transfers and releases the active alternate.
The driver selects the first usable alternate setting and checks the rate
against its USB service interval and packet capacity. With no read or write
active, `AUDIO_CMD_SET_RATE` takes a native `U32` rate in Hz supported by
the selected alternate setting. `AUDIO_CMD_CHECK_RATE` validates the
same rate without changing it. For streams with a supported USB Feature Unit,
`AUDIO_CMD_GET_GAIN` reports the gain range and current value, and
`AUDIO_CMD_SET_GAIN` takes a native `S32` value in units of 1/256 dB.
The command supports master volume or a mono channel control on a simple
UAC1, UAC2 or non-BADD UAC3 signal path. AHI keeps its software playback and capture gain
controls available on every compatible stream.

Run `USB2AudioTest GAINRANGES INPUT ID` or `USB2AudioTest GAINRANGES OUTPUT ID` for
a UAC2 or non-BADD UAC3 endpoint with a hardware volume feature selected by the driver.
The diagnostic reports the current value and up to 32 ordered subranges
in 1/256 dB. A zero step denotes a fixed value, and the USB silence code
is reported separately. The endpoint must have no active client read or
write. Applications can use `AUDIO_CMD_GET_GAIN_RANGES`. If the caller
supplies at least the result header, a too-small buffer returns
`IOERR_BADLENGTH` with the required size in `io_Actual` and copies no data.
The query returns `IOERR_NOCMD` for an unsupported unit or an unselected
Feature Unit, and `AUDIO_ERR_GAIN_QUERY` for failed transfers or invalid
replies, including more than 32 subranges. The legacy gain commands use
one range with a uniform step.

On an open output, `AUDIO_CMD_GET_PLAYBACK_INFO` returns the current format,
USB service interval, intervals per write batch, and queue depth from the
active Audio backend. Use the command result to detect support when the stack
and class driver come from different builds.

On an open UAC2, non-BADD UAC3 or UAC4 stream, `AUDIO_CMD_GET_CLOCK_VALIDITY` reports the
validity of the selected Clock Source as a native `U32` value of 0 or 1.
Set `io_Data` to a buffer of at least `sizeof(U32)` bytes and
`io_Length` to its size. A successful reply sets `io_Actual` to
`sizeof(U32)`.
It returns `IOERR_NOCMD` when the source has no read-only Clock Validity
control, and `AUDIO_ERR_CLOCK_QUERY` for a failed or malformed reply.
Use `USB2AudioTest LIST` to find an endpoint ID and run
`USB2AudioTest CLOCK INPUT ID` or `USB2AudioTest CLOCK OUTPUT ID`.
The diagnostic reads the clock without starting PCM transfers.

`USB2AudioTest CLOCKRATE INPUT ID` and `USB2AudioTest CLOCKRATE OUTPUT ID`
read the live sampling frequency at the USB stream terminal when a Clock Source is available. This is the
selected Clock Source frequency adjusted by any Clock Multipliers on the path.
`AUDIO_CMD_GET_CLOCK_RATE` takes an `IOStdReq` and a buffer of at least
four bytes. An idle stream returns a native `U32` frequency in Hz and
sets `io_Actual` to four bytes. Fixed and writable Clock Sources use
the same read-only request. The unit must have no active USB audio
transfers, including the input queue that can remain active between reads.
`CMD_RESET` drains that queue. It returns `IOERR_UNITBUSY` while the capture
endpoint supplies implicit feedback. Stop playback on the paired output first.
The clock query returns `IOERR_UNITBUSY` for
an active stream, `IOERR_NOCMD` when no supported Clock Source is selected,
and `AUDIO_ERR_CLOCK_QUERY` when the request fails or the live rate cannot
be represented as a whole number of Hz.

On a UAC1, UAC2 or non-BADD UAC3 endpoint with a single identifiable master mute,
`AUDIO_CMD_GET_MUTE` returns `struct AudioMute` with byte values for
muted and writable. `AUDIO_CMD_SET_MUTE` takes one byte, 0 to unmute or
1 to mute. Pass a buffer of at least two bytes for GET or one byte for
SET. Successful requests set `io_Actual` to the size of the result or
value. Failed requests set it to zero. An absent control or a write to
a read-only control returns
`IOERR_NOCMD`. A failed or malformed USB reply returns
`AUDIO_ERR_MUTE_CONTROL`. A short or missing buffer returns
`IOERR_BADLENGTH`, a SET value other than 0 or 1 returns
`IOERR_BADADDRESS`, and an active client read or write returns
`IOERR_UNITBUSY`.

For capture, the driver follows the USB streaming terminal's source path
to a physical input. The path must identify a single Feature Unit with
a master mute control.
Capture samples already buffered by the driver keep their original values
when the hardware mute changes.

Use `USB2AudioTest LIST` to find the endpoint ID. Run
`USB2AudioTest MUTE INPUT ID [ON|OFF]` for capture or
`USB2AudioTest MUTE OUTPUT ID [ON|OFF]` for playback.
The tool confirms writes by reading back the value. The hardware control
is independent of AHI software gain. It may affect every stream sharing
that physical control.

## Build and install

The USB class driver lives in `Drivers/Audio/USB/`. Shared audio headers
and WAV helpers live in `Drivers/Audio/Common/`, and PCI drivers use
`Drivers/Audio/Common/PCI/` for their shared implementation.

```sh
make -C Drivers/Audio/USB
make -C Drivers/Audio/Test
```

Install the matching USB2 stack and copy `cls_Audio.Driver` and `cls_Audio.Class` to
`LIBS:USB2/`. Reboot after installing `cls_Audio.Class` so the USB2 stack
loads the class rule at startup. The archive places `USB2AudioTest` in
`Tools/`. Stop the webcam preview before testing the microphone on the same
EHCI controller.
Run `USB2AudioTest` on AmigaOS and speak while it records. It saves one
second to `RAM:usb2audio.wav` and prints the peak sample level. Capture
times out after ten seconds and can be interrupted with Ctrl+C. Run
`USB2AudioTest PLAY` to play a short test tone on a supported USB output
or `USB2AudioTest PLAY RAM:usb2audio.wav` to play back the recording.

File playback accepts mono, stereo, or four-channel PCM16 WAV and converts it
to the output unit's sample rate and channel count. Both the file and converted samples
must fit in their respective 32 MiB buffers.
If capture unit 0 will not open, `USB2AudioTest CHECK` reports the driver
paths, the loaded driver version, and whether the audio device is registered.

See the [AHI guide](AHI.md) for the playback and recording modes.

## Playback through EHCI

Playback supports synchronous and adaptive endpoints without feedback.
Full-speed devices with an unspecified synchronization type can also use
playback when they advertise one discrete rate and a 1 ms packet sized
exactly for that rate.
Full-speed USB audio can use OHCI or an EHCI controller through a high-speed
hub. Playback error `-18` means the controller rejected the USB speed for
the transfer. Use USB2Analyzer to check the controller and the hub path.
Asynchronous outputs with a dedicated explicit feedback endpoint use the
reported DAC clock to pace USB packets. The driver adapts the PCM packet
length while preserving the application's nominal rate and frame counts.
Playback starts at the nominal rate and reports `AUDIO_ERR_FEEDBACK` if it
schedules one second of audio without valid feedback. Playback also supports
implicit feedback when it can identify a matching PCM input in the same
device. UAC1 uses the playback endpoint's explicit input address. UAC2 uses
an implicit-feedback data endpoint on the same clock path. Adaptive capture
can send nominal feedback to a dedicated OUT endpoint. These feedback paths
still need physical testing.

For full-speed playback through EHCI, the driver prefers a supported rate
that fits within one 188-byte start-split when the initial rate needs
multiple start-splits. It falls back to the initial rate if the device
rejects the preferred rate. EHCI can schedule two playback batches
in succession on the same endpoint. A missed isochronous slot can still
produce a short write (`-43`). The completed byte count excludes missed
samples. The USB AHI player continues with the next buffer after a short
write. The stack can schedule two audio transfers on the same endpoint on
EHCI and OHCI. High-speed xHCI capture uses at most 254 intervals per request.

## UAC3 and UAC4 streaming

Non-BADD UAC3 streams use the AudioStreaming header and High Capability
Cluster Descriptor. UAC4 streams use the advertised interface's Extended
Descriptors. UAC4 playback takes its cluster from the input terminal's
alternate-setting list. Capture follows the signal upstream through input
terminals, feature and effect units, selectors, and sample-rate converters.
Capture also resolves the current output cluster of UAC4 mixers, processing
units, and extension units, including inheritance from their first input.
When every channel has a known position in the standard bitmap order,
the channel layout exposes that bitmap.

Both paths resolve the stream clock, respect alternate-setting frequency
limits, and wake power domains that contain the selected terminal. UAC4 also
wakes domains containing clock entities on the resolved path. The existing
clock commands expose the live rate, validity, and clock selector where the
function provides them. Rate and selector changes can coordinate idle sibling
streams. An active stream on the affected clock must stop before an
application changes it. UAC4 can also change the rate or selector through
NEXT and COMMIT.

During enumeration, the stack checks UAC2
Audio Function associations for a UAC4 capability in the BOS descriptor.
It switches advertised functions to UAC4, validates the replacement interface
and endpoint descriptors, and binds the audio driver to the resulting
configuration. If the device confirms that it stayed in UAC2, it binds in
UAC2. If the device's mode and descriptors cannot be reconciled, the hub
retries enumeration after a port reset with UAC4 switching disabled for
that connection.

### UAC4 hardware gain and mute

The master and per-channel audio commands use UAC4 Feature Units on identifiable
playback and capture paths. The driver accepts gain ranges and discrete values
in 1/256 dB, including silence when advertised. The master gain query returns
the subrange containing the current value. The range queries can report up to
32 subranges and return `AUDIO_ERR_GAIN_QUERY` for larger replies. Master
gain queries and gain writes can still use a larger device range list.

Writes require a writable CUR or NEXT attribute and a Feature Unit with one
proven downstream terminal. Shared paths and paths with unresolved routing
can expose read-only controls. Per-channel controls require a preserved channel
layout between the stream and the Feature Unit. The control lookup supports up
to 256 listed AudioControl entities.

The USB stream must be idle. After a capture read, use `CMD_RESET` to drain
any retained capture queue. Stop playback on a paired output before resetting
a capture unit used for implicit feedback. Setters read back the hardware value.
If an abort or readback failure occurs after a write has been sent, query
the control to confirm the resulting value.

### UAC4 staged controls

If CUR is read-only and the device advertises NEXT, the driver stages the
value, sends COMMIT, and verifies CUR while holding the control lock. This
applies to gain, mute, sample rate, and clock selection. Existing clock and
routing restrictions still apply. The default COMMIT covers the Audio Function.

An application can use `AUDIO_CMD_SET_UAC4_COMMIT_GROUP` on an idle open UAC4
unit. Set `io_Data` to a native `U16` containing a documented CommitGroup
descriptor ID and set `io_Length` to two. Use zero to restore the default
function-wide scope. The command returns two in `io_Actual` when accepted.
The selection applies to later writes that can use NEXT until it is changed
or the handle is closed or detached. A staged change requires the selected
group to contain the control. COMMIT applies every armed control in the
chosen scope. The UAC4 specification provides no way to enumerate named
group IDs.

`AUDIO_CMD_SET_UAC4_FEATURE_BATCH` stages up to 16 mute, gain, or automatic
gain changes on one idle stream and sends one COMMIT. Supply an array of
`AudioUAC4FeatureChange` records in `io_Data` and its byte size in
`io_Length`. Every control must support NEXT, and any selected group must
contain every changed control. `io_Actual` returns the input size after
verification. UAC4 capture also supports the existing single-control
automatic gain commands.

When a failed transaction may have left NEXT armed, the driver attempts to
restore the saved value and clear the pending update. If this cannot be
confirmed, reconnect the device before making further staged changes to
that Audio Function. If a function-wide COMMIT completed but verification
failed, query CUR to confirm the resulting value.

### Clock monitoring and recovery

For clocked streams, the driver checks clock validity and rate every 250 ms.
A clock loss drains outstanding I/O with `AUDIO_ERR_CLOCK_LOST`. It can resume
the original format once the device reports a compatible clock again.
Applications can also select a working clock pin or request a new rate.

Use `AUDIO_CMD_WAIT_CLOCK_EVENT` with an `AudioClockEvent` buffer and the
last received generation in `io_Offset`. Zero asks for the first status.
One wait per open stream is supported. It returns the latest ready or lost
state, the rate when ready, and the generation to use for the next wait.

### Native formats and raw USB packets

Native handles can select IEEE binary32 little-endian PCM and supported A-law,
µ-law, UAC4 DSD, and IEC 61937 alternates. DSD and IEC 61937 payloads are passed
through as supplied. The application assembles IEC 61937 bursts. Alternates
that need encoded playback priming require the raw packet mode. Integer PCM
remains the preferred default. AHI uses its existing integer PCM interface.

`AUDIO_CMD_SET_USB_FORMAT` takes an `AudioUSBFormat` with the encoding and
optional exact sample rate, alternate, protocol, and format code. Use
`AUDIO_CMD_GET_USB_FORMAT` to read back the negotiated format, interval stride
and capacity, and current feedback rate. The IEC 61937 carrier has two
16-bit slots. The channel layout describes the logical audio cluster.

UAC4 Extended Type I alternates with advertised control words support clear
audio reads and writes. The driver validates the service interval prefix,
removes interleaved control words on capture, and emits an audio-only prefix
on playback. Use `AUDIO_ENCODING_USB_PACKETS` and `AUDIO_CMD_USB_PACKETS`
to exchange complete intervals for supported Type II or UAC4 streams. The
raw path retains UAC4 synchronization headers and control words. It reports
auxiliary protocol requirements and leaves protected data encrypted.
Protected playback requires a documented HDCP 2.3 authentication binding
for the sink and a provisioned HDCP provider. UAC4 §7.5.1 specifies the
audio packet synchronization header. The HDCP 2.3 Interface Independent
Adaptation specification assigns its core functions to hardware.

```text
USB2AudioTest HDCP
USB2AudioTest HDCP subheader.bin
```

The first command opens AmiSSL 5.16 or 6.1 (or a compatible later release)
and checks synthetic AES-CTR and HMAC-SHA-256 vectors, random generation,
and UAC4 subheader decoding. It runs without a USB device. The second
command reads one 18-byte Table 7-4 subheader as little-endian fields and
prints the audio byte offset and counters. Supply just the subheader bytes,
starting with its length field. File inspection does not load AmiSSL.
These diagnostics do not establish an HDCP session.

[HDCP 2.3 Interface Independent Adaptation](https://www.digital-cp.com/sites/default/files/specifications/HDCP%20Interface%20Independent%20Adaptation%20Specification%20Rev2_3.pdf)

Raw writes take one `AudioUSBPackets` record with caller-owned data and length
arrays. Use the negotiated slot stride. For capture, successful completion
returns the wire length for each slot and copies the received bytes. The
application supplies packet timing and encoded frame boundaries. xHCI also
accepts zero-length write intervals. Raw playback through an implicit-feedback
endpoint remains outside this path.

[USB-IF UAC3 specification](https://git.nefarius.at/nefarius/USB-Bluetooth-Specs/media/branch/master/Audio30.pdf) · [USB-IF UAC4 specification](https://www.usb.org/document-library/usb-audio-devices-release-40-and-adopters-agreement)

## Select an input or output

`USB2AudioTest LIST` shows the attached streams, their IDs, channels, rates,
and whether each is busy. To test a specific stream, run
`USB2AudioTest INPUT <ID>` or `USB2AudioTest OUTPUT <ID> [WAV file]`.
See [AHI playback](AHI.md) to set a default output.

### Native PCM formats

`cls_Audio.Driver` supports signed 8-bit, unsigned PCM8, signed
little-endian PCM16, packed PCM24, 24 valid bits left-aligned in a four-byte
sample, and integer PCM32 on compatible mono, stereo and multichannel USB interfaces.
Legacy opens use PCM16. With several alternatives, the driver tries the
existing PCM16 layout first for legacy access.

Use `AUDIO_ENDPOINT_NATIVE_VERSION` when enumerating to include native-only
interfaces and their advertised encodings in `Flags`. Allocate up to
`AUDIO_NATIVE_MAX_UNITS` entries. Open the selected stream with `AUDIO_OPEN_NATIVE_PCM`.
A native handle stays disconnected after detach. Before its first transfer,
send `AUDIO_CMD_SET_ENCODING` with one native `U32` encoding, optionally
setting `io_Offset` to a preferred rate in Hz. Use `AUDIO_CMD_QUERY` to read
back the selected format and rate. `BitsPerSample` counts valid bits and
`AudioPCM_SampleBytes` in `<devices/usb2pcm.h>` returns the storage width.
Alternates on the same interface share one stream slot.

`USB2AudioTest NATIVE OUTPUT ID S24` plays a test tone in packed PCM24.
`USB2AudioTest NATIVE INPUT ID S24_32` records to `RAM:usb2audio.wav`
with a 32-bit container and 24 valid bits. Additional selectors are
`S8`, `U8`, `S16`, and `S32`. Omit the encoding to use the default
format shown by `USB2AudioTest LIST`. The existing WAV playback command
uses PCM16. Native capture preserves valid sample bits, including conversion
from signed USB PCM8 to unsigned WAV storage.

Applications can use `<devices/usb2audio.h>`. Open `USB2_MEDIA_QUERY_UNIT`
with an `IOStdReq` and issue `AUDIO_CMD_ENUM_ENDPOINTS`. Set `io_Offset` to
`AUDIO_ENDPOINT_VERSION` and pass an array of `AudioEndpoint` records via
`io_Data` and `io_Length`. The command returns the required byte count in
`io_Actual`, including zero with no hardware attached. On a short buffer,
it returns `IOERR_BADLENGTH` without copying a partial list. Rates describe
the stream's selected USB alternate setting. On an open stream,
`AUDIO_CMD_QUERY_ENDPOINT` returns a single `AudioEndpoint` record and
`AUDIO_CMD_QUERY` returns the current format.

Open `AUDIO_UNIT_ENDPOINT` with an `AudioEndpointRequest` containing the
ID, direction, and version to reserve that stream. IDs based on a serial
number work across port changes. If the serial is missing or duplicated,
the ID identifies the physical USB port path. An ID may be empty if the
stack cannot establish a stable identity. Existing numeric units remain
available. I/O reports `USB2Err_Device_Detached` while a device is detached.
The driver normally reserves the open slot for the returning device. Open
with `AUDIO_OPEN_NO_RECONNECT` to keep a detached handle disconnected.
The AHI driver uses this flag and opens a new endpoint when the AHI session
is reopened.

## USB Audio Class 2.0

UAC2 capture and playback support the native integer PCM layouts listed
above. The driver follows direct Clock Sources, the selected pin of a Clock
Selector, and chains of readable Clock Multipliers. It combines the fixed
multiplier ratios and uses the resulting terminal frequency for endpoint
selection, packet capacity checks and the clock-rate diagnostic.

A UAC2 Audio Function with one streaming interface and a writable source can
change rates within the advertised source ranges. Separate Audio Functions
on a composite device are counted independently. Functions with several streaming interfaces can change a shared clock while
all affected streams are idle. The driver checks the live
clock at stream start and can try another listed rate when a writable source
makes the initial alternate invalid. On an idle stream,
`AUDIO_CMD_GET_CLOCK_SELECTOR` returns the first selector's input count,
active pin and writability. `AUDIO_CMD_SET_CLOCK_SELECTOR` accepts a native
`U32` one-based pin for a writable selector. The clock monitoring and
native formats described above also apply to compatible UAC2 devices.
[USB-IF UAC2 Clock Multipliers, §§3.13.11.3 and 5.2.5.3](https://usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Sep_14_2026.pdf#page=99)

Install both the updated `cls_Audio.Class` and `cls_Audio.Driver` and reboot.
Use `USB2AudioTest PLAY` for playback or `USB2AudioTest` for capture.
UAC2 has passed descriptor tests and awaits hardware testing.

## Hardware validation

Microphone capture was verified on an AmigaOne X5000/20 with a Logitech
`046D:0826` webcam. After programming the endpoint's fixed rate at the
start of recording, `USB2AudioTest` saved a one-second, 16 kHz mono PCM16
WAV with a peak sample level of 4,170 out of 32,768. WAV playback was
verified on the same machine with a C-Media `0D8C:0014` adapter through EHCI.
During live monitoring, 44.1 kHz stereo PCM16 used one split per 1 ms USB
frame and had far fewer short writes than 48 kHz. The remaining logged
misses each dropped one packet. Use the rate chooser in
[USB2VideoTest](Video.md) to compare both rates.

## UAC2 channel mute and volume

`USB2AudioTest CHANNELMUTE INPUT|OUTPUT ID CHANNEL` reads hardware mute
on one PCM channel of an idle UAC2 endpoint. Use `USB2AudioTest LIST`
to find endpoint IDs. Channel numbering starts at 1. The endpoint must
have an unambiguous Feature Unit on the signal path for that channel.
The diagnostic supports single-source paths and checks that playback
outputs fed by the stream identify the same control.

Applications can set `io_Offset` to the channel and issue
`AUDIO_CMD_GET_CHANNEL_MUTE` with space for one byte. Successful reads
return 0 for unmuted and 1 for muted. The existing `MUTE` command
continues to use the master control.
[USB-IF UAC2 Feature Unit](https://usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Sep_14_2026.pdf#page=59)


`USB2AudioTest CHANNELGAIN INPUT|OUTPUT ID CHANNEL` reads hardware volume
through the same idle UAC2 unit and signal-path checks. A readable
Volume control is sufficient. Set `io_Offset` to the PCM channel and
issue `AUDIO_CMD_GET_CHANNEL_GAIN` with space for one native `S32`.
A successful reply returns volume in 1/256 dB, with `AUDIO_GAIN_SILENCE`
representing silence.


Use `USB2AudioTest CHANNELGAINRANGES INPUT|OUTPUT ID CHANNEL` to read
the channel's volume subranges and current value. The device command
`AUDIO_CMD_GET_CHANNEL_GAIN_RANGES` uses the same buffer as
`AUDIO_CMD_GET_GAIN_RANGES`, with the channel in `io_Offset`.

Append `ON` or `OFF` to `CHANNELMUTE` to set mute. Append a signed
volume value in 1/256 dB or `SILENCE` to `CHANNELGAIN` to set volume.
The driver checks the Feature Unit's write permission and validates
finite volume against the channel's reported steps and subranges.
Writes require a control whose signal path belongs to the selected
stream. Shared controls remain readable. The driver confirms each change
with one readback. A failed or aborted request after the USB write can
leave the hardware changed. Query the channel to confirm its state.
The matching device commands are `AUDIO_CMD_SET_CHANNEL_MUTE` and
`AUDIO_CMD_SET_CHANNEL_GAIN`.
[USB-IF UAC2 Feature Unit requests](https://usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Sep_14_2026.pdf#page=102)


## Hardware automatic gain

`USB2AudioTest AGC INPUT ID CHANNEL [ON|OFF]` reads or changes hardware
automatic gain on a compatible idle UAC2 or UAC4 PCM capture endpoint. Choose channel 0 for
the master control or a 1-based PCM channel. Use `USB2AudioTest LIST` to
find the endpoint ID. Reads require a readable Feature Unit control.
Writes also require write permission and an unambiguous path owned by
that capture stream. The driver confirms a write with a readback. Query
the channel after an unsuccessful write to determine the hardware state.

Applications use `AUDIO_CMD_GET_AUTOMATIC_GAIN` or
`AUDIO_CMD_SET_AUTOMATIC_GAIN` with the channel in `io_Offset` and a single
`U8` in `io_Data`. The value is 0 for off and 1 for on.
[USB-IF UAC2 Automatic Gain Control](https://usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Sep_14_2026.pdf#page=106)

## UAC2 capture input gain

Use `USB2AudioTest INPUTGAIN INPUT ID CHANNEL [VALUE]` to read or change the
hardware Input Gain of an idle UAC2 PCM capture endpoint. Channel 0 selects
the master and channels 1 and 2 select logical PCM channels, if present.
Input Gain controls the capture input independently of Volume and automatic
gain. Values are signed integers in units of 1/256 dB, from -32767 to 32767.

`USB2AudioTest INPUTGAINRANGES INPUT ID CHANNEL` reports the current gain and
the device's supported subranges and steps. Reading requires an unambiguous
single-source capture path. Writing also requires a writable control on an
unshared path. The driver checks the value against the reported subranges and
confirms the write with a readback. A failed or aborted readback can leave
the hardware changed. Query the channel again to confirm its state.

Applications can use `AUDIO_CMD_GET_INPUT_GAIN`, `AUDIO_CMD_SET_INPUT_GAIN`,
and `AUDIO_CMD_GET_INPUT_GAIN_RANGES`. Put the channel in `io_Offset` and
supply a native `S32` or an `AudioGainRanges` buffer in `io_Data`.
[USB-IF Audio 2.0 §5.2.5.7.11](https://usb.org/sites/default/files/Audio2_with_Errata_and_ECN_through_Sep_14_2026.pdf#page=107)


## Bluetooth playback endpoint

A bonded speaker selected for system audio in Bluetooth2 Prefs appears in
`AUDIO_CMD_ENUM_ENDPOINTS` when its adapter is ready. It has transport
`AUDIO_TRANSPORT_BLUETOOTH`, legacy unit `AUDIO_UNIT_BLUETOOTH` (64), and ID
`bluetooth`. It can appear with zero USB Audio Class devices attached.

The endpoint accepts stereo S16LE at 44100 or 48000 Hz. Open it by unit or
by ID and use the standard output commands. It supports up to three queued
writes. Playback opens an A2DP stream on the first write. Link and profile
failures complete outstanding writes with an I/O error. Select the 16-bit
USB2 playback mode for AHI applications.
[AHI setup](AHI.md#use-a-bluetooth-speaker)

## Intel AC’97 PCI playback

`Libs/USB2/pci_AC97.Driver` registers one playback endpoint with
`usb2audio.device` when the USB2 master opens it. It probes for an available
Intel 82801AA audio controller (`8086:2415`) with usable PCI I/O BARs and a
ready codec. The endpoint provides stereo 16-bit little-endian PCM at
48 kHz. USB2Prefs lists it under **Speaker - Unit 0** and the spare output
presets. Select it there and use the USB2 AHI mode to play through it.
Automatic output tries USB, Bluetooth, then PCI. Direct clients can submit
a full PCM buffer with `CMD_WRITE`. The driver divides it into DMA blocks.
Each `AUDIO_CMD_QUEUE_WRITE` request can carry up to 4,096 bytes.

The controller can be added to a compatible QEMU PCI machine with
`-device AC97`. Playback on an AmigaOS guest and on physical hardware still
needs testing. Capture and other AC’97 PCI controllers are outside the
current driver’s scope.

## Ensoniq AudioPCI ES1370 playback

`Libs/USB2/pci_ES1370.Driver` registers one stereo 16-bit little-endian PCM
output for an available Ensoniq AudioPCI ES1370 (`1274:5000`). It can
register alongside the AC’97 driver with the matching `usb2.kmod`.
Select **Ensoniq AudioPCI ES1370** in
the Audio page of USB2Prefs and use the USB2 playback mode in AHI preferences.

The DAC2 clock provides native 44.1 kHz and 47.04 kHz. AHI resamples
48 kHz playback to 47.04 kHz because the hardware divider cannot select
exactly 48 kHz. Direct `usb2audio.device` clients use the advertised rates.

QEMU exposes this controller with `-device ES1370`. Direct playback at both
native rates was verified in an AmigaOS 4.1 Sam460ex guest. Physical
controller playback still needs testing.

## VirtIO PCI sound playback

`Libs/USB2/pci_VirtIOSound.Driver` registers one stereo 16-bit little-endian PCM
output with the matching `usb2.kmod`. It selects the first VirtIO sound stream
that supports stereo at both 44.1 kHz and 48 kHz. Direct clients can open
unit 67 or select endpoint `pci-virtio-sound-1af4-1059`.

Add these options to the QEMU command line to capture the guest output to a WAV file.

```sh
-audiodev wav,id=sound,path=virtio-sound.wav -device virtio-sound-pci,audiodev=sound
```

In USB2Prefs, select **VirtIO Sound** for **Speaker - Unit 0**. Applications
play through the USB2 playback mode in AHI preferences. This driver supports
playback through the modern VirtIO PCI transport.

Use a QEMU build with the
[VirtIO sound byte-order fix](https://github.com/qemu/qemu/blob/v9.0.2/hw/audio/virtio-snd.c#L370-L377)
for PowerPC playback. The fix is included in QEMU 9.0.2.
For older PowerPC builds that expect big-endian samples, save `1` in
`ENVARC:USB2/USB2-VirtIOSound-BigEndian` and reboot. Remove the setting when
using an emulator with the fix.
