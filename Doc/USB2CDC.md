# USB2 CDC control and data access

Install `cls_CDCControl.Driver` and the matching `cls_CDC_*.Class` files
in `LIBS:USB2/`. Reboot to load the rules. For DEVICE, copy the
`FUNCTION:INTERFACE` selector from the first column of `Tools/USB2CDC list`.
The selector stays valid for that attachment. After disconnecting and
reconnecting the device, run `list` again. The tool reports if it could only
list some interfaces. Numeric request arguments accept decimal and `0x`
hexadecimal. The SDK in `interfaces/usb2cdc.h` provides the same operations
to AmigaOS clients.

```text
USB2CDC list
USB2CDC descriptors DEVICE FILE
USB2CDC read DEVICE REQUEST VALUE LENGTH FILE
USB2CDC write DEVICE REQUEST VALUE [FILE]
```

`descriptors` saves the raw USB configuration descriptor. `read` saves
the data returned by a class request. `write` optionally reads its binary
payload from a file. Requests are validated for the interface's subclass.
The codes and binary payloads below follow the USB-IF class specifications.
[USB-IF CDC specifications](https://www.usb.org/documents?search=CDC)

## Direct Line Control (02 01)

Select an `02 01` interface from `USB2CDC list`. Write requests `0x10`
through `0x15` take a value and no payload. `USB2CDC write DEVICE 0x11 0`
puts the line on hook. Values `1` and `2` select off hook and caller-ID
monitoring. Use `USB2CDC members DEVICE` to see optional capabilities.
With an auxiliary jack, `0x10` connects or disconnects it and `0x15`
sets the number of rings to generate on it.

For pulse dialing, set the break time in the high byte and the make time
in the low byte of the `0x14` value, both in milliseconds. Prepare the
line with `USB2CDC write DEVICE 0x12 0` and send pulses with
`USB2CDC write DEVICE 0x13 PULSES`, where `PULSES` is the make/break count.
If the descriptor requires extra pulse release, finish with
`USB2CDC write DEVICE 0x12 0xFFFF`.

`USB2CDC notify DEVICE FILE [ENDPOINT]` saves one eight-byte notification.
The driver selects a Bulk IN or Interrupt IN endpoint automatically when
the interface has exactly one candidate. If the interface has several,
specify the notification endpoint's address, such as `0x82`. The endpoint
argument applies to Direct Line Control here.

Byte 1 is the notification code and bytes 2–3 contain its little-endian
value. Ring Detect (`0x09`) has value zero. Auxiliary Jack Hook State
(`0x08`) has value zero for on hook or one for off hook and requires
advertised auxiliary-jack support. Once an endpoint is selected, SDK
callers supplying fewer than eight bytes receive `USB2_CDC_SHORT_BUFFER`
with `Actual` set to eight before USB I/O. Physical device testing is pending.

## Telephone Control (02 03)

PSTN devices use `0x30`/`0x31` for ringer configuration, `0x32`/`0x33`
for operation mode, `0x34`/`0x35` for line state, and `0x36` for digits.
Request `0x35` returns line status, including the active call index.
The driver checks optional settings against the selected interface's
descriptors. On a multiline phone, select the Union master for shared
ringer and operation mode settings.

`USB2CDC notify DEVICE FILE [ENDPOINT]` saves one complete Call State Change
(`0x28`) or advertised Line State Change (`0x23`) notification, including
its eight-byte header and any payload such as caller ID. The driver selects
a single eligible Bulk IN or Interrupt IN endpoint automatically. If
several endpoints qualify, pass the notification endpoint's address as
`ENDPOINT`. When an SDK call returns `USB2_CDC_SHORT_BUFFER`, `Actual`
reports the required size. Retry on the same endpoint with a larger
buffer to retrieve the saved PSTN notification.

Wireless Mobile Telephone Control uses an Interrupt IN endpoint for
eight-byte Response Available (`0x01`) notifications. Send AT commands
with request `0x00` and value zero, up to the limit shown by
`USB2CDC members DEVICE`. Read with request `0x01` as often as needed to
collect the full response before sending another command. The device may
return zero bytes when it has no response waiting. For external protocol
`0xFE`, use the command set identified by the device's Command Set
functional descriptor over the same requests. For Wireless Mobile
notifications, the SDK checks for an eight-byte buffer before reading.

Audio uses separate interfaces. Physical device testing is pending.

## Multi-Channel Control (02 04)

Run `USB2CDC members DEVICE` to see the management capabilities, USB
and network terminals, protocol and extension units, and their child
entity IDs on the default control alternate. Use the required request
`0x38` to read a unit parameter. When advertised, `0x37` sets a parameter
and `0x39` restores its default without a payload.
The low byte of VALUE is the unit's entity ID and the high byte is the
parameter index. For example, `0x0207` selects parameter 2 on unit 7.
The unit's protocol or vendor specification defines its parameter indices
and payload format. `USB2CDC notify DEVICE FILE [ENDPOINT]` saves one
complete Network Connection, Response Available, or Connection Speed
Change notification over Interrupt IN on the default control alternate.
If it has multiple eligible endpoints, specify an address from the
control interface's endpoint descriptors. SDK callers can retry on the
same endpoint with the required length to retrieve a buffered notification.

```text
USB2CDC send DEVICE INTERFACE ALTERNATE FILE
USB2CDC receive DEVICE INTERFACE ALTERNATE LENGTH FILE
USB2CDC activate DEVICE INTERFACE ALTERNATE
USB2CDC idle DEVICE
```

Select a CDC Data interface mapped by a USB terminal and listed in the
control interface's USB Union. The driver validates the entity graph and
checks that the USB terminals map to Data interfaces with the advertised
directions. `members` lists each alternate's endpoint types and directions. A supported
alternate has at least one bulk or isochronous data endpoint and at most
one per direction. A bidirectional alternate uses the same transfer type
in both directions.

`activate` opens the channel before the first transfer. Different data
interfaces can remain active at the same time. `idle` returns them to
alternate zero and releases them. This deactivates the device's protocol
stack when alternate zero has no endpoints. If a reset fails, retry `idle`.

### Isochronous batches

```text
USB2CDC iso-info DEVICE INTERFACE ALTERNATE in|out
USB2CDC receive-iso DEVICE INTERFACE ALTERNATE PACKETS FILE
USB2CDC send-iso DEVICE INTERFACE ALTERNATE PACKETS FILE
USB2CDC duplex-iso DEVICE INTERFACE ALTERNATE PACKETS BATCHES SEND_FILE RECEIVE_FILE
```

`iso-info` reports the slot stride and maximum payload in the selected
direction without changing the alternate. The file starts with one
little-endian 16-bit length for each service interval, followed by one
fixed-stride slot per interval. Its exact size is `PACKETS * (2 + stride)`.
For send, each length must be between zero and the endpoint's payload
capacity. For receive, zero means an empty interval and `0xFFFF` means
the host controller marked the interval as failed. Bytes beyond the
returned payload in each slot are zero. The Shell tool saves a capture
only when the whole USB request completes successfully. A failed send
may already have sent earlier intervals.

The SDK uses `USB2_CDC_ISO_INFO` to discover the stride and capacity and
`USB2_CDC_ISO_RECEIVE` or `USB2_CDC_ISO_SEND` with the interval count in
`Value`. On successful transfer, `actual` is the record's full size.
Count is limited to 254, and the complete record must fit within 65,535
bytes. The host controller's schedule can impose a smaller limit.
The USB timeout starts when the controller activates the request and is
two seconds plus the scheduled interval span. Queue wait is additional.
If the controller rejects a schedule, try fewer intervals.

`duplex-iso` submits IN and OUT together and keeps up to two requests
queued per direction while moving through the files. Both directions use
the same interface, alternate and service interval. Each file contains
`BATCHES` consecutive records of `PACKETS` intervals, using the stride for
that direction. Choose up to 255 batches, a span of at most 28 seconds,
and at most 16 MiB for both files combined. The host controller determines
whether queued batches run without gaps and when the directions start.
The CDC worker handles the duplex exchange as one command. It drains both
directions on failure or disconnect, and the Shell saves the incoming
file after the full exchange succeeds. Earlier OUT batches may have been
transmitted if an exchange fails.

For `USB2_CDC_ISO_DUPLEX`, put the batch count in `Request` and the
interval count per batch in `Value`. Use one buffer with the outgoing
records followed by space for all incoming records. On success, `actual`
is the entire buffer size. Applications supply the ISDN link protocol.

### ISDN Protocol Data Wrapper

```text
USB2CDC send-wrapper DEVICE INTERFACE ALTERNATE FILE
USB2CDC receive-wrapper DEVICE INTERFACE ALTERNATE LIMIT FILE
```

Use these bulk commands on a USB terminal that advertises wrapper use
after negotiating the protocol. Each file holds one complete record.
Its four-byte header contains the total length as little-endian U16,
followed by the destination and source protocol IDs. Use source zero when
the protocol does not need it. Receive preserves record order and returns
the IDs for application dispatch. A short buffer reports the required
size and leaves the record pending for retry. A quiet bulk read times out
after two seconds. Ctrl-C cancels a waiting read. If a partial transfer
loses the framing boundary, the affected interface requires `idle` and
protocol re-establishment before retry. Use `idle` before switching
between wrapped and raw reads on the same interface.

The SDK uses `USB2_CDC_WRAPPER_SEND` and `USB2_CDC_WRAPPER_RECEIVE`.
Physical device testing is pending.

### Continuous isochronous streaming

```text
USB2CDC stream-iso DEVICE INTERFACE ALTERNATE PACKETS SEND_FILE RECEIVE_FILE
USB2CDC stream-iso-in DEVICE INTERFACE ALTERNATE PACKETS RECEIVE_FILE
USB2CDC stream-iso-out DEVICE INTERFACE ALTERNATE PACKETS SEND_FILE
USB2CDC stream-iso-split DEVICE IN_INTERFACE IN_ALT OUT_INTERFACE OUT_ALT PACKETS SEND_FILE RECEIVE_FILE
USB2CDC stream-atm DEVICE INTERFACE ALTERNATE PACKETS RECEIVE_FILE
```

`stream-iso` reads and writes one record at a time using the same record
format as `duplex-iso`. The send file can contain any number of complete
records. The driver starts after buffering four records or reaching EOF.
It schedules up to two batches per direction and reuses the four record
pairs as the application supplies OUT data and consumes IN data. EOF at a
record boundary drains the submitted batches. The Shell opens the
receive file when the first record arrives or the empty stream succeeds.
Ctrl-C cancels outstanding USB requests between callbacks. A blocking
Shell read or write can delay cancellation until that call returns.
Already written records stay in the receive file, and OUT records already
on the bus can reach the device.

The Shell `stream-iso` duplex form uses isochronous IN and OUT endpoints
with the same service interval. Continuous scheduling uses EHCI, OHCI, UHCI,
or xHCI with Contiguous Frame ID capability. xHCI accepts up to 127
intervals per batch to keep two batches in each endpoint's transfer ring.
It also requires each batch to cover at least the controller's isochronous
scheduling threshold, rounded up to milliseconds, plus one millisecond.
Each direction starts independently and chains batches at its own
service interval. Controller limits depend on device speed, endpoint capacity
and the service interval span of two batches. For example, an EHCI
full-speed IN endpoint must fit within four 188-byte splits. The driver
checks these fixed limits before calling the application. A missed
continuation ends the stream with a scheduling error. If the controller
cannot schedule two batches or the application cannot keep up, adjust
`PACKETS` to fit the controller and application
latency. Individual IN interval failures still appear as `0xFFFF` length
entries in the incoming records.

SDK callers pass a `struct USB2_CDCISOStream` to `Control` using
`USB2_CDC_ISO_STREAM` and the interval count in `Value`. Set `Request` to
`USB2_CDC_STREAM_DUPLEX` (zero) for the original two-way stream,
`USB2_CDC_STREAM_IN` or `USB2_CDC_STREAM_OUT` for one direction, or
`USB2_CDC_STREAM_SPLIT` for IN and OUT interfaces described by the same
ISDN USB terminal. For a split stream, `DataInterface` and `Alternate`
select IN. Put the OUT interface in the low byte of `Reserved` and the
OUT alternate in its high byte. Both endpoints in a two-way stream must
use the same service interval. `Produce` fills an OUT record and returns
`USB2_CDC_STREAM_BATCH`, `USB2_CDC_STREAM_END` or `USB2_CDC_STREAM_ERROR`.
`Consume` receives the next completed IN record and returns true to accept
it. For IN-only, `Produce` receives a null pointer and size zero to request
another batch or end the stream. For OUT-only, `Consume` can be null.
Callbacks execute in the caller's task and get the appropriate record
size. Keep each callback prompt so the four record pairs can be
reused in time. Record pointers are valid only during the callback.
`Control` handles Ctrl-C after the active callback returns. Detach can stop
the USB transfers while a callback is running, and `Control` waits for
that callback to return.
`actual` counts completed batches, including on a failed stream. IN
records count after `Consume` accepts them. The count saturates at the largest `U32`. Other commands for that
control interface return busy while it streams. Use `idle` afterward to
release the channel. Hardware timing and disconnect behavior remain to
be verified on a physical ISDN device.

## CAPI Control (02 05)

`USB2CDC read DEVICE 0x3A 0 64 FILE` reads the 64-byte CAPI 2.0
profile. Use `members` to see the simple or intelligent device model
and identify its paired `0A 00 93` data interface. Select the alternate
with two endpoints.

```text
USB2CDC send DEVICE INTERFACE ALTERNATE FILE
USB2CDC receive DEVICE INTERFACE ALTERNATE LENGTH FILE
USB2CDC idle DEVICE
```

Each file holds one complete CAPI message. Include the inline data
after a `DATA_B3_REQ` or `DATA_B3_IND` message. A message and its inline
data can total up to 131,070 bytes. If the receive buffer is too small,
retry with the required length shown by the tool. The message stays
available for retry.

One receive can wait indefinitely for the next message. While it waits,
another caller can send on the same interface and alternate or read the
profile or descriptors. Wait for the first receive to finish before
starting another or changing alternates. Once a message starts, each
USB read has a two-second timeout.

Use `idle` from another Shell to cancel a waiting receive. Cancellation,
malformed input, and USB transfer errors can make the stream boundary
uncertain. The driver reports an I/O error when this happens. Reconnect
the device to start a new session. `idle` and changing alternates can
also require reconnection when the driver has buffered part of the next
message.

Applications handle CAPI registration, simple-device management messages,
and ISDN call control. Physical testing is pending.

## ATM Networking Control (02 07)

Run `USB2CDC members DEVICE` to see the formats, statistics, and segment
limits. Format bits `0x02`, `0x04`, and `0x08` represent Types 1, 2, and 3.
Select a nonzero CDC Data alternate with IN and OUT endpoints. The
interface must also have an endpoint-free alternate 0. Use `send` or
`receive` for bulk data or a complete Type 1 cell or Type 2/3 segment
on an isochronous endpoint with one USB packet per service interval. An isochronous send splits the segment into
service intervals and adds an empty interval when the segment ends
exactly at capacity. An isochronous receive scans a bounded batch,
retains complete segments for short-buffer retry, and starts collecting
after observing a short interval. Framed receive requires room for a
synchronization interval and the longest advertised segment in one
batch. Use `stream-atm` to capture complete cells or segments across
consecutive batches on single-packet ISO IN. The file stores each frame as
a two-byte little-endian length followed by that frame. The SDK mode
`USB2_CDC_STREAM_ATM_FRAMED_IN` calls `Consume` once per completed frame
and counts capture batches in `Actual`. Use raw ISO streaming for
endpoints that perform multiple transactions per interval. Their record
length describes the whole interval.

Use `iso-info`, `send-iso`, `receive-iso`, or the streaming SDK for raw
service-interval records. An OUT slot length of zero schedules an empty
USB packet. Raw receive and framed receive each own the channel's
framing state until `idle` or an ATM format reset. For selector
`219:3`, data interface 5, and alternate 1, a Type 1 bulk exchange could
use these commands.

```text
USB2CDC activate 219:3 5 1
USB2CDC write 219:3 0x50 1
USB2CDC send 219:3 5 1 cells.bin
USB2CDC receive 219:3 5 1 106 received.bin
USB2CDC read 219:3 0x51 3 4 congestion.bin
```

`activate` reserves the alternate. The format request configures it
before enabling the bulk endpoints. Changing formats discards queued
traffic and can reset device counters. Repeat activation and format
selection after `idle` or an I/O failure that resets the channel.

- Type 1 sends and receives whole 53-byte ATM cells with the HEC
  placeholder. A timeout returns any complete cells already collected.
  A timeout before the first complete cell returns an I/O error.
- Type 2 uses a four-byte ATM header template without HEC and one or more 48-byte
  cell payloads. Type 3 uses a four-byte header and an AAL5 SDU or one OAM
  or RM cell payload. Send one segment per command. The driver consumes
  the short or zero-length packet ending each incoming segment. If the
  receive buffer is too small, retry with the reported size to retrieve
  the saved segment.

Request `0x51` takes the selector as VALUE. Selector 3 counts downstream
cells dropped due to USB congestion, 5 counts HEC errors, and 4 counts
AAL5 CRC errors on Type 3-capable devices. Optional selectors 1, 2, and 6
count upstream cells, downstream cells, and corrected HEC errors. Their
advertisement bits are `0x02`, `0x01`, and `0x04` respectively.
For advertised Type 3 VC statistics, use `0x52` with VALUE zero and a
file containing a one-byte VPI followed by a two-byte VCI. Then use
`0x53` selector 1 for upstream cells (bit `0x10`) or selector 2 for
downstream cells (bit `0x08`). Read both kinds of counters as four-byte
little-endian values. Optional encapsulated commands and responses use
`0x00` and `0x01`.

`USB2CDC notify DEVICE FILE [ENDPOINT]` saves one Network Connection
(`0x00`), Connection Speed Change (`0x2A`), or Response Available
(`0x01`) notification. If more than one eligible IN endpoint is
advertised, pass its address as ENDPOINT. The speed notification contains little-endian
32-bit downlink and uplink rates in bits per second after the header.

Applications handle ATM and AAL processing where required. The framed
receiver resynchronizes at a recorded short packet after an interval error.
Use `idle` and repeat ATM format selection before switching between raw
and framed capture. Physical device testing is pending.

## Wireless Handset Control (02 08 00)

`USB2CDC members DEVICE` lists the logical handset's subordinate
interfaces and their alternate settings. The WHCM function has no
endpoints or control requests of its own. Each subordinate function
can be used through the driver for its class. The `members` command
also shows paired interfaces for the other CDC subclasses.

## Device Management (02 09)

Send a binary file containing an AT command and its line terminator
with request `00`, value 0. For the default carriage-return terminator,
`AT` is the byte sequence `41 54 0D` in hexadecimal. The interface must
advertise a supported AT protocol or identify its external command set with
protocol `0xFE`. Use `members` for the maximum command size and the external
command set UUID when present. The driver bounds the payload by the
advertised maximum, which must be at least 256 bytes.
Use `notify` to wait for one eight-byte Response Available notification,
then read the encapsulated response with request `01`, value 0, and a
nonzero buffer length.

```text
USB2CDC write 219:3 0x00 0 command.bin
USB2CDC notify 219:3 notice.bin
USB2CDC read 219:3 0x01 0 256 response-1.bin
```

An AT response can span several reads. Save each chunk to a different
file and join them in order. An empty read means the device has no bytes
available at that moment. Device Management exchanges data through its
control requests and uses Interrupt IN for notifications. SDK callers
supplying fewer than eight bytes receive `USB2_CDC_SHORT_BUFFER` with
`Actual` set to eight before USB I/O. Physical device testing is pending.

## Mobile Direct Line Model (02 0A)

`members` shows the MDLM model GUID, each Detail descriptor's type and
hexadecimal bytes, and the CDC Union's data interfaces. Use the model's
specification for control request codes `0x60`–`0x7F` and notification
codes `0x40`–`0x5F`. [USB-IF WMC 1.1 specifications](https://www.usb.org/document-library/class-definitions-communication-devices-12)

`notify` saves one complete notification, including its CDC header,
when the default control alternate exposes a single interrupt IN endpoint.
`send` and `receive` transfer raw bytes on the selected bulk data interface
and alternate setting. Applications interpret the GUID, Detail bytes, and
model-specific messages. Physical device testing is pending.

## OBEX (02 0B 00)

Use `members` to find the paired data interface, plus the optional OBEX
role, service UUID and service version. Use `activate` with
a nonzero alternate that has one bulk IN and one bulk OUT endpoint.
`send` accepts one complete OBEX packet.
`receive` reads one complete packet using the length in the OBEX header.
If the output buffer is too small, retry with a larger buffer.
`idle` ends the transport session by returning the data interface to
alternate setting zero. If it reports a USB I/O error, retry `idle`.
A receive timeout before any header bytes arrive leaves the channel
armed for a new receive. Ctrl-C cancels a pending OBEX read. After a malformed packet or an interrupted
frame, confirm the reset with `idle`, then run `activate` and start a
fresh OBEX session. The application supplies the OBEX requests and object headers
for its session. Physical device testing is pending.
