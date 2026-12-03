# CDC ECM Ethernet

Install the matching `usb2.kmod`. Copy `eth_CDC_ECM.Class` and
`eth_CDC_ECM.Driver` from the archive's `Libs/USB2/` directory into
`LIBS:USB2/`. Reboot to load the class rule, connect the adapter, then select
`usb2ethernet.device` and the assigned unit in the SANA-II network
configuration.

The driver binds standard CDC Ethernet Control Model interfaces with
class `02`, subclass `06`, and protocol `00`. It claims the CDC Data
interface named by the Union descriptor and selects alternate setting 1,
which must provide bulk IN and OUT endpoints. The Ethernet functional
descriptor must advertise a segment size of at least 1514 bytes and point
to a valid MAC address string. The driver passes Ethernet frames up to
1514 bytes, excluding the frame check sequence.

The driver waits for the initial carrier notification when the control
interface has an interrupt endpoint. It also reports Connection Speed Change
notifications through SANA-II. With no notification endpoint, the driver
assumes that the link is available. Use the adapter's own MAC address when configuring
the interface. Physical validation is pending.

ECM programs the adapter's multicast list for SANA-II subscriptions that fit
the advertised filter count. Larger lists and address ranges use the adapter's
all-multicast mode. The driver checks subscriptions in software in either mode.
If the adapter rejects the filter change and the immediate fallback request
fails, the worker retries all-multicast mode on the link timer.
An exclusive SANA-II open with `SANA2OPF_MINE | SANA2OPF_PROM` requests
promiscuous receive mode. Closing that open restores ordinary receive filtering.
The host checks destination addresses while the worker restores the adapter's filter.
Adapters can restrict which traffic reaches the host even in promiscuous mode.

The global and extended global SANA-II statistics use advertised ECM receive and
transmit packet counts when available. They add adapter receive errors and drops
to the corresponding host counters. If a device counter cannot be read, its
reported total continues using host counts until the next online transition,
which takes a fresh device baseline. Device counters are sampled relative to
the online session.
The extended statistics account for a 32-bit counter wrap between samples.

`<interfaces/usb2ecm.h>` defines `USB2_ETH_CMD_ECM_CONTROL` for ECM devices.
It reports the descriptor's filter counts and statistics bitmap, reads a raw
device statistic, and queries, sets or clears a numbered power pattern filter.
Raw statistics retain the adapter's own 32-bit count. Power filter writes report
the adapter's active status after the operation. Set patterns remain until
cleared or reset. This command programs device patterns. Host suspend and USB
remote wake signalling require separate system support.
[USB-IF CDC ECM 1.2, §§5.4 and 6.2](https://www.usb.org/document-library/class-definitions-communication-devices-12)

## CDC NCM, EEM, and RNDIS

Install the matching class files beside the same `eth_CDC_ECM.Driver`.
Each class registers an Ethernet unit on `usb2ethernet.device`.

- `eth_CDC_NCM.Class` uses NTB16 or NTB32 in NCM 1.0 mode. It selects
  NTB32 when the adapter advertises and accepts it and a full Ethernet
  frame fits the adapter's transfer limits and the driver's 16 KiB block
  limit. The driver accepts bundled frames and validates and strips any
  receive-side CRC. For native devices that advertise NCM 1.1, the driver
  attempts Extended Mode with basic NTBX traffic and link-state notifications
  in either standard or unified form. When the enabled medium advertises
  unified notifications, the driver requests them without changing its link
  settings. The driver also requests a limit of 64 datagrams per receive NTB
  when the function advertises that option. Extended NTBs use the February 2026
  metadata layout. If setup fails, it falls back to NCM 1.0 when the
  function can be returned to legacy mode. Native NCM batches up to eight
  queued Ethernet writes in an NTB16, NTB32, or Extended NTB, subject to
  the adapter's transfer size, alignment, and datagram limits. A lone
  write is submitted within the same worker turn. Each write gets its own
  SANA-II reply. Once a frame enters the batch, canceling its write request
  leaves the other writes in the USB transfer. The canceled frame may still
  be transmitted. A short USB write fails the whole block.
  The driver requires an Ethernet functional descriptor, a valid MAC address string and the
  associated CDC Data interface, located through the Union descriptor or
  the NCM Interface Association Descriptor.
- `eth_CDC_EEM.Class` uses EEM packet framing on the interface's bulk pipes.
  It checks CRCs, reads packet bundles across consecutive USB reads, responds
  to echo commands, and assigns a locally administered MAC address based on the USB port path when available.
- `eth_RNDIS*.Class` binds the RNDIS control interface. The driver uses the
  CDC Union descriptor to find the paired data interface, initializes
  connectionless Ethernet, reads the MAC, and sets the receive filter.
  It handles link notifications and idle keepalives, sends one frame per
  message, and accepts bundled Ethernet messages.

These paths are limited to 1,514-byte Ethernet frames. Use the adapter's
assigned MAC in SANA-II. Host fixtures cover packet framing for NCM, EEM,
and RNDIS. AmigaOS 4.1 in QEMU initialized an RNDIS adapter and registered
its SANA-II unit. An end-to-end packet exchange in the guest and physical
adapter testing are pending.

### NCM 1.1 optional features

Set `ENV:USB2/USB2-NCM-Offloads` to `1` before connecting the adapter to
request device-generated Ethernet FCS and the VLAN and receive-checksum
offloads it advertises. The driver preserves 802.1Q tags in frames passed
to SANA-II, rebuilding tags stripped by the adapter. It counts and drops
individual frames on a reported IP, TCP or UDP checksum error.

An application can pass a complete Ethernet frame as a raw SANA-II write
using either checksum command in `<interfaces/usb2ncm.h>`.

- `USB2_ETH_CMD_NCM_TX_IP4_CHECKSUM` asks the adapter to insert the IPv4
  header checksum and the Ethernet FCS. Supply any transport checksum.
- `USB2_ETH_CMD_NCM_TX_TRANSPORT_CHECKSUM` asks the adapter to insert the TCP
  or UDP checksum and the Ethernet FCS. Supply the IPv4 header checksum for
  IPv4 frames. The command accepts unfragmented IPv4 without options and
  IPv6 with TCP or UDP immediately after the base header.

Both commands require the adapter to advertise the requested checksum
offload. The commands work independently of the environment setting. Native
NCM aligns its transmit payload after up to two VLAN tags retained in the
NTB. With the 1,514-byte frame limit, a single VLAN tag leaves 1,496 bytes
for the Ethernet payload.

`USB2_ETH_CMD_NCM_FEATURES` uses `struct USB2NCMFeatures` from the same
header on the active SANA-II NCM unit. It reports advertised media-connect,
media-disconnect and magic-packet filters and allows an application to
query or explicitly enable or disable those filters on the adapter.
The host stack still needs suspend/resume and USB remote-wake integration
to wake the system. Presence offloads need a source of local address and
service state. Transmit segmentation, receive coalescing and receive-side
scaling remain open.

SANA-II device queries report negotiated ECM and native NCM Ethernet rates
when supplied by a standard or unified notification. With different
nonzero upstream and downstream rates, the query returns the lower rate.
Rates above the 32-bit SANA-II limit are capped. The driver's estimate
applies while disconnected or when the rate is unavailable. A unified
notification identifying Virtual Wire also uses the estimate. A change to
the reported rate raises `S2EVENT_CONFIGCHANGED`. [USB-IF NCM specifications](https://www.usb.org/document-library/usb-communications-class-subclass-specifications-network-control-model-devices-v11) · [SANA-II device query](https://wiki.amigaos.net/wiki/SANA-II_Revision_7)

The same driver ships an MBIM rule for native `02 0E 00` modems. MBIM negotiates
NTB32 when the modem offers it and falls back to NTB16. See
[MBIM mobile broadband](USB2MBIM.md) for setup and the modem capability probe.
[USB-IF CDC class specifications](https://www.usb.org/documents?search=CDC)

Run `USB2Legacy ncm` to list unclaimed interfaces that advertise native
NCM on alternate setting 0. Run
`USB2Legacy ncm INDEX capabilities` to read the current operating mode
and advertised extensions when that alternate is active and the interface
advertises the NCM 1.1 capability bit. The diagnostic decodes advertised
medium speeds, Ethernet pause and energy-saving features, Virtual Wire
roles, and unified notification support. It names wake and offload
capabilities and shows the raw capability bytes. It uses read-only
requests and leaves the active transport mode and alternate setting in
place. [NCM 1.1 extended capability requests](https://usb.org/document-library/usb-communications-class-subclass-specifications-network-control-model-devices-v11)

On an idle, unclaimed native NCM interface, these commands read the
standard transport parameters without changing them.

| Command after `USB2Legacy ncm INDEX` | Result |
| --- | --- |
| `parameters` | Supported NTB formats, maximum IN and OUT sizes, and alignment rules. |
| `ntb-format` | Current NTB16, NTB32 or NCM 1.1 Extended format. |
| `input-size` | Current bulk IN size and, when advertised, the datagram limit. |
| `net-address` | Current EUI-48 station address. |
| `max-datagram` | Current maximum datagram size. |
| `crc-mode` | Whether the device appends a CRC to inbound frames in NCM 1.0 mode. |

The address, datagram size and CRC queries require the corresponding
capability in the NCM Functional Descriptor.
[USB-IF CDC NCM 1.1, §7.2](https://usb.org/document-library/usb-communications-class-subclass-specifications-network-control-model-devices-v11)
