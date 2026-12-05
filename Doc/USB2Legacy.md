# USB2Legacy

## ActiveSync (EF 01 01)

`USB2Legacy activesync` lists interfaces with the ActiveSync class code
and a bulk endpoint pair. On a device that declares the class at device
level, the list includes its bulk interfaces for explicit selection.

```text
USB2Legacy activesync INDEX INPUT OUTPUT LIMIT [PAIR]
```

The tool opens the selected interface for one exchange, sends the
line-control request that starts the legacy ActiveSync transport, and
then transfers binary data. Use `-` for INPUT to skip writing or
`0` for LIMIT to skip reading. PAIR is the zero-based endpoint pair
index. It defaults to the second pair if the interface has two pairs.
The calling application supplies the ActiveSync session protocol.

## Palm Sync (EF 01 02)

`USB2Legacy palm` lists Palm Sync devices. Start HotSync on the handheld
first if its USB sync interface only appears during a session.

```text
USB2Legacy palm INDEX INPUT OUTPUT LIMIT [PAIR]
```

The tool queries Palm connection information and selects the reported
HotSync endpoints when available. Supply PAIR to use a descriptor-order
endpoint pair instead. The tool
sends the Palm close notification after the exchange. The calling
application supplies the Palm HotSync protocol.

## Wireless USB Wire Adapter (EF 02 02)

`USB2Legacy wamp` lists Host Wire Adapter interfaces on WAMP devices
and visible Device Wire Adapter Control/Data interfaces, including
devices identified only by their interface class.
`USB2Legacy wamp INDEX` shows the wire adapter descriptor.
`USB2Legacy wamp INDEX RPIPE` reads a remote-pipe descriptor from the
adapter. RPIPE is zero-based. `USB2Legacy wamp INDEX status` reads the
adapter's enabled and reset state. Add a remote-pipe index to read that
pipe's configured, idle, and paused flags.

`USB2Legacy wamp INDEX enable`, `disable`, and `reset` send the corresponding
adapter feature requests. Use `status` to check the resulting state.

```text
USB2Legacy wamp INDEX descriptor RPIPE FILE
USB2Legacy wamp INDEX configure RPIPE FILE
USB2Legacy wamp INDEX abort|pipe-reset|pause|resume RPIPE
USB2Legacy wamp INDEX read RPIPE LIMIT OUTPUT
USB2Legacy wamp INDEX write RPIPE INPUT
USB2Legacy wamp INDEX control RPIPE SETUPFILE [FILE]
USB2Legacy wamp INDEX probe RPIPE
USB2Legacy wamp INDEX port PORT [reset | ack FEATURE]
USB2Legacy wamp INDEX port-event
```

`descriptor` saves the 28-byte RPipe descriptor in USB byte order.
`configure` loads a descriptor for the selected pipe. Keep its index,
request count, capability bits, and any fixed block count. The pipe must
be idle or unconfigured. Abort or finish traffic before using `pipe-reset`.
On a visible Device Wire Adapter, `port` reports the status and change
bitmaps of a downstream port. Port numbers start at one. Use `port-event`
to read one notification transfer and query the ports it names. Use it with
no remote-pipe transfer in progress. `port PORT reset` requests a reset and
reports the immediate status. The reset can still be in progress. Use
`port PORT ack FEATURE` to clear one change. USB feature selectors 16–20
acknowledge connection, enable, suspend, over-current, and reset changes
respectively.

The transfer commands use a configured pipe that already targets a device.
`read` and `write` accept bulk and interrupt pipes of the matching direction.
`control` needs a binary eight-byte USB setup packet. If its data length is
nonzero, supply a file for the input or output according to the setup packet
direction. The tool submits one transfer at a time, follows the adapter's
segment results, and stops a read on a short segment. The segment exchange
has a 15-second budget and a limit of 1 MiB or 128 segments. Setup, file I/O,
and cleanup are outside that budget. On interruption or failure, the
tool tries to clear any USB endpoint stall before aborting the remote
pipe. If the abort succeeds and the stream has known framing, the tool
allows up to one second to drain an unread result or payload. Reset the
adapter before retrying if the tool cannot synchronize the result stream.

`probe` reads and displays the downstream device descriptor, configuration
descriptors, interface alternates, and endpoints. First configure an idle
remote pipe targeting endpoint zero of the addressed device. The probe
uses read-only descriptor requests. Each request has the transfer budget
described above. The probe does not publish devices to the USB2 stack.

These controls operate on USB-visible Wire Adapter interfaces. Radio
association, automatic downstream device publication, and Device Wire
Adapter isochronous streaming still require a Wireless USB host backend.
Physical testing is pending.
[Wireless USB 1.0, chapter 8](https://studylib.net/doc/18886786/wireless-universal-serial-bus-specification)

## Wireless USB Cable-Based Association (EF 03 01)

```text
USB2Legacy cbaf
USB2Legacy cbaf INDEX
USB2Legacy cbaf INDEX get DATAINDEX FILE
USB2Legacy cbaf INDEX send DATAINDEX FILE
USB2Legacy cbaf INDEX associate CONTEXT BANDMASK
```

The first command lists association interfaces. Selecting one displays
its association request table. Use the advertised data index for
`get` or `send`. The tool reads an association request into a file or
sends an Association Models Supplement response from a file.

`associate` performs host-information exchange and provisions the device
over the cable. Supply a binary 48-byte connection context in USB byte
order, with the host ID, device ID, and secret connection key in that
order, each 16 bytes. Obtain these values from the Wireless USB host that
will use the association. Give that host's 16-bit band-group mask, for
example `0x0001`. The command verifies that the device shares a band
group before sending the key. It can replace an existing context for that
host ID, including one reporting a different device ID. Use a fresh
connection key when re-associating. The host still needs to establish the wireless session. Physical
testing is pending.
[USB-IF Wireless USB connection context storage](https://www.usb.org/sites/default/files/WUSB_host_connection_context_v1.0.pdf)

## USB Content Security (0D 00 00)

```text
USB2Legacy content
USB2Legacy content INDEX
USB2Legacy content INDEX get CHANNEL
USB2Legacy content INDEX set CHANNEL METHOD
USB2Legacy content INDEX notify
USB2Legacy content INDEX watch [COUNT]
USB2Legacy content INDEX dtcp CHANNEL {get-command|get-response|get-data} FILE LENGTH
USB2Legacy content INDEX dtcp CHANNEL {put-command|put-response|put-data} FILE
```

The first command lists Content Security interfaces and indicates when
none of the interface's cached alternates passes validation. Selecting an
index displays the first valid cached alternate, its version, channels,
and advertised methods. For AVData targets the check resolves the
AVControl interface and alternate. Commands that communicate with the
device use its active alternate. USB2Analyzer also decodes the class
descriptors.

`get` reads a channel's active method. `set` selects an advertised method.
Method ID `0` deactivates the selected method. `notify` passively captures one
event from the optional Interrupt IN endpoint. `watch` follows valid
channel change requests and reports method-specific events, including
pending DTCP requests. It stops at Ctrl+C, disconnect, an invalid event
or transfer error, or the optional event count. Exiting `watch` leaves
the selected method in place.

The `dtcp` diagnostic exchanges raw CSM-2 payloads on a channel with method
`2` active. Use `get-command`, `get-response`, or `get-data` with a new output
file and a maximum length in bytes. Use `put-command`, `put-response`, or
`put-data` with an input file. End the watch before running a separate
DTCP command so it can claim the interface. DTCP and HDCP authentication,
provider provisioning, and protected playback remain pending. Hardware
validation is pending.

[USB-IF Content Security specification](https://www.usb.org/sites/default/files/ContentSecurity_v2.0.pdf)

## Personal Healthcare (0F 00 00)

```text
USB2Legacy phdc
USB2Legacy phdc INDEX
USB2Legacy phdc INDEX exchange INPUT OUTPUT LIMIT [PAIR]
USB2Legacy phdc INDEX alternates
USB2Legacy phdc INDEX alternate NUMBER
USB2Legacy phdc INDEX session raw|metadata|resume-raw|resume-metadata
USB2Legacy phdc INDEX raw-send ENDPOINT INPUT
USB2Legacy phdc INDEX raw-receive ENDPOINT LIMIT OUTPUT
USB2Legacy phdc INDEX metadata on|off
USB2Legacy phdc INDEX send ENDPOINT QOS METADATA INPUT [INPUT ...]
USB2Legacy phdc INDEX receive ENDPOINT LIMIT PREFIX [[zlp] LENGTH ...]
USB2Legacy phdc INDEX interrupt ENDPOINT LIMIT OUTPUT
```

List interfaces first, then select one to show its active alternate
setting, message format, capabilities, pending-endpoint bitmap, and
advertised version 1 QoS bins, static endpoint metadata, and IEEE 11073
specialization IDs. Use `alternates` to see which advertised settings have
usable PHDC descriptors. Reselect the index if connected devices change
between Shell invocations. Capability bit `0x01` indicates metadata
support. `exchange` moves one raw request and response over bulk pipes.
Use `-` for INPUT to skip writing or `0` for LIMIT to skip reading.
PAIR defaults to zero and selects the corresponding ordinal in each direction,
using descriptor order. Use `raw-send` or `raw-receive` to address one bulk
endpoint directly. Use these commands with metadata off, the initial device state.

On a device that advertises metadata support, use `metadata on` before
`send` or `receive`. The mode stays set on the interface across commands.
Drain pending bulk and interrupt data in the current mode before switching
modes. Use `metadata off` before returning to raw exchange or selecting a
different alternate setting.

Use the listed endpoint address, such as `0x02` for Bulk OUT or `0x81`
for Bulk IN. Select one advertised QoS bit, such as `0x08`, for `send`.
Pass an opaque metadata file or `-` for no metadata. Metadata can occupy
up to 255 bytes or the endpoint's maximum packet size minus 21 bytes,
whichever is smaller. Each input file must contain 1 to 65,535 bytes.
Up to 255 input files can share a preamble.
`receive` waits for one group, prints its QoS, and saves the opaque data
to `PREFIX.metadata` and transfers to `PREFIX.001`, `PREFIX.002`, and so on.
`LIMIT` sets the largest accepted data transfer in bytes, from 1 to
65,535. By default, the tool reads each transfer through its short or
zero-length packet. For a peer that sends known lengths without those
terminators, supply one `LENGTH` per transfer in the group. Prefix those
lengths with `zlp` if the peer terminates packet-aligned transfers with a
zero-length packet. Each USB read can wait up to two seconds. Use a fresh
output prefix for each receive.
A failed group can leave files already written.
`interrupt` reads one packet from the selected Interrupt IN endpoint in
either mode and saves it to `OUTPUT`.

### Bidirectional session

The session claims the selected interface until it exits. Use `raw` or
`metadata` to establish the mode on a device with no pending transfers.
Every session must start at a clean group boundary in both directions.
If a previous client abandoned a group and its recovery is uncertain,
reconnect or reset the device before starting. Get Data Status reports
device-held data and cannot detect a device waiting for the remainder of
an OUT group. Use `resume-raw` or `resume-metadata` when you know the
device's current mode and want to leave it set, including when it already
has data queued. A device without the metadata feature can start directly
in `raw`. The device's mode stays set when the session exits.

The tool reads one command per line from standard input and flushes each
reply to standard output. Endpoint and QoS values accept decimal or
`0x`-prefixed hexadecimal. Paths are the remainder of the line after
the required arguments, so they can contain spaces.

| Command | Behavior |
| --- | --- |
| `next OUTPUT` | Poll every IN endpoint with Get Data Status and save one event. The tool rotates among pending endpoints. |
| `frame IN short LIMIT` | Read Bulk IN payloads through a short or zero-length packet and reject transfers larger than LIMIT. This is the default with LIMIT 65535. |
| `frame IN exact LENGTH` | Read exactly LENGTH bytes from a peer that omits an extra zero-length packet. |
| `frame IN zlp LENGTH` | Read exactly LENGTH bytes, including the terminating zero-length packet when LENGTH is packet-aligned. |
| `begin OUT COUNT QOS METADATA` | In metadata mode, send a preamble for 1 to 255 subsequent writes. Use `-` for no opaque metadata. |
| `write OUT INPUT` | Send one payload, with a zero-length packet for packet-aligned writes. |
| `write-exact OUT INPUT` | Send one payload with the exact file length and omit the extra zero-length packet. |
| `quit` | End the session. End of input also closes it. |

The initial reply is `ready`. Each `next` returns
`metadata EP COUNT QOS SIZE`, `data EP SIZE`, or `idle` if polling finds
no pending event within approximately two seconds. Sizes and counts are
decimal. Endpoint and QoS values are prefixed with `0x`. A metadata event writes its opaque bytes to
OUTPUT. Expect COUNT later data events for that endpoint. You can send a
reply between any two `next` commands, including between payloads in the
same receive group. A frame setting applies to Bulk IN payloads from one
endpoint and can change between payloads. Preambles and interrupt data
are read one packet at a time. Use a fresh output path to preserve an
earlier capture.

`frame`, `begin`, and the write commands reply `ok` on success. In
metadata mode, write to the same endpoint used by `begin`. Write files
must contain 1 to 65,535 bytes. Short framing can also receive an empty
payload as a standalone zero-length packet.

A rejected command replies `error command` and leaves the session open.
An incomplete or oversized command line replies `error command-line`
and ends it. An I/O or framing failure replies `error transport` and
ends it. Ctrl-C interrupts polling and in-flight endpoint transfers.
An interactive console also handles Ctrl-C and detach while waiting for
commands. With redirected input, close the input stream to release a
session waiting for a command. The tool attempts to reset incomplete
metadata groups on exit. Reconnect or reset the device if recovery fails.

The session treats healthcare payloads as opaque bytes. Applications that
use IEEE 11073-20601 still need to handle association, configuration, and
measurement messages. Physical device testing is pending.
[USB-IF Personal Healthcare 1.0 and errata](https://www.usb.org/document-library/personal-healthcare-rev-10)

## USB Type-C Bridge (12 00 00)

```text
USB2Legacy bridge
USB2Legacy bridge INDEX
USB2Legacy bridge INDEX capabilities
USB2Legacy bridge INDEX connector-capabilities CONNECTOR
USB2Legacy bridge INDEX status CONNECTOR
USB2Legacy bridge INDEX watch COUNT [SECONDS]
USB2Legacy bridge INDEX reset
USB2Legacy bridge INDEX billboard [COUNT]
USB2Legacy bridge INDEX source-pdo CONNECTOR
USB2Legacy bridge INDEX source-pdo CONNECTOR OFFSET COUNT
USB2Legacy bridge INDEX source-pdo-advertised CONNECTOR [OFFSET COUNT]
USB2Legacy bridge INDEX source-pdo-maximum CONNECTOR [OFFSET COUNT]
USB2Legacy bridge INDEX sink-pdo CONNECTOR
USB2Legacy bridge INDEX sink-pdo CONNECTOR OFFSET COUNT
USB2Legacy bridge INDEX partner-source-pdo CONNECTOR
USB2Legacy bridge INDEX partner-source-pdo CONNECTOR OFFSET COUNT
USB2Legacy bridge INDEX partner-sink-pdo CONNECTOR
USB2Legacy bridge INDEX partner-sink-pdo CONNECTOR OFFSET COUNT
```

`watch` accepts 1–64 events and a timeout of 1–120 seconds (default 30).
Ctrl+C ends the watch. Each connector event prints the change bits, their
names, and live status. The tool fetches the relevant Source PDOs on
provider-capability changes and retrieves saved PPM error details. It
acknowledges a connector after retrieving its details. Cleanup can process
additional events already delivered, including changes reported during
restoration of command-completion-only notifications.

`reset` sends `PPM_RESET`, waits for Reset Completed, and enables
command-completion notifications. Use it to recover an unconfirmed PPM
state when this host owns the bridge. Reset discards prior notifications
on the bridge and can affect platform power policy.

`billboard` waits up to 30 seconds for 1–64 Billboard changes (default 1).
Each four-byte notification triggers a live BOS read and reports the
advertised modes and their configuration status. The USB interrupt
transfer acknowledges the Billboard event. The tool disables Billboard
notifications on exit while the bridge remains attached. The command
also works with a Billboard-only bridge. On a mixed bridge, leave PPM
command completion enabled if the bridge is already sending PPM events
as they are handled through the same endpoint.

USB2Analyzer names class `12 00 00` and checks the Bridge capability and
Interrupt IN endpoint. USB2Legacy requires a standalone Full or High Speed
interface with the capability immediately after alternate zero. It accepts
both the seven defined endpoint descriptor bytes and the nine-byte
length printed in Bridge 1.1 Table 3-2. The connector mask uses bit
positions. For example, `000A` advertises connectors 1 and 3.
`capabilities` shows the platform's connector
count, raw attributes, power sources, and the USB Type-C revision. It shows
the Battery Charging and Power Delivery revisions when the bridge advertises
those features. `connector-capabilities` reports supported
modes, power roles, and role swaps for an advertised connector. `status`
reports the connector's current attachment, named power mode, and
reported partner type and flags. Attached PD connections include the raw
Request Data Object, source PDO position, and capability mismatch flag. Attached providers include the power limitation flags.
`source-pdo` reads the first current local Source Power Data Object
when the bridge advertises Power Delivery and the connector can supply
power. `sink-pdo` reads the first local Sink Power Data Object when the
bridge advertises Power Delivery and the connector can consume power.
Both commands report the raw 32-bit value or an empty result.
Pass `OFFSET COUNT` to either command to request one page of local PDOs.
The offset is zero-based (0–255) and the count is 1–14, up to the last addressable entry.
The bridge may return fewer entries or none. The command prints each
returned PDO with its zero-based index and raw 32-bit value.

`source-pdo-advertised` reads the local Source capabilities advertised
during negotiation. It checks for a connected port partner first.
`source-pdo-maximum` reads the connector's maximum supported Source
capabilities. Both accept the same optional page parameters as `source-pdo`.

`partner-source-pdo` reads the first Source PDO from the attached
partner. It checks live status first and proceeds when the local
connector is consuming power from a USB PD partner. It prints one
raw 32-bit PDO or reports an empty result. With `OFFSET COUNT`, it reads
one page using an offset of 0–255 and a count of 1–14. The bridge may
return fewer entries, including an empty page. Attachment and role can
change between the status check and the PDO read.

`partner-sink-pdo` reads Sink PDOs when the local connector is supplying
power to an attached USB PD partner. It accepts the same first-PDO and
page forms.

All PDO commands show the raw word. Fixed and Variable Supply
objects report voltage in mV and current in mA. Battery objects report
the voltage range in mV and power in mW. Source PDOs report maximum
current or power. Sink PDOs report operating current or power.

Local and partner Source queries also show the SPR PPS voltage range,
maximum current, and whether the PDO reports a power limit. SPR AVS
Source PDOs show the maximum current for each advertised voltage range
and the peak current code. Other augmented PDOs are shown as raw words.

Live queries request command-completion notifications. Queries and
watches share bounded I/O, halt recovery, and PPM command recovery.
Cleanup can wait for a late reply or acknowledgment and can cancel a
pending command before it has been acknowledged. The tool reports
unconfirmed state when recovery cannot determine the outcome. It prints
valid error details even when the acknowledgment is unconfirmed.
Acknowledging `GET_ERROR_STATUS` clears the saved error on the bridge.
For asynchronous errors without a connector number, the tool reads and
acknowledges the error status. Bridge 1.1 defines a connector ACK only
for a notification with an indicated connector.

Run live commands when USB2 owns host-side policy for the bridge.
PAM authentication, PFUM firmware update, and a persistent policy service
with suspend, remote wake, and resume remain pending. Bridge 1.1 reserves
both connector reset and cable properties. For a supported native UCSI
controller, use [USB2TypeC CABLE](USB2TypeC.md).
Physical bridge testing is pending.
[USB Type-C Bridge Class Specification v1.1](https://www.usb.org/document-library/usb-type-cr-bridge-specification-v11)

## MCTP over USB (class 14)

```text
USB2Legacy mctp
USB2Legacy mctp INDEX get-eid OWNER
USB2Legacy mctp INDEX get-uuid OWNER EID
USB2Legacy mctp INDEX get-network-id SOURCE-EID PEER-EID
USB2Legacy mctp INDEX get-types OWNER EID
USB2Legacy mctp INDEX get-version OWNER EID [TYPE]
USB2Legacy mctp INDEX get-rate-limit OWNER EID
USB2Legacy mctp INDEX get-vendor-support OWNER EID
USB2Legacy mctp INDEX get-routing-table OWNER EID [HANDLE]
USB2Legacy mctp INDEX discover OWNER EID
USB2Legacy mctp INDEX recovery-actions OWNER EID
USB2Legacy mctp INDEX recover-transport OWNER EID
USB2Legacy mctp INDEX endpoint
USB2Legacy mctp owner OWNER FIRST LAST
USB2Legacy mctp bridge OWNER FIRST LAST
USB2Legacy mctp INDEX send|send-13 PACKET
USB2Legacy mctp INDEX send-frames|send-frames-13 FRAMES
USB2Legacy mctp INDEX receive FRAMES
```

The tool handles high-speed non-spanning interfaces `14/00/01` and
`14/01/01` and packet-spanning interfaces `14/02/01` and `14/03/01`.
Spanning works with bulk-capable USB speeds, including Full Speed. The
tool selects a matching alternate and restores the previous one when
it closes a still-connected interface.

`send` adds a USB binding header to one binary MCTP transport packet.
`send-frames` accepts already framed packets with the same destination.
On non-spanning interfaces those commands use the original eight-bit
length. Use `send-13` or `send-frames-13` for current non-spanning
devices that accept larger packets. The aggregate must fit in one
512-byte USB packet in either non-spanning format. The spanning
interfaces always use the current 13-bit length, up to 8191 bytes per
frame, with a 1 MiB Shell limit per transfer. `receive` saves one
validated transfer with its binding headers intact.

Use the local bus owner's EID for `OWNER`. Both `OWNER` and an explicit
endpoint `EID` must be in the range 8 through 254 and distinct from each
other. `get-eid` queries the directly attached endpoint and reports 0 if
it is unassigned. It shows the endpoint role, dynamic or static EID
type, and raw Endpoint Type byte.
[DMTF DSP0236 §12.5](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=72)

Pass the current assigned EID to `get-uuid` to read
and display the hyphenated UUID through the selected interface. The query
leaves EID assignments unchanged. Physical UUID query testing is pending.
[DMTF DSP0236 §12.6](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.2.pdf#page=73)

`get-network-id` queries the network UUID from a directly attached,
assigned peer that exposes it, typically the network's topmost bus
owner. Pass the local source EID and the assigned peer EID. Both must be
distinct and between 8 and 254. The query leaves EID assignments unchanged.
[DMTF DSP0236 §12.17](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=87)

`get-types` uses that assigned EID to list the endpoint's message types
on the selected USB interface. It accepts a single MCTP control response
packet and reports the type codes beyond MCTP control itself. The
standalone query requires an interface that the running bus owner or
another client has not claimed.
[DMTF DSP0236 §12.8](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=77)

`get-version` lists versions reported by an assigned endpoint, in the
order returned. The default selector, `0xFF`, requests MCTP base versions.
Use `0x00` for control protocol versions or a message type through `0x7D`
for its specification versions. It accepts up to 14 entries in a single
control response packet on an unclaimed interface. The query leaves the
endpoint's assignment in place.
[DMTF DSP0236 §12.7](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=74)

`get-rate-limit` queries an already assigned endpoint on an unclaimed
interface. It displays the endpoint's advisory receive buffer and rate,
transmit limiter capabilities, supported rates and burst size, and
current transmit settings. This read-only control command leaves the
endpoint's assignment and limiter settings in place.
[DMTF DSP0236 §12.20](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=89)

`get-vendor-support` lists the vendor-defined capability sets of an
assigned endpoint on an unclaimed interface. It reports each PCI vendor
ID or IANA enterprise number and its raw 16-bit capability value. The
query follows the peer's selectors from zero and prints entries as they
arrive. A failed later exchange leaves the earlier entries in the Shell
output and returns failure.
[DMTF DSP0236 §12.9](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=78)

`get-routing-table` reads one page from a directly attached, assigned
MCTP bridge or bus owner. Start with the default handle of zero. If the
tool prints a next handle, pass that value in the next invocation.
Each entry includes its EID range, type, port, binding, medium, and
raw physical address.
[DMTF DSP0236 §12.13](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.3.3.pdf#page=84)

If this host owns the MCTP bus, use `discover` with an unused EID to
prepare that interface for discovery, assign its ID with the standard
Set Endpoint ID operation, and verify the resulting ID. This can change an
existing assignment from the same bus. If verification fails after Set,
use `get-eid` to check the device's current state.
After reconnecting, run `USB2Legacy mctp` again to identify the interface's
current index before assigning its EID. Each invocation opens and releases
its own USB resources. After a response timeout, allow six seconds before
repeating the command so the peer's old transaction can expire.

`recovery-actions` queries an assigned peer for transport-level recovery
support. `recover-transport` requests that recovery when the peer
advertises it. This can flush pending MCTP traffic at that endpoint.

`owner` discovers unclaimed interfaces and assigns EIDs from the
inclusive range `FIRST` to `LAST`, excluding its own EID. It answers
Discovery Notify and basic control queries, reopens failed USB links,
and periodically checks assigned EIDs. Dynamic leases can survive a
reconnect when the USB port, VID:PID, interface number, and nonzero
endpoint UUID match. Confirmed static IDs stay reserved. The command
reviews dynamic leases after at least five seconds and confirms absence
before reuse. Choose a pool that is free on the network.

`bridge` adds forwarding between verified USB routes, including
confirmed contiguous pools allocated to downstream bridges. It supplies
Resolve Endpoint ID on the same USB bus, Query Hop, and routing table
responses, and refreshes same-bus route information on downstream
bridges with a confirmed pool. Dynamic pool growth and release, and
bridging under a USB-device bus owner, are still pending.

`endpoint` claims one interface and requests an EID from the attached
USB device acting as bus owner. It accepts address assignment, responds
to discovery and capability queries, and can reset its local MCTP
message state on request. The command operates as a simple endpoint.

All three modes run until Ctrl-C and expose a local Exec message port
defined by `SDK/include/devices/usb2mctp.h`. A client claims the port
for its session, sends and receives complete messages up to 4096 bytes,
and releases its claim when done. Use the same reply port and claim
token for every request. The API uses the baseline 64-byte transmission
unit and handles message packetization, assembly and tag ownership.
Applications provide their own higher-layer protocol. Hardware
validation is pending.

[DMTF DSP0283 1.1.1](https://www.dmtf.org/sites/default/files/standards/documents/DSP0283_1.1.1.pdf) · [DMTF DSP0236 1.4.0](https://www.dmtf.org/sites/default/files/standards/documents/DSP0236_1.4.0.pdf)

## USB I3C (3C 00 00)

```text
USB2Legacy i3c
USB2Legacy i3c INDEX capabilities [FILE]
USB2Legacy i3c INDEX targets [FILE]
USB2Legacy i3c INDEX target-details
USB2Legacy i3c INDEX buffer-available
USB2Legacy i3c INDEX init
USB2Legacy i3c INDEX init-table FILE [MODE]
USB2Legacy i3c INDEX retry-init
USB2Legacy i3c INDEX retry-init-table FILE [MODE]
USB2Legacy i3c INDEX discover
USB2Legacy i3c INDEX address OLD NEW
USB2Legacy i3c INDEX target-config ADDRESS FLAGS MAX-IBI-BYTES
USB2Legacy i3c INDEX target-config-clear ADDRESS
USB2Legacy i3c INDEX feature FEATURE on|off
USB2Legacy i3c INDEX credits ADDRESS add|subtract COUNT
USB2Legacy i3c INDEX credits-drain ADDRESS
USB2Legacy i3c INDEX notify
USB2Legacy i3c INDEX watch
USB2Legacy i3c INDEX read ADDRESS LENGTH OUTPUT
USB2Legacy i3c INDEX write ADDRESS INPUT
USB2Legacy i3c INDEX transfer ADDRESS write INPUT read LENGTH OUTPUT
USB2Legacy i3c INDEX bus MODE RATE [error-policy N] COMMAND [COMMAND ...]
USB2Legacy i3c INDEX handoff ADDRESS OUTPUT
USB2Legacy i3c INDEX vendor INPUT OUTPUT LIMIT
USB2Legacy i3c INDEX exchange INPUT OUTPUT LIMIT
USB2Legacy i3c INDEX drain|abort|cancel|resume|raw-finish|reset
```

The first command that opens an uninitialized function selects USB alternate
setting zero and records the session under `ENV:USB2`. `reset` repeats that
USB function initialization and clears the outstanding bulk request record.
It can reset the downstream bus state. Use exclusive control of the bridge.

`init` runs controller-selected address assignment for a software-triggered
controller that knows its targets. For a bridge that advertises automatic
initialization, it waits for the bridge to finish. `init-table` supplies the
binary USB I3C Target Device Table for controllers that need host information.
The mode defaults to 0 for controller-selected assignment. Mode 1 selects
ENTDAA and mode 2 uses known static addresses as dynamic addresses. The
`retry-init` and `retry-init-table` variants disable the bus before trying
again. A successful initialization fetches the updated target table.

`discover` triggers discovery on an active 1.1 controller. `address` changes
one listed I3C target address and checks the address-change result.
`target-config` uses bits 0–3 for interrupt rejection, controller-role request
rejection, IBI timestamping and finishing an IBI after credits reach zero.
A zero payload limit means unlimited on the bridge. The `feature` names are `ibi`, `hot-join`, `handoff`,
`ibi-wake`, `hot-join-wake` or `role-wake`. The target configuration command sets the per-target IBI policy.
Wake selectors configure the I3C function. System USB remote-wake policy
also needs to allow wake. `handoff` submits the directed GETACCCR command on
a capable primary controller and saves its response byte.

`capabilities FILE` and `targets FILE` export the raw tables. A complete
target table read clears the bridge's change flags. The text view reports
target type, capabilities, change flags and PID where the device supplies one.
USB2Analyzer shows the class descriptor version and attributes.
`buffer-available` reports the bridge's available bulk buffer space.

`notify` reads one interrupt and any associated IBI bulk payload, while
`watch` repeats until Ctrl-C. The tool decodes controller, Hot-Join, fault,
discovery and stall notifications, refreshes the target table after a
successful Hot-Join, and assembles split IBI payloads or controller-generated
pending reads. `credits` sends a per-target increment or decrement and waits
for the bridge's acknowledgement. One credit corresponds to 16 bytes.
Credit-capable bridges may require an initial credit grant before accepting
the target's interrupts. Applications manage credit updates. After an
unconfirmed update, `credits-drain ADDRESS` waits for the previous
acknowledgement without applying the change again.

The original `read`, `write` and `transfer` commands remain available for
one SDR target. `bus` allows multiple targets within one command list.
Modes are `sdr`, `i2c`, `hdr-ddr`, `hdr-ts` and `hdr-bt`. Supply a
USB I3C rate code or choose `auto` for the first usable rate. The bridge
and target determine which modes and commands succeed.

| Command in a `bus` list | Arguments |
| --- | --- |
| `read` | `ADDRESS [HDR-COMMAND] LENGTH OUTPUT` |
| `read-up-to` | `ADDRESS [HDR-COMMAND] LIMIT OUTPUT` |
| `read-variable` | `ADDRESS [HDR-COMMAND] LOCAL-LIMIT OUTPUT` |
| `write` | `ADDRESS [HDR-COMMAND] INPUT` |
| `ccc-read` | `ADDRESS OPCODE DB LENGTH OUTPUT` |
| `ccc-write` | `ADDRESS OPCODE DB INPUT` |
| `reset-pattern` | One or more reset patterns in an SDR list, optionally preceded by RSTACT CCCs |

HDR commands require the command word. SDR CCCs use `-` for no defining
byte or no write payload. Use address `0x7E` for a broadcast CCC. A list can
contain up to 16 commands with at most 65,535 bytes of combined input and
requested output. The bridge must also have room for headers. The default
policy stops at the first bus error. Alternate policies use the numeric
values from USB I3C 1.1 Table 3-38. Read results are saved only after the
whole list succeeds. Earlier writes may take effect before a later failure.

`exchange` sends a caller-built aligned frame and saves one complete
short-packet-terminated response within `LIMIT`, including its header.
Use `-` as the input for receive-only capture, including after a send-only
request with a zero limit. Once all solicited frames have been captured,
`raw-finish` releases the raw exchange. `vendor` adds a vendor request
header and saves the matching response frame, including its header.
Raw traffic also carries device-specific commands.

If structured work has no confirmed result, `drain` collects outstanding
terminal responses without submitting new work. `abort` requests abort for
unresolved IDs on a 1.1 bridge. `cancel` and `resume` apply to a list
stalled by its NACK policy. Recovery tracks completion and discards
recovered read payloads. A bridge that cannot confirm completion may require `reset` or
reconnecting. `read-variable` requests an indeterminate transfer length.
The tool reports an error if the reply exceeds the local output limit.

Host-controlled pending-read recipes, target-role application services, and
automatic Secondary Controller role acquisition remain outside the Shell
tool's implemented scope. Physical controller testing is pending.

[USB-IF I3C Device Class 1.1](https://www.usb.org/sites/default/files/USB%20I3C%20Device%20Class%20Revision%201.1.pdf)

## USB IrDA Bridge

```text
USB2Legacy irda
USB2Legacy irda 0
USB2Legacy irda 0 receiving
USB2Legacy irda 0 check-busy
USB2Legacy irda 0 sniff 1
USB2Legacy irda 0 sniff 0
USB2Legacy irda 0 unicast ADDRESSES
USB2Legacy irda 0 unicast
USB2Legacy irda 0 send FRAME [SPEED [BOFS]]
USB2Legacy irda 0 receive FRAME
```

The tool lists bridges, reads their capability descriptors, queries receive
activity, and transfers one raw IrLAP frame at a time. The frame file holds
the IrLAP address, control, and optional information bytes. A status-only
receive prints the inbound header without writing a frame. `check-busy`
arms a media check. Use `receive` to read the indication, which can
arrive by itself or with a frame. With no infrared traffic, the bridge
may send nothing before the read times out.

`sniff 1` enables automatic receive-speed detection on a bridge that
advertises it. `sniff 0` restores fixed-speed reception. `unicast` takes
a binary file with one byte per address in the range `0x01` through
`0x7F`, up to the limit reported by the bridge. Omit the file or use an
empty file to restore unfiltered reception. A bridge that advertises no
filter slots already accepts all valid frames.

The optional speed and extra BOF fields use the USB IrDA header codes.
Zero leaves a setting unchanged. Speed codes 1 through 9 select 2400,
9600, 19200, 38400, 57600, 115200, 576000, 1152000, and 4000000 bits per
second. BOF codes 1 through 8 select 48, 24, 12, 6, 3, 2, 1, and 0 extra
BOFs. A nonzero speed must be advertised by the bridge. The settings take
effect after the outbound frame. An empty input file with a setting change
sends only a USB header. Frame files can include up to 2,048 information
bytes plus the address and control bytes. Received frames also respect
the bridge's advertised data size. Applications handle IrLAP negotiation,
including the peer's frame-size limit, and higher-level infrared
protocols. Physical bridge testing is pending.
[USB IrDA Bridge specification](https://www.usb.org/sites/default/files/usbir10.pdf)

## OCP Secure Firmware Recovery

```text
USB2Legacy recovery
USB2Legacy recovery 0 capabilities
USB2Legacy recovery 0 identity
USB2Legacy recovery 0 status
USB2Legacy recovery 0 recovery-status
USB2Legacy recovery 0 configuration
USB2Legacy recovery 0 hardware-status
USB2Legacy recovery 0 indirect-status
```

The tool lists recovery interfaces. Queries use endpoint zero and the
interface's advertised read limit. `capabilities` shows the raw capability
mask and component memory region count. For recognized replies it also
names the advertised capabilities and displays response and heartbeat
timing as powers of two in microseconds.

`identity` decodes the PCI vendor, device, subsystem, and revision IDs
or the UUID octets. It displays the optional vendor string for these
two types, with escapes for non-printable bytes and backslashes. It
shows other identity types as bounded hexadecimal bytes.

`status` reads `DEVICE_STATUS` once. It names device states and protocol
errors shared by OCP Recovery 1.0 and 1.1 and displays their numeric
values. The protocol error field clears on read. On devices that implement
`RECOVERY_STATUS`, `recovery-status` reports the recovery phase, image index,
and vendor status.

`configuration` reads the component memory space and recovery image
selector from `RECOVERY_CTRL`. This query leaves the existing selection
in place and sends no activation request.

When the recovery interface is active, `hardware-status` reports hardware
fault flags, composite temperature, and any vendor status bytes. It checks
`PROT_CAP` for advertised support before requesting `HW_STATUS`. It leaves
the clear-on-read `DEVICE_STATUS` register unread. Physical device testing
is pending.

Run `indirect-status` with exclusive access to an active recovery session
that already has a memory window selected. It checks for indirect access
support and reads the selected window's region, size, and status once.
The read clears the status flags, including the polling acknowledgment.
[OCP Secure Firmware Recovery 1.1](https://www.opencompute.org/documents/ocp-recovery-document-1p1-final-pdf/)

## OCP OBMF-ICP

```text
USB2Legacy obmf
USB2Legacy obmf INDEX
USB2Legacy obmf INDEX exchange REQUEST RESPONSE
USB2Legacy obmf INDEX send FILE
USB2Legacy obmf INDEX receive FILE
USB2Legacy obmf INDEX interrupt-send FILE
USB2Legacy obmf INDEX interrupt-receive FILE
```

Select an interface to inspect its advertised limits. Each file holds one
encoded OBMF-ICP message, including the four-byte header. The tool checks
the header's payload length and the limit for the chosen endpoint.
`exchange` sends a request and checks that the next bulk message is a
response on the same channel. It consumes an unexpected message, reports
failure, and leaves the response file untouched. Use separate `send` and
`receive` operations when the device can initiate messages independently.

Each interrupt command requires its corresponding advertised endpoint.
Use interrupt commands only for channels that allow interrupt notifications.
Channel zero uses bulk. The calling application handles channel discovery,
configuration, and ongoing polling. Physical device testing is pending.
[OCP OBMF-ICP USB binding](https://www.opencompute.org/documents/obmf-icp-over-usb-1-0-pdf)

## USB3 Vision Control

```text
USB2Legacy vision
USB2Legacy vision 0
USB2Legacy vision 0 read 0x0004 32 MANUFACTURER
USB2Legacy vision INDEX write ADDRESS FILE
USB2Legacy vision INDEX read-stack OUTPUT ADDRESS LENGTH ADDRESS LENGTH [ADDRESS LENGTH ...]
USB2Legacy vision INDEX write-stack ADDRESS FILE ADDRESS FILE [ADDRESS FILE ...]
```

Select a control interface to read its GenCP version. Supply decimal or
hexadecimal register addresses. `read` saves raw register bytes and `write`
sends a nonempty file to a documented writable register. Read lengths
are positive byte counts. The camera's advertised command and
acknowledgement limits apply to the entire packet, with up to 65,535 bytes
of GenCP payload.

On cameras that advertise stacked commands, `read-stack` saves the blocks
in the order requested in one output file without separators. `write-stack` sends the file
contents in order in one command and checks the written byte count of each
block. A successful write can take effect before a later block fails or
an acknowledgement is lost. Check the camera state before repeating a failed
write. USB2Legacy sends each command once, uses the advertised device
response time and Pending ACKs, and limits each reply to two minutes.
If an interrupted multi-packet reply prevents the next command from
opening the control channel, reconnect the camera. Physical camera
testing is pending.

[EMVA GenCP specification](https://www.emva.org/wp-content/uploads/GenICam_GenCP_1.3.1.pdf)
[A3 USB3 Vision standard](https://www.automate.org/vision/vision-standards/usb3-vision-standard)

## ICCD Version A (0B 00 01)

```text
USB2Legacy iccd
USB2Legacy iccd 0 status
USB2Legacy iccd 0 atr
USB2Legacy iccd 0 apdu "00 A4 00 00 02 3F 00"
USB2Legacy iccd 0 apdu-file RAM:command.bin
```

The first command lists unclaimed ICCD Version A interfaces. The second
claims the selected interface for one `GET_ICC_STATUS` request and releases
it after the reply. It shows the raw execution status byte and labels defined states,
including the busy counter.

`atr` powers the card off to establish the initial state, waits for the
ready-to-send-ATR status, activates it, and validates and displays its
Answer to Reset. It attempts to power off
after activation even if the ATR exchange fails. An unconfirmed power-off
is reported separately and causes a failing exit status.

`apdu` accepts one short command as hexadecimal byte pairs with optional
spaces. It supports T=1 APDU exchange and T=0 short cases 1–3.
For T=0 case 4 it follows `61xx` with GET RESPONSE, up to the original Le,
and retries a GET RESPONSE once on a compatible `6Cxx` corrected length.
Application-specific warning-status procedures remain caller work.
On T=1 the tool assembles chained replies. Use `apdu-file` for one binary
extended APDU on a Version A interface that advertises T=1 extended
exchange. The tool displays response data, then the two card status
bytes. A complete card reply can report a card-level error.

Data-bearing T=1 replies use the advertised maximum message length for
the control read. The tool checks the 16-bit USB length and controller
limits before sending a command that needs that read. Outgoing chain
blocks are independently bounded by the controller. Status-only short commands can still use their two-byte status read. USB errors,
incomplete replies and unconfirmed power-off cause the command to fail.
[USB-IF ICCD Rev 1.0, §§4.3 and 6.2.1](https://www.usb.org/sites/default/files/DWG_Smart-Card_USB-ICC_ICCD_rev10.pdf#page=26)

## ICCD Version B (0B 00 02)

```text
USB2Legacy iccd-b
USB2Legacy iccd-b 0 power-off-status
USB2Legacy iccd-b 0 atr
USB2Legacy iccd-b 0 apdu "00 A4 00 00 02 3F 00"
USB2Legacy iccd-b 0 apdu-file RAM:command.bin
USB2Legacy iccd-b 0 event
USB2Legacy iccd-b 0 watch 10
```

The first command lists unclaimed Version B interfaces with their own
indices. The second claims the selected interface and sends
`ICC_POWER_OFF` followed by `SLOT_STATUS`. A successful power-off leaves
the ICC virtually absent. The command displays the returned ICC state,
command result, and raw error code.

`atr` confirms the initial power-off state, activates the card, and
reads and validates its Answer to Reset. When the card reports busy, the
tool follows its polling delay within a five-second window and a fixed
attempt limit. It attempts power-off and verifies the virtually absent
state after every activation attempt. It prints a valid ATR if available
and returns failure if cleanup remains unconfirmed.

`apdu` requires a Version B interface that advertises T=1 APDU exchange.
It starts with a fresh card activation and sends one short APDU
(4–261 command bytes), assembling chained responses as needed. Supply hexadecimal byte pairs as one
argument, either contiguous or separated by spaces. The tool prints any
response data and shows `SW1` and `SW2` on a separate line. A complete
response counts as a successful exchange even when the status words report
a card error. USB transfer errors, incomplete or malformed responses, and
unconfirmed power-off cause the command to fail. The tool sends the
command once per invocation. Physical reader testing is pending.
[USB-IF ICCD Rev 1.0, §6.2.2](https://www.usb.org/sites/default/files/DWG_Smart-Card_USB-ICC_ICCD_rev10.pdf#page=35)

Use `apdu-file` for one binary extended APDU on a Version B interface
that advertises T=1 extended APDU exchange. The tool validates the
command before activation and follows Version B command and response
chaining. After activation, the tool accepts reply blocks within a
30-second polling window. Each APDU transfer uses at most 4096 bytes
or the reader's advertised maximum, whichever is smaller. It prints
the complete response data and status words. Unconfirmed power-off
causes the command to fail.

`event` arms the optional interrupt endpoint, activates the card, checks
for the insertion notification, and powers off. `watch SECONDS` waits
for virtual removal after insertion and powers off on removal, timeout,
or Ctrl+C. A timeout is reported as a failure. Version B T=0 character
exchanges remain unavailable.
[USB-IF ICCD Rev 1.0, §§6.2.2.2–6.2.2.6](https://www.usb.org/sites/default/files/DWG_Smart-Card_USB-ICC_ICCD_rev10.pdf#page=33)

## VESA Bulk Display

```text
USB2Legacy bdp
USB2Legacy bdp INDEX watch ALTERNATE [COUNT]
USB2Legacy bdp INDEX command ALTERNATE SINK COMMAND
USB2Legacy bdp INDEX response ALTERNATE SINK LENGTH
USB2Legacy bdp INDEX time-sync ALTERNATE REPORT
USB2Legacy bdp INDEX primary ALTERNATE SINK HEADER PAYLOAD
USB2Legacy bdp INDEX secondary ALTERNATE HEADER PAYLOAD
USB2Legacy bdp INDEX session ALTERNATE SCRIPT
```

List unclaimed Bulk Display interfaces with `bdp`. Choose a High-Speed
or SuperSpeed alternate with an endpoint map and shared notification
endpoint. USB2Analyzer shows the mapped endpoints, speed-specific
descriptor checks and cached BOS capabilities. Commands restore the
previous alternate when the device is still connected.

The standalone `watch` prints notices and waits up to two seconds per
notification. COUNT defaults to 1 and can be 1 through 256. When watching
the active alternate, use `response` with the sink and announced byte
count to retrieve a deferred result before running another command.
When watching a temporary alternate, the tool retrieves deferred
results before restoring the previous setting.

Start `command` on an idle sink with a clean response queue. The command
file must encode the same sink index as the Shell argument. The tool
drains notices it can already read, sends one encoded command, and waits
up to two seconds for a response after submission. It prints intervening
events and fetches deferred results in notification order, including for
other sinks. Control transfers allow up to 65,535 bytes on xHCI,
20 KiB on EHCI, and 4096 bytes on other controllers.
A quiet interrupt endpoint cannot confirm that a response announced
earlier has been retrieved. If command completion is uncertain,
reinitialize the sink according to its BDP procedure before replaying.

A session holds the interface and notification endpoint for a sequence
of operations. Put one operation on each line and use double quotes
for paths with spaces. Blank lines and lines beginning with `#` are
ignored. For example, a script can contain

```text
command 0 "Work:BDP/command.bin"
time-sync "Work:BDP/time report.bin"
primary 0 "Work:BDP/header.bin" "Work:BDP/payload.bin"
watch 2
```

Session `watch` fetches deferred responses as well as printing notices.
The session stops on a failed operation, cancellation or detach. Use
only commands, reports and data already encoded for the selected sink
and mode.

`time-sync` submits a ten-byte correlation report. The caller handles
the time-reference exchange and supplies the correlated USB and BDP
timestamps. `primary` sends a header and payload on the sink's bulk OUT
endpoint. `secondary` uses the shared endpoint for secondary or cursor
data. Each header or payload has its own USB transfer boundary, including
a final zero-length packet when required. Intermediate writes use
packet-aligned chunks. The file limits are 1,000,000 bytes for a header
and 16 MiB for a payload. A failed transfer reports the phase and
confirmed progress. Reinitialize the stream before resending.

Mode negotiation, clock correlation, frame generation and AmigaOS
monitor integration are pending. The separate core VESA Bulk Display
Protocol specification defines the required message and stream formats.
The USB transport's Appendix A lists `SET_STREAM_MAPPING` without a
transfer definition in §3.4.

[VESA USB BDP Device Specification](https://manuals.plus/m/5455708ed0a5f0129752e9b8f6aa4b6da458431f02ac7039748d00335db37bbb)

<a id="uvc-brightness"></a>

## UVC Processing Unit controls

```text
USB2Legacy uvc
USB2Legacy uvc INDEX CONTROL UNIT
USB2Legacy uvc INDEX CONTROL-info UNIT
USB2Legacy uvc INDEX set-CONTROL UNIT VALUE
USB2Legacy uvc INDEX set-white-balance-component UNIT BLUE,RED
```

The list shows unclaimed VideoControl interfaces. Use the Processing Unit
ID for that interface from USB2Analyzer. Each command checks the descriptor
and the device's request capabilities before accessing the control.

| Controls | Values and requests |
| --- | --- |
| `brightness`, `hue` | Signed decimal. Hue uses hundredths of a degree. |
| `backlight-compensation`, `contrast`, `gain`, `saturation`, `sharpness`, `digital-multiplier`, `digital-multiplier-limit` | Unsigned decimal on a scale reported by the device. |
| `gamma` | Unsigned decimal in hundredths, from 1 to 500. |
| `white-balance-temperature` | Unsigned decimal in kelvin. |
| `white-balance-component` | Unsigned decimal blue and red values in that order. The setter takes one comma-separated argument. |
| `contrast-auto`, `hue-auto`, `white-balance-temperature-auto`, `white-balance-component-auto` | 0 disables automatic adjustment and 1 enables it. |
| `power-line-frequency` | 0 disables anti-flicker processing, 1 selects 50 Hz, 2 selects 60 Hz and 3 selects automatic detection on devices that support it. |
| `analog-video-standard` | Read-only. 0 none, 1 NTSC 525/60, 2 PAL 625/50, 3 SECAM 625/50, 4 NTSC 625/50 and 5 PAL 525/60. |
| `analog-lock-status` | Read-only. 0 locked and 1 unlocked. |

For range controls, `-info` reads the minimum, maximum, resolution and
default. For the automatic controls and power-line frequency it reads the
default. The analog controls use only the current-value command. Setters
require synchronous SET support and check the new value with GET_CUR.
A device may temporarily disable a manual control while its corresponding
automatic mode is active.

```text
USB2Legacy uvc 0 sharpness-info 2
USB2Legacy uvc 0 set-sharpness 2 32
```

[USB-IF UVC 1.5, §4.2.2.3](https://www.usb.org/document-library/video-class-v15-document-set)

## UVC autofocus

```text
USB2Legacy uvc INDEX autofocus TERMINAL
USB2Legacy uvc INDEX set-autofocus TERMINAL on|off
```

Use the Camera Terminal's `bTerminalID` shown in USB2Analyzer. The command
selects an unclaimed VideoControl interface, checks that the terminal
advertises autofocus, and reads the one-byte state. The write command
requires synchronous SET support and checks the new state with GET_CUR.
[USB-IF UVC 1.5, §4.2.2.1.9](https://www.usb.org/document-library/video-class-v15-document-set)

## UVC absolute exposure time

```text
USB2Legacy uvc INDEX exposure TERMINAL
USB2Legacy uvc INDEX exposure-info TERMINAL
USB2Legacy uvc INDEX set-exposure TERMINAL VALUE
```

These commands use the advertised Camera Terminal control on an unclaimed
VideoControl interface. Use the Camera Terminal's `bTerminalID` shown in
USB2Analyzer. Values use 100 microsecond units. For example,
`100` requests 10 milliseconds. `exposure-info` adds the minimum, maximum,
step, and default to the current reading. Writes require synchronous SET
support and must match the camera's range and step. An automatic exposure
mode can disable writes. If the camera clamps
the value, for example to the frame interval, the command prints the
actual readback and returns an error.
[USB-IF UVC 1.5, §4.2.2.1.4](https://www.usb.org/document-library/video-class-v15-document-set)

## UVC auto-exposure mode

```text
USB2Legacy uvc INDEX exposure-mode TERMINAL
USB2Legacy uvc INDEX set-exposure-mode TERMINAL manual|auto|shutter-priority|aperture-priority
```

Use the Camera Terminal's `bTerminalID` shown in USB2Analyzer on an
unclaimed VideoControl interface. The query lists the current, default,
and supported modes for that terminal. Writes require a supported mode and synchronous SET.
The command reads the mode back after writing. Manual and shutter-priority
modes allow manual exposure-time writes on cameras that support setting
[absolute exposure time](#uvc-absolute-exposure-time).
[USB-IF UVC 1.5 §4.2.2.1.2](https://www.usb.org/document-library/video-class-v15-document-set)

## USB3 Vision Events

```text
USB2Legacy vision-event
USB2Legacy vision-event 0 [FILE]
USB2Legacy vision-event 0 --count COUNT [FILE]
```

Enable events on the camera, then select an event interface. The tool
accepts unacknowledged messages up to 4 KiB in both the legacy single-event
format and the MultiEvent format from cameras with MultiEvent already
enabled. It displays each record's event ID, timestamp, and data length
along with the request ID shared by all records in the message.

Use `--count` with 1 to 65,535 to capture successive messages. A message
counts once, even when it contains multiple records. Each message has a
two-second receive timeout. Timeout, Ctrl-C, or detach ends the capture.
The command reports how many messages it captured and returns a failure
status if it stopped before reaching the requested count. If you supply a
file, the tool saves each validated message in its original wire format.
Each starts with a 12-byte header whose two-byte little-endian length at
offset 8 gives the bytes that follow that header. A file write error can
leave an incomplete final message.

Physical camera testing is pending.
[GenCP 1.3.1 §4.4.10](https://www.emva.org/wp-content/uploads/GenICam_GenCP_1.3.1.pdf#page=44)
[Lattice USB3 Vision reference design](https://www.latticesemi.com/-/media/LatticeSemi/Documents/UserManuals/1D3/FPGA-RD-02319-1-1-CrossLinkU-NX-USB3-Vision-Reference-Design.ashx?document_id=54876)

## USB3 Vision Stream

```text
USB2Legacy vision-stream
USB2Legacy vision-stream 0 FRAME
USB2Legacy vision-stream 0 --pgm FRAME.pgm
USB2Legacy vision-stream 0 --ppm FRAME.ppm
USB2Legacy vision-stream 0 --count COUNT PREFIX
```

Select a streaming interface on a camera with acquisition already configured
and the stream enabled. The tool reads the configured transfer sizes from
the camera, then saves the payload of one complete block after checking
its leader, trailer, status, and block ID. The payload can be up to 16 MiB.
For each saved block the tool reports its payload type and, when available
in the recognized leader, the raw device timestamp. Image leaders also
report the pixel-format ID and its name for common Mono, Bayer, and RGB
formats, plus dimensions, image offsets, and X padding when
present. A complete image trailer can also report its actual height and,
for image-with-chunk payloads, its chunk layout ID. The raw output file
contains the captured payload bytes.

Use `--pgm` to save a single image-only Mono8, unpacked Mono10, unpacked
Mono12, unpacked Mono14, or Mono16 block as a binary grayscale
image. The leader must advertise an unpadded image and the trailer must
confirm the full height and an exact pixel byte count. The output preserves
the camera's sample values and skips USB transfer padding beyond the valid
payload. Mono10, Mono12, Mono14 and Mono16 input samples must be little-endian. The tool
converts them to the PGM's most-significant-byte-first order. The PGM maximum is
255, 1023, 4095, 16383, or 65535 for Mono8, Mono10, Mono12, Mono14, or
Mono16, respectively.
Mono10, Mono12, and Mono14 samples with nonzero upper padding bits are rejected.
The tool uses `FRAME.pgm.tmp` for staging and
preserves any existing destination. Use `--ppm` to save a single image-only RGB8 or BGR8 block as binary
PPM. It requires the same complete leader and trailer and unpadded rows.
The valid payload must contain exactly three bytes per pixel. The PPM
stores those samples in RGB order.
It uses the `FRAME.ppm.tmp` staging directory and preserves any existing destination.
[Netpbm PPM format](https://netpbm.sourceforge.net/doc/ppm.html) · [EMVA pixel formats](https://www.emva.org/wp-content/uploads/GenICamPixelFormatValues.pdf#page=1) · [USB3 Vision byte order](https://docs.baslerweb.com/pylonapi/cpp/namespace_pylon#216) · [Netpbm PGM format](https://netpbm.sourceforge.net/doc/pgm.html)

A valid matching trailer with a nonzero status reports the block ID and
raw status. The tool discards the failed block and ends capture.

Use `--count` with 1 to 65,535 to save a sequence. Files are named
`PREFIX-00001.raw`, `PREFIX-00002.raw`, and so on, in capture order.
The tool reports block IDs that differ from the expected next ID and
continues with validated blocks. Once capture starts, it reports how many
frames it saved. An invalid block, USB error, file error, or Ctrl-C ends
the capture with a failure status and keeps completed files. The tool
uses `PREFIX.tmp` as a staging directory and stops if that directory or
an output file already exists.

Camera configuration and acquisition start remain separate. PGM and PPM preserve the original Mono8, Mono10, Mono12, Mono14, Mono16, and RGB8 sample values. BGR8 samples are reordered to RGB in the PPM. Physical camera testing is pending.
[USB3 Vision stream register and framing reference](https://github.com/AravisProject/aravis/blob/main/src/arvuvstream.c)

## Bluetooth AMP

```text
USB2Legacy amp
USB2Legacy amp 0
USB2Legacy amp 0 session RAM:amp.script
```

Select an AMP controller to send the HCI Read Local AMP Info command.
The info and session modes use the HCI event length to recognize events
ending on a full USB packet.
The tool reports controller status, type, and PAL capabilities. Session
mode claims the AMP interface and all three data endpoints for an entire
script. Give each script operation its own line. Blank lines and lines
beginning with `#` are ignored.

| Operation | Input or output |
| --- | --- |
| `command FILE` | Send one binary HCI command with its three-byte header and no H4 prefix. Print its matching Command Complete or Command Status event in hexadecimal. |
| `event FILE` | Save the next HCI event available to the script, including its header. Managed link events are reserved for the link operations. |
| `wait CODE FILE` | Save the next event with the specified code that is available to the script. Other events remain queued. |
| `timeout MS` | Change the event wait budget, from 1 to 41000 milliseconds. The default is 5120 ms. This leaves the shorter command acknowledgment timeout in place. |
| `read-assoc 0 FILE` | Read and assemble the local association outside link creation. |
| `read-assoc HANDLE PEERMAX FILE` | Read the local association for a nonzero physical link handle. Give the peer's advertised maximum association length. |
| `write-assoc HANDLE FILE` | Send a binary remote association in confirmed fragments for a nonzero physical link handle. |
| `physical-create HANDLE KEYFILE REMOTE` | Start an initiating physical link and upload the peer's association. |
| `physical-local HANDLE PEERMAX FILE` | Wait for channel selection and export the initiating link's local association for delivery to the peer. |
| `physical-accept HANDLE KEYFILE REMOTE` | Accept a physical link using the initiator's exported association. |
| `physical-wait` | Wait for the managed handle's Physical Link Complete event. |
| `physical-stop` | Stop or cancel the managed physical link and wait for confirmation. |
| `logical-create FILE` | Create one logical link on the connected managed physical link. |
| `logical-accept FILE` | Accept the peer's logical link on the connected managed physical link. |
| `logical-stop` | Disconnect the managed logical link. |
| `logical-send FILE` | Send one ACL frame after filling in the managed logical handle. Wait for the controller to complete or flush that frame. |
| `send FILE` | Send a complete ACL frame with its four-byte HCI header before managed logical mode starts. |
| `receive CAPACITY FILE` | Receive one AMP ACL frame up to the supplied capacity. The command uses the HCI header length to finish at a full USB-packet boundary. |

Scripts stop on the first failure. Ctrl+C and USB detach end a pending
event read. A successful Command Status means the
controller accepted the operation. For asynchronous commands, read the
subsequent completion event to determine whether the operation succeeded.
The managed commands use one physical handle at a time. Use a fresh
handle (1–255) for each attempt within the same script. Each managed start
sets HCI event mask page 2 to bits 0–2 on the claimed AMP controller.
That mask remains set after the script ends. Raw commands may enable
additional page-two events while keeping bits 0–2 set. Use the managed
wait operations for physical-link events. The script
must supply the peer association, exchange the exported local association
with the peer, and supply a matching dedicated AMP key. The key file is
one type byte (4 for unauthenticated or 5 for authenticated) followed by
1–32 bytes of key material, with the length required by the PAL.

Run `physical-wait` successfully before starting a logical link. For
`logical-create` and `logical-accept`, supply 32 bytes. The first 16 bytes
are the local transmit HCI Flow Spec and the next 16 are the local receive
HCI Flow Spec. Agree on the flow parameters and coordinate disconnection
with the peer.

For `logical-send`, supply a complete point-to-point ACL PDU with its
four-byte HCI header and a nonempty payload. Set the packet boundary
flags to `11` and the broadcast flags to `00`. The tool fills in the
handle. Use an otherwise idle AMP controller in data-block mode and a session
without earlier raw ACL sends. Before each frame the tool reads the
controller's limits. It waits for the expected number of blocks and one
completed packet on the managed handle. The controller may transmit or
flush a completed frame. The `receive` command saves AMP ACL bytes as
delivered by the controller.

The first managed logical operation enables page-two event bits 5, 6 and
8 while preserving the previous bits. These events and the controller
flow-control mode are protected for the life of that physical link. Raw
logical control commands and managed logical operations require separate
physical links. One managed logical link can be active at a time.

`physical-stop` and script exit try to disconnect a known managed logical
link before tearing down its physical link. If logical setup could have
reached the controller but cannot be confirmed, script exit attempts
physical teardown while the controller is attached. It resolves any
outstanding HCI command before issuing teardown. Reset the controller
before retrying if the tool cannot confirm command retirement or teardown. Raw scripts manage
their own controller transmit credits and link cleanup. A2MP and
automatic L2CAP channel migration are pending. Physical testing is
pending.
[Bluetooth Core 5.2 USB transport](https://faculty-web.msoe.edu/johnsontimoj/EE4980/files4980/Core_v5.2.pdf#page=1743) · [Bluetooth Core 5.2 connection timeout](https://faculty-web.msoe.edu/johnsontimoj/EE4980/files4980/Core_v5.2.pdf#page=1903) · [Bluetooth Core 5.2 association commands](https://faculty-web.msoe.edu/johnsontimoj/EE4980/files4980/Core_v5.2.pdf#page=2262) · [Bluetooth Core 5.2 data-block flow control](https://faculty-web.msoe.edu/johnsontimoj/EE4980/files4980/Core_v5.2.pdf#page=1880) · [Bluetooth Core 5.2 logical-link commands](https://faculty-web.msoe.edu/johnsontimoj/EE4980/files4980/Core_v5.2.pdf#page=2006)

## DVB Common Interface Discovery

`USB2Legacy dvbci` lists DVB-CI modules with a bulk command interface.
Use the leading list index for `dvbci` commands. Each entry shows the
interface range from the DVB-CI Interface Association Descriptor and
the command, media, and CDC EEM interface numbers that the module
advertises. Run `USB2Legacy dvbmedia` for the separate media indexes.
[ETSI TS 103 605, §5.1](https://www.etsi.org/deliver/etsi_ts/103600_103699/103605/01.01.01_60/ts_103605v010101p.pdf)

## DVB Common Interface Commands

```text
USB2Legacy dvbci
USB2Legacy dvbci 0 profile
USB2Legacy dvbci 0 application-info
USB2Legacy dvbci 0 ca-info
USB2Legacy dvbci 0 receive FILE
USB2Legacy dvbci 0 send FILE
```

The tool matches the command interface within its DVB-CI interface
association. Run `profile` after connecting the module. The command waits
up to 15 seconds for the module to open a Resource Manager v1 session and
return its profile. It prints the profile, answers the module's optional
enquiry with the host's only resource (Resource Manager v1), and closes the
session. A module that requests Resource Manager v2 may retry with v1.

`application-info` runs the profile exchange with Application Information
v1 advertised. It waits for the module to open that resource on a separate
session and asks for its application type, manufacturer ID, manufacturer
code, and menu title. In the title, quotes, backslashes, and bytes outside
printable ASCII appear as `\xNN`. The command attempts to close any open
sessions when the exchange ends.

`ca-info` adds the Conditional Access Support v1 resource to the host
profile. After Application Information, the tool waits for the module
to open a separate session, asks for its CA system IDs, and prints each
ID in hexadecimal. The command closes its sessions after the query.
[EN 50221 §8.4.3](https://dvb.org/wp-content/uploads/2020/02/En50221.V1.pdf#page=29)

The diagnostic requires a module that opens the v1 resources. Native USB
CI Plus 2.0.1 modules use Application Information v5. Module ID assignment
and descrambling are outside this diagnostic. Reconnect the module
before retrying an incomplete exchange or
unconfirmed closure. Physical CAM testing is pending.
[CI Plus 2.0.1 host resource profile, §4.1](https://knowledge.digicert.com/content/dam/kb/attachments/ci-plus/specifications/ci-plus_specification_v2-0-1.pdf#page=6)

`send` and `receive` transfer one USB command message per file. The
supported forms are open and close requests and responses, and a session
number followed by one APDU. [ETSI TS 103 605](https://www.etsi.org/deliver/etsi_ts/103600_103699/103605/01.01.01_60/ts_103605v010101p.pdf) · [EN 50221](https://dvb.org/wp-content/uploads/2020/02/En50221.V1.pdf)

## DVB Common Interface Media

```text
USB2Legacy dvbmedia
USB2Legacy dvbmedia 0 send LTS FILE
USB2Legacy dvbmedia 0 receive LTS FILE
```

Send or receive one MPEG transport-stream fragment on an already configured
DVB-CI media interface. Supply the local transport-stream ID as `LTS`.
The command handles USB fragment headers without descriptors and files
of complete 188-byte MPEG transport packets. It leaves stream negotiation
and media processing to the caller.
[ETSI TS 103 605](https://www.etsi.org/deliver/etsi_ts/103600_103699/103605/01.01.01_60/ts_103605v010101p.pdf)

## USB GNU Remote Debug

```text
USB2Legacy gdb
USB2Legacy gdb 0
```

The tool lists protocol-01 DbC and DvC general-purpose interfaces that
expose a bulk endpoint pair in their default alternate setting. Select
one to send the GDB Remote Serial Protocol capability query and display
the reply. This verifies the USB debug transport and the target stub's
response. An interactive debugging session needs a GDB transport client.
[USB Debug Class specification](https://www.usb.org/sites/default/files/documents/usb_debug_class_rev_1_0_final_0.pdf)
[GDB Remote Serial Protocol](https://sourceware.org/gdb/current/onlinedocs/gdb.html/Remote-Protocol.html)

## RNDIS Media Control

```text
USB2Legacy rndis
USB2Legacy rndis 0
USB2Legacy rndis 0 link
USB2Legacy rndis 0 physical-medium
USB2Legacy rndis 0 frame-limits
USB2Legacy rndis 0 hardware-status
USB2Legacy rndis 0 station-addresses
USB2Legacy rndis 0 multicast-capacity
USB2Legacy rndis 0 signal
USB2Legacy rndis 0 association
USB2Legacy rndis 0 network-types
USB2Legacy rndis 0 infrastructure-mode
USB2Legacy rndis 0 packet-counters
USB2Legacy rndis 0 vendor-info
USB2Legacy rndis 0 media
```

The tool lists RNDIS control interfaces with USB protocol codes 02 through
07. `rndis INDEX` shows the reported medium and supported OIDs.
`rndis INDEX link` uses that OID list to query the media connection state
and maximum link speed in bits per second on connectionless devices.
`rndis INDEX physical-medium` queries `OID_GEN_PHYSICAL_MEDIUM` on
connectionless devices that advertise it. It reports the physical medium
and its raw code separately from the medium reported by initialization.
`rndis INDEX frame-limits` reports advertised maximum frame and total
packet sizes in bytes, separately from the RNDIS transfer size. The
frame size excludes the medium's link header and the total size includes
it where one is present. The tool displays the reported values directly.
`rndis INDEX hardware-status` reports the advertised NIC hardware state
and raw code. Use `link` to see the media connection state.
An absent OID or an unsupported reply is reported as unavailable. A failed
transfer, malformed reply, or other device error ends the diagnostics.
The queries attempt to close the control channel after sending initialization.
Network association, cellular sessions, and IP traffic are outside this
diagnostic tool.
[Microsoft RNDIS USB control-channel mapping](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/control-channel-characteristics)
[Microsoft link speed OID](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-link-speed)
[Microsoft physical medium OID](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-physical-medium)
[Microsoft Remote NDIS General OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/general-oids2)
[Microsoft hardware status OID](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-hardware-status)

`rndis INDEX signal` queries advertised signal strength on connectionless
RNDIS Wi-Fi interfaces (EF/04/02). It prints the signed value in dBm
for an associated adapter and reports when the OID is unavailable or
the adapter reports it is unassociated. The diagnostic uses the existing
RNDIS initialization and halt sequence. [Microsoft RSSI OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff560022%28v%3Dvs.85%29)

`rndis INDEX association` reports the current Wi-Fi BSSID and SSID on an
unclaimed connectionless EF/04/02 interface. It queries each value when the device
advertises its OID. The SSID is displayed as counted bytes, escaping
nonprintable bytes, quotes, and backslashes as `\xHH`. A zero-length
SSID means the adapter reports no associated SSID.
[Microsoft BSSID OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff559253%28v%3Dvs.85%29) · [Microsoft SSID OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff560040%28v%3Dvs.85%29)

`rndis INDEX network-types` lists the advertised radio network types and
the current type when the adapter reports it. It queries only advertised
OIDs on an unclaimed connectionless EF/04/02 interface. Unknown types
are shown numerically.
[Microsoft supported network types OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff559310%28v%3Dvs.85%29) · [Microsoft current network type OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff559313%28v%3Dvs.85%29)

`rndis INDEX infrastructure-mode` queries an advertised Wi-Fi mode on an
unclaimed connectionless EF/04/02 interface. It shows ad hoc,
infrastructure, or automatic mode and preserves unknown numeric values.
An adapter that requires the mode to be configured first reports it as
unavailable. The diagnostic only queries the mode.
[Microsoft infrastructure mode OID](https://learn.microsoft.com/en-us/previous-versions/windows/hardware/network/ff559301%28v%3Dvs.85%29)

`rndis INDEX multicast-capacity` reports the maximum number of addresses
in the multicast filter list on connectionless 802.3 devices. It prints
zero as a capacity and reports an absent or unsupported OID as unavailable.
A malformed reply causes the query to fail.
[Microsoft 802.3 OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/802-3-oids)

`rndis INDEX station-addresses` reports permanent and current station
addresses on connectionless devices that initialize with the 802.3
medium. An absent or unsupported OID is displayed as unavailable. The
command only queries addresses.
[Microsoft Remote NDIS 802.3 OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/802-3-oids)

`rndis INDEX packet-counters` shows device-reported transmit and receive
successes and errors, plus the receive no-buffer count.
Use it on an idle, unclaimed connectionless device. The device must
advertise each queried OID. Unavailable counters are identified separately
from reported zero values, and the tool accepts 32-bit and 64-bit counters.
[Microsoft Remote NDIS statistics OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/general-statistic-oids)
[Microsoft NDIS counter widths](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/ndis-general-statistics-oids)

`rndis INDEX media` lists the media types a connectionless device supports
and those it currently uses. It prints each advertised list independently
and identifies unavailable lists. The command succeeds when at least one
list is available and neither query fails. Use `physical-medium` for the
underlying medium.
[Microsoft Remote NDIS General OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/general-oids2)

`rndis INDEX vendor-info` queries advertised vendor information on an
idle, unclaimed connectionless device. It reports the IEEE vendor octets,
the vendor-assigned NIC octet, and the vendor driver version as major
and minor numbers. It also reports the vendor description when advertised
and supported. The reply must contain a NUL-terminated byte string.
Non-printable bytes and backslashes are escaped for Shell.
[Microsoft vendor ID](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-vendor-id) ·
[Microsoft vendor driver version](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/oid-gen-vendor-driver-version) ·
[Microsoft Remote NDIS General OIDs](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/general-oids2)

## IPP over USB

```text
USB2Legacy ipp
USB2Legacy ipp 0 info
USB2Legacy ipp 0 supplies
USB2Legacy ipp 0 identify
USB2Legacy ipp 0 jobs
USB2Legacy ipp 0 jobs completed
USB2Legacy ipp 0 validate application/pdf
USB2Legacy ipp 0 validate application/pdf --copies 2
USB2Legacy ipp 0 validate application/pdf --quality high
USB2Legacy ipp 0 validate application/pdf --resolution 600 1200 dpi
USB2Legacy ipp 0 validate application/pdf --sides two-sided-long-edge
USB2Legacy ipp 0 validate application/pdf --media iso_a4_210x297mm
USB2Legacy ipp 0 validate application/pdf --color-mode monochrome
USB2Legacy ipp 0 validate application/pdf --number-up 2
USB2Legacy ipp 0 validate application/pdf --orientation landscape
USB2Legacy ipp 0 print WORK:document.pdf
USB2Legacy ipp 0 print WORK:document.pwg image/pwg-raster
USB2Legacy ipp 0 print WORK:document.pdf --copies 2
USB2Legacy ipp 0 print WORK:document.pdf --sides two-sided-long-edge --copies 2
USB2Legacy ipp 0 print WORK:document.pdf --media iso_a4_210x297mm
USB2Legacy ipp 0 print WORK:document.pdf --color-mode color
USB2Legacy ipp 0 print WORK:document.pdf --number-up 2
USB2Legacy ipp 0 print WORK:document.pdf --job-name "Monthly report"
USB2Legacy ipp 0 print WORK:document.pdf --orientation landscape
USB2Legacy ipp 0 status JOB-ID
USB2Legacy ipp 0 cancel JOB-ID
USB2Legacy ipp 0 hold JOB-ID [PERIOD]
USB2Legacy ipp 0 release JOB-ID
```

The `info` command displays each loaded-media collection on one line with
the reported paper size, source, and type. It uses the size name when
available and otherwise shows the dimensions in millimetres. Printers
without usable collection size information still show the flat
`media-ready` list. [PWG IPP Everywhere loaded media](https://ftp.pwg.org/pub/pwg/candidates/cs-ippeve11-20200515-5100.14.pdf#page=33)

`ipp INDEX supplies` queries available consumable and fillable supply status.
It reports the printer's level, capacity, and units when supplied. Zero is
reported as a value, and missing and unknown levels are shown separately.
Descriptions are paired in reply order when both attribute lists have the
same count. Non-ASCII description bytes are escaped for Shell.
[PWG 5100.13 §6.6.11–12](https://ftp.pwg.org/pub/pwg/candidates/cs-ippnodriver20-20230301-5100.13.pdf)

Select a printer interface by index. A printer may list more than one
interface. Use `info` to see its state, supported document formats, copy
range and default count, and supported and default sides when returned
by the printer. It also shows the supported, loaded, and default paper
reported by the printer, along with supported and default print quality
and resolution, and the supported and default color modes. Resolution
is shown as cross-feed by feed in dots per
inch (dpi) or dots per centimeter (dpcm). For format-specific job options,
use `validate` with the desired document format.
[IPP job template attributes](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2)

`identify` asks the printer to identify itself using its configured
defaults, such as flashing lights, making a sound, or displaying a
message. The tool sends an anonymous request. Printers can require
authentication for this operation.
[PWG Identify-Printer](https://ftp.pwg.org/pub/pwg/candidates/cs-ippnodriver20-20230301-5100.13.pdf#page=24)

The `print` command submits one file in a format the printer accepts,
defaulting to `application/pdf`. It confirms acceptance only when the
printer returns a valid job ID and job state. Pass that ID to `status`
on the same printer to
query the current state and available reasons. A completed job can become
unavailable after the printer removes it from its history. The printer
handles document rendering.

`jobs` lists up to 64 visible jobs that have yet to finish, in the order
returned by the printer. It shows each available ID, state, and state
reasons. `jobs completed` lists up to 64 visible completed, canceled, or
aborted jobs the printer has retained. The lists and `status JOB-ID`
show completed impressions and media sheets, and processed job data in
units of 1024 octets, when reported by the printer. They display zero and
explicitly unknown values as reported.

`validate` asks the printer to check the specified MIME type with strict
attribute fidelity. It sends no document data and creates no print job.

`--copies COUNT` accepts values from 1 to 2147483647 on both `validate`
and `print`. The tool sends the count as a job attribute with strict
fidelity, so printers that cannot honor it with the document format
should reject the request. The tool submits the document once and the
printer handles copying. Embedded document instructions can take
precedence. If a printer accepts the job but the tool reports an
unconfirmed copy count, check the printer queue before retrying.
[IPP copies attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.5) ·
[IPP embedded document instructions](https://www.rfc-editor.org/rfc/rfc8011.html#appendix-C.2)

`--media KEYWORD` requests a paper size on both `validate` and `print`.
Choose a size keyword from the printer's `media-supported` output, such
as `iso_a4_210x297mm`. The printer validates the combination with strict
fidelity. If the printer accepts a job without confirming the requested
options, check the queue before retrying.
[IPP media attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.11)

`--quality` accepts `draft`, `normal`, or `high` on both `validate` and
`print`. Use a value listed under `print-quality-supported` for the
printer. The tool requests strict attribute fidelity.
[IPP print-quality attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.13)

`--resolution X Y dpi|dpcm` requests the printer resolution on both
`validate` and `print` with strict attribute fidelity. Enter 1 through
2147483647 for each dimension in cross-feed then feed order. Choose
values listed by `printer-resolution-supported`. You can combine this
option with `--quality`. IPP recommends that printers prefer print
quality if the requested values conflict.
[IPP resolution and print-quality attributes](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.12)

`--sides` accepts `one-sided`, `two-sided-long-edge`, or
`two-sided-short-edge` on both `validate` and `print`. The printer must
support the requested option with the document format. The same strict
fidelity, embedded document precedence, and queue guidance apply.
[IPP sides attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.8)

`--color-mode` requests `monochrome` or `color` on both `validate` and
`print` with strict attribute fidelity. Use `info` to see the modes the
printer advertises. The printer handles color processing.
[PWG 5100.13 print color mode](https://ftp.pwg.org/pub/pwg/candidates/cs-ippnodriver20-20230301-5100.13.pdf#page=33)

`--number-up COUNT` requests how many input pages the printer places
on each impression. Both `validate` and `print` accept decimal values
from 1 through 2147483647 and request strict attribute fidelity. Use
`info` to see the printer's supported counts or ranges and its default.
[IPP number-up attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.9)

`--orientation` accepts `portrait`, `landscape`, `reverse-landscape`,
or `reverse-portrait` on both `validate` and `print`. Use `info` to see
the advertised orientations and default. Support can depend on the document
format. The option requests strict attribute fidelity.
[IPP orientation-requested attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.10)

Use `--job-name NAME` with `validate` or `print` to send a UTF-8 job
name of up to 255 bytes. Quote names containing spaces. The default is
`USB2 print job`. The `jobs`, `jobs completed`, and `status` commands show
names returned by the printer. For safe Shell output, bytes outside
printable ASCII and literal backslashes are shown as `\xHH`.
[IPP job-name attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.3.5)

Use `info` to see the reported default and supported output bins.
Each value is labeled `keyword` or `name[LANG]`. Select one bin with
`--output-bin KEYWORD` or `--output-bin-name "NAME"` on either `validate`
or `print`. Names use UTF-8 and are limited to 255 bytes. Copy a displayed
`\xHH` escape into the quoted bin name to pass the original byte. Use
`--output-bin-language LANG` when the displayed language differs from
the default request language, English. The printer must accept the
requested bin under strict attribute fidelity.
[PWG output-bin extension](https://ftp.pwg.org/pub/pwg/candidates/cs-ippoutputbin10-20010207-5100.2.pdf#page=5)

Use `info` to list the printer's default and supported finishing enum
values. Pass an advertised value with `--finishings ENUM` to
`validate` or `print`. Repeat the option for up to eight distinct values.
Use enum 3 (none) by itself. For example, `--finishings 4 --finishings 5`
requests stapling and punching. The option requests strict attribute
fidelity, so the printer can reject an unsupported combination.
[IPP finishings attribute](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.6)

Use `--priority 1-100` with `validate` or `print` to request a job
priority. Printer attributes show the default and the number of priority
levels when available. The tool requests strict attribute fidelity so a
printer can reject an unsupported priority attribute. Printers that support
priority map the submitted value to their available levels.
[IPP job priority](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.1)

Use `info` to check `page-ranges-supported`. Pass
`--page-ranges 1-3,5,7-10` to `validate` to check the option for a document
format, or to `print` to select input pages from the document. Enter up to
16 ascending, nonoverlapping ranges or single pages. Page numbers are
1-based.
[RFC 8011 §5.2.7](https://www.rfc-editor.org/rfc/rfc8011.html#section-5.2.7)

Use the other job options once, in any order. For `validate`, put the options
after the required MIME type. For `print`, put them after the file path
and optional MIME type. If the file name is a job option, use a qualified
path such as `WORK:--media`.

`cancel` asks the printer to cancel the specified job. A successful reply
confirms acceptance. Use `status` to check when the job reaches `canceled`.
If cancellation could not be confirmed, check the job state and reasons
before retrying. If the reason is `processing-to-stop-point`, the printer
is still stopping the job.
[IPP Cancel-Job](https://www.rfc-editor.org/rfc/rfc8011.html#section-4.3.3)

`hold JOB-ID` asks the printer to hold the job indefinitely. Choose an
advertised keyword from `job-hold-until-supported` in `info` to request
a specific period, for example `hold JOB-ID weekend`. The printer's
schedule determines when the period begins. An already-started period
or `no-hold` can make the job eligible immediately. If the printer
ignores or substitutes the period, the command reports the change and
returns an error. RFC 8011 specifies an indefinite hold until release for an
unsupported period. `release` removes the job's scheduled or indefinite hold.
A released job can still be held
for another reason. Both operations are optional. Use `info` to see the
printer's advertised operation codes, 12 for hold and 13 for release.
Use `status` to check the job state and reasons after acceptance or if
the outcome is unclear. The printer applies its own visibility,
ownership, and authorization rules. Job commands send `anonymous` as
the requesting user name.
[IPP Hold-Job](https://www.rfc-editor.org/rfc/rfc8011.html#section-4.3.5) ·
[IPP Release-Job](https://www.rfc-editor.org/rfc/rfc8011.html#section-4.3.6)

The Shell tool uses IPP 1.1 on an unclaimed USB printer interface with
protocol 04. A legacy driver can already own an interface that also has
an IPP alternate. Supported printers accept anonymous IPP requests.
During document uploads the tool listens for early HTTP responses. If
an exchange leaves the stream incomplete, it attempts to restore the
USB interface without resending the print job. Check the printer queue
if acceptance was unconfirmed.

This path works independently of the AmigaOS print spooler. Physical
printer testing is pending. [USB-IF IPP specification](https://www.usb.org/document-library/ipp-protocol-10)
[IPP encoding and transport](https://www.rfc-editor.org/rfc/rfc8010.html)
[IPP operations and job states](https://www.rfc-editor.org/rfc/rfc8011.html)

## USB 2.0 Compliance Fixture

```text
USB2Legacy ehset arm
```

Run the command with the USB-IF `1A0A:0107` fixture disconnected. Once
the command reports that it is armed, attach the fixture directly to the
high-speed root port under test. The stack must finish enumerating the
fixture during the 60-second arm window. Only one invocation can arm
at a time. The tool waits 15 seconds after it observes the newly
enumerated fixture and issues one standard Device Descriptor read on
endpoint zero. Ctrl-C or removal of the original fixture stops the wait
before the request.

Use the USB-IF oscilloscope procedure to measure the SOF window and the
SETUP token and its DATA packet. Physical validation is pending. Other
electrical test modes and the split-step test require separate support.
[USB-IF EHSET §4.2.1](https://www.usb.org/sites/default/files/EHSET_v1.01%281%29.pdf#page=8)
