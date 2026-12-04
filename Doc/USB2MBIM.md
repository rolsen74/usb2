# USB2MBIM

## IPv4 and IPv6 mobile data

Install `eth_CDC_ECM.Driver` and the `eth_CDC_MBIM.Class`,
`eth_CDC_NCM.Class`, and `eth_CDC_NCM_MBIM.Class` rules from the archive
in `LIBS:USB2/` and reboot. The driver supports native MBIM (`02 0E 00`)
and combined NCM/MBIM modems. Enable the radio, unlock the SIM, and make
sure mobile service is available.

Before plugging in the modem, set the global APN to the one supplied by
your carrier. Create `ENV:USB2` with `MakeDir ENV:USB2` if the drawer is
missing. For example, if your carrier uses `internet`:

```text
SetEnv USB2/USB2-MBIM-APN internet
```

The default IP type is `IPv4`. For IPv6 service, select `IPv6` or
`IPv4v6` before connecting the modem.

```text
SetEnv USB2/USB2-MBIM-IP-Type IPv4v6
```

For a combined NCM/MBIM modem, a valid APN selects control alternate 1
and data alternate 2. Without an APN, a modem with an NCM control
protocol of `00` can still bind in NCM mode.

The driver opens the MBIM control channel, attaches to packet service,
and activates session 0 in the selected mode. It registers a SANA-II
unit on `usb2ethernet.device` and writes the addresses, prefixes, gateways,
DNS servers, and common MTU to `ENV:USB2/USB2-MBIM-Unit-<unit>`.
For unit 0:

```text
Type ENV:USB2/USB2-MBIM-Unit-0
```

Use these values for static configuration in your TCP/IP stack. For IPv4,
add an on-link host route to a gateway outside the reported prefix,
including when the prefix is `/32`. If the modem supplies no IPv4 gateway,
the driver publishes a local one and answers IPv4 ARP locally.

For static IPv6, the output labels are `IPv6`, `IPv6Gateway`, and `IPv6DNS`.
Scope a link-local gateway to the MBIM SANA-II interface and use a distinct
local link-local address. Add an on-link host route for a non-link-local
gateway outside the configured prefix. If the modem supplies no usable
static gateway, the driver uses `fe80::1` on this interface and answers
Neighbor Solicitations for that address.

If the modem supplies no global IPv6 address, the record reports
`IPv6 SLAAC` and includes any modem-provided `IPv6LinkLocal` hint. Enable
Router Advertisement processing in your TCP/IP stack on the SANA-II unit.
Use the modem's link-local hint if your TCP/IP stack allows setting it.
The driver forwards Router Solicitations and Router Advertisements. The
TCP/IP stack assigns the address and configures the routes.

IPv6-capable modes require a common MTU of at least 1280 bytes. The two
families share one MBIM data session. The driver negotiates NTB32 when the
modem advertises it and falls back to NTB16 if needed.

Replug the modem after changing the APN or IP type. If the modem deactivates
session 0 while the SANA-II unit is online, the driver retries automatically.
Taking the unit offline and online requests an immediate retry. The driver
updates its environment record and signals a SANA-II configuration change when
IP settings change. Apply the republished static settings in your TCP/IP
stack if it needs to be reconfigured. If the environment write fails, the
driver logs the settings and retries the write.

Physical modem and carrier testing are pending.

## Additional IP sessions and Device Service Streams

Use the SANA-II unit number from the modem's environment record while
session 0 is online. The modem and carrier decide how many IP sessions can
be active. Use IP session IDs 1 through 255. DSS IDs 0 through 255 form a
separate namespace. Supply a DSS service UUID from the modem's service
inventory and use the packet format defined by that service.

```text
USB2MBIM stream 0 ip 1 open second.apn IPv4
USB2MBIM stream 0 ip 1 config RAM:mbim-ip-1.bin
USB2MBIM stream 0 ip 1 write RAM:outgoing-ip-packet.bin
USB2MBIM stream 0 ip 1 read RAM:incoming-ip-packet.bin
USB2MBIM stream 0 ip 1 close
```

For DSS, use `stream UNIT dss SESSION open UUID`, followed by the same
`read`, `write` and `close` operations. The tool transfers one raw
datagram per file. Ctrl-C cancels a waiting read. A stream stays open
across Shell commands until you close it or unplug the modem.

Applications use `USB2_ETH_CMD_MBIM_STREAM` with
[`USB2MBIMStreamIO`](../inc_Public/interfaces/usb2mbim.h) on an open
`usb2ethernet.device` unit. Queue read buffers before traffic arrives.
Writes report the requested datagram length after USB completion.
A read with insufficient capacity reports the required length and discards
that datagram. The Ethernet backend keeps the session-zero IP path
independent from these raw queues and routes by the MBIM session byte.

An additional IP stream opens with an MTU of zero until the modem replies
to an IP configuration query or sends a valid configuration indication.
Read and write requests return `S2ERR_BAD_STATE` while the MTU is zero.
Packet limits are enforced separately per IP version, and a version
without a reported MTU cannot transfer packets. DSS streams can
transfer immediately using separate USB datagram limits for receive and
transmit. These depend on the modem's descriptor, datagram negotiation
and usable NTB capacity. IP sessions retain their own preferred MTU.

The configuration command returns the validated
`MBIM_IP_CONFIGURATION_INFO` payload in USB byte order. Applications
configure addressing and routes for additional IP sessions. When the driver
receives updated configuration for an active IP session, it updates the
stream MTU and signals `S2EVENT_CONFIGCHANGED` on the unit. Site or carrier
authentication uses the same volatile ENV credentials as session 0.

If activation times out or is canceled after transmission, the driver
reserves that stream ID until an explicit close reconciles modem state.
The driver fails pending stream reads if the primary unit goes offline.
Session 0 resumes through the normal automatic recovery path.

## Control transfers

The Ethernet driver accepts MBIM control-transfer limits from 64 bytes.
It splits a command across numbered USB control transfers when needed and
reassembles replies and connection indications before using them. The
logical reply buffer is limited to 64 KiB. A malformed or incomplete
reply fails the command. Connection status can still be processed while
the driver waits for a command reply.

`Tools/USB2MBIM` accepts advertised control limits from 64 bytes and
negotiates up to 4096 bytes per USB transfer. It sends larger commands
as numbered fragments and reassembles solicited replies up to 64 KiB.
An incomplete or out-of-order reply fails the command. The tool attempts
to close an open control session after a command failure.
[USB-IF MBIM fragmentation tests](https://www.usb.org/sites/default/files/MBIM-Compliance-1.0.pdf#page=50)

## Carrier authentication

The default is `None`. If your carrier requires credentials, set
`ENV:USB2/USB2-MBIM-Auth` to `PAP`, `CHAP`, or `MSCHAPv2`. Provide
the username and password in `ENV:USB2/USB2-MBIM-User` and
`ENV:USB2/USB2-MBIM-Password`. Both values must be nonempty,
printable ASCII without a trailing newline, with at most 255 characters
per value. The driver reads them when it activates or reconnects the
session and fragments the Connect request as needed.

Keep the credential variables in volatile ENV. Other tasks can read
them while present. The MBIM request sends the credential strings to the
modem over USB. The driver clears its temporary copies and omits
credentials from the published IP settings.

## Unlocking PIN1

Run `Tools/USB2MBIM unlock-pin` from an interactive Shell with the
MBIM interface unclaimed. The tool queries the modem and prompts for four
to eight digits without echo if PIN1 is required. It submits one attempt
and reports the resulting lock state when available. Press Escape or
Ctrl-C before submitting to cancel. Verify the modem and PIN before
submitting because an incorrect entry can consume a modem attempt.
Use `pin-state` to check the remaining attempts. The command handles PIN1
entry. PUK entry and PIN changes require separate tools.

## Modem capability probe

Run the Shell commands with the modem idle and its control interface
unclaimed. Clear the global APN with `UnsetEnv USB2/USB2-MBIM-APN` and
reconnect the modem. If you still have an APN from an older installation,
clear `USB2/USB2MBIM_APN` and `USB2MBIM_APN` as well. If the Ethernet driver
still binds in NCM mode, disable the matching class rule before reconnecting.

The tool looks first for an interface already in MBIM mode. It can also
claim an NCM/MBIM control interface in NCM mode and temporarily select
its MBIM alternate setting. It restores the previous control alternate
after the probe and before releasing ownership.

Run `Tools/USB2MBIM` to query Basic Connect Device Capabilities. The reply
supplies the device type, cellular, voice, SIM and data classes, maximum
sessions, and SMS and control capabilities. The tool shows raw values
alongside recognized base MBIM capability flags.
When the optional Device Caps strings are well formed, it also shows
the reported firmware and hardware information. Non-ASCII and control
units are shown as `\uXXXX` escapes. The device identifier stays out of
the output.

Run `Tools/USB2MBIM radio-state` to query the hardware and software radio
states separately.
Modems without a hardware radio switch report the hardware state as `on`.
The query sends no radio or mobile data settings.

Run `Tools/USB2MBIM set-radio on` or `Tools/USB2MBIM set-radio off` to set
the modem's software radio switch.
The tool checks the device's reply, issues a separate state query, and
prints the hardware and software states. The hardware switch can
remain off when software is set to on. If the SET reply is uncertain,
the tool attempts a state query and reports the failure without sending
a second SET.
[MBIM Radio State SET and query](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/mb-radio-state#mbim_cid_radio_state)

Run `Tools/USB2MBIM signal-state` to read a signal snapshot. It reports
RSSI in dBm and the modem's coded error rate. Unknown measurements are
shown as unavailable. The probe sends no reporting settings.
[USB-IF MBIM compliance tests](https://www.usb.org/sites/default/files/MBIM-Compliance-1.0.pdf#page=20)

Run `Tools/USB2MBIM packet-service` to query the modem's packet service
state. The probe reports the network error code, highest available
data-class mask, and uplink and downlink rates in bits per second.
The query sends no packet-service settings.
[MBIM Basic Connect Packet Service](https://www.freedesktop.org/software/libmbim/libmbim-glib/1.34.0/libmbim-glib-Basic-Connect.html#mbim-message-packet-service-query-new)

Run `Tools/USB2MBIM packet-statistics` to query received and sent byte,
packet, discard, and error counters. If the modem rejects the query or
returns incomplete statistics, the probe fails without printing counters.
[MBIM Basic Connect Packet Statistics](https://www.freedesktop.org/software/libmbim/libmbim-glib/1.34.0/libmbim-glib-Basic-Connect.html#mbim-message-packet-statistics-response-parse)

Run `Tools/USB2MBIM subscriber-ready` to see whether subscriber service
is initialized, missing a SIM, locked, or in another MBIM 1.0 ready state.
It prints only the ready state and interface number. Subscriber identifiers,
SIM ICCIDs, and telephone numbers stay out of the output. The query accepts
no PIN or PUK and sends no settings.
[USB-IF MBIM compliance §10.5.2 assertions](https://www.usb.org/sites/default/files/MBIM-Compliance-1.0.pdf#page=22)

Run `Tools/USB2MBIM pin-state` to report the PIN type, whether the modem
is locked, and the number of attempts remaining. A modem-reported
unknown count appears as unavailable. The query accepts no credentials
and sends no PIN settings.
[MBIM Basic Connect PIN layout](https://raw.githubusercontent.com/linux-mobile-broadband/libmbim/main/data/mbim-service-basic-connect.json)

Run `Tools/USB2MBIM register-state` to read the modem's registration state
and mode, network error, available data classes, current cellular class,
and registration flags. It omits operator strings from the display.
[MBIM Basic Connect registration layout](https://raw.githubusercontent.com/linux-mobile-broadband/libmbim/main/data/mbim-service-basic-connect.json)

Run `Tools/USB2MBIM pin-list` to see each PIN mode, format, and reported
length limits. The mode describes whether the PIN feature is enabled.
Use `pin-state` for the current lock state. The query accepts no credentials.
[Microsoft MBIM PIN operations](https://learn.microsoft.com/en-us/windows-hardware/drivers/network/mb-pin-operations#mbim_cid_pin_list)

Run `Tools/USB2MBIM home-provider` to query the subscription's home
operator ID and name. Empty fields are shown as unavailable. The Shell
displays non-ASCII and control units as `\uXXXX` escapes. The command
uses a Query without starting a network scan or changing the operator.
[USB-IF MBIM compliance tests](https://www.usb.org/sites/default/files/MBIM-Compliance-1.0.pdf#page=20)

Run `Tools/USB2MBIM device-services` to list service UUIDs and the command
IDs each service advertises.
The query also shows the maximum number of Device Service Stream (DSS)
sessions and each service's reported DSS payload value and instance limit.
The complete inventory must include Basic Connect. Each fragment fits
within the modem's negotiated control message size.
[USB-IF MBIM service inventory tests](https://www.usb.org/sites/default/files/MBIM-Compliance-1.0.pdf#page=63)

Run `Tools/USB2MBIM preferred-providers` to list the provider IDs and names
from the modem's configured preferred list. A modem can return an empty
list, and the query accepts a fragmented response.
[MBIM Basic Connect Preferred Providers layout](https://raw.githubusercontent.com/linux-mobile-broadband/libmbim/main/data/mbim-service-basic-connect.json)

Run `Tools/USB2MBIM provisioned-contexts` to query the provisioned modem
contexts. This MBIM 1.0 Basic Connect query lists context IDs, type
UUIDs, and APNs or
other network access strings for the inserted SIM. It accepts empty
and fragmented replies. The query displays no stored usernames or
passwords. [MBIM Basic Connect Provisioned Contexts layout](https://raw.githubusercontent.com/linux-mobile-broadband/libmbim/main/data/mbim-service-basic-connect.json)

Run `Tools/USB2MBIM packet-filters [SESSION]` with a decimal session ID
from 0 to 255. The default is 0. The MBIM Basic Connect query shows each
configured filter pattern and mask in hexadecimal. The command accepts
empty and fragmented replies and reads the filter list without issuing
a filter Set command.
[MBIM Basic Connect IP Packet Filters layout](https://raw.githubusercontent.com/linux-mobile-broadband/libmbim/main/data/mbim-service-basic-connect.json)

Run `Tools/USB2MBIM visible-providers` to scan for mobile operators. It
reports provider IDs, names, and state flags. The Basic Connect full-scan
query allows up to 240 seconds for the complete response, including all
fragments.
[libmbim Basic Connect scan](https://github.com/linux-mobile-broadband/libmbim/blob/main/data/mbim-service-basic-connect.json)

Opening and closing the MBIM control session can end modem-side data
contexts left active by another client. Physical modem testing is pending.

Run `Tools/USB2MBIM sms-configuration` to query the SMS storage state,
message format, and maximum stored messages. CDMA replies also report the
short-message size limit.
The probe accepts fragmented replies and omits the service-center
address from the output. The query leaves the modem's SMS settings intact.
[libmbim SMS Configuration](https://www.freedesktop.org/software/libmbim/libmbim-glib/latest/libmbim-glib-SMS.html#mbim-message-sms-configuration-response-parse)

Run `Tools/USB2MBIM ipv4-configuration` or
`Tools/USB2MBIM ipv6-configuration` to query session 0 for the selected
address family. The output shows the addresses and prefixes,
gateway, DNS servers, and MTU that the modem reports as available.
The query accepts fragmented replies and starts no data connection. If the
modem reports that session 0 has no active data context, the tool displays
that state and exits successfully.
The existing control session opening and closing behavior applies.
[libmbim IP Configuration](https://www.freedesktop.org/software/libmbim/libmbim-glib/latest/libmbim-glib-Basic-Connect.html#mbim-message-ip-configuration-response-parse)
