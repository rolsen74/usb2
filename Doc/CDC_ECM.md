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

The driver reads link notifications when the control interface has an
interrupt endpoint. With no notification endpoint, the driver assumes that
the link is available. Use the adapter's own MAC address when configuring
the interface. Physical validation is pending.

## CDC NCM, EEM, and RNDIS

Install the matching class files beside the same `eth_CDC_ECM.Driver`.
Each class registers an Ethernet unit on `usb2ethernet.device`.

- `eth_CDC_NCM.Class` uses the NCM 1.0 transport with NTB16 or NTB32 and no
  datagram CRC. It selects NTB32 when the adapter advertises and accepts it
  and a full Ethernet frame fits within both the adapter's transfer limits
  and the driver's 16 KiB block limit. It sends one Ethernet frame per USB
  transfer and receives bundles with chained datagram tables. It requires an
  Ethernet functional descriptor, a valid MAC address string, and the
  associated CDC Data interface. NCM 1.1 adapters can use the NCM 1.0
  transport in legacy mode.
- `eth_CDC_EEM.Class` uses EEM packet framing on the interface's bulk pipes.
  It checks CRCs, reads packet bundles, responds to echo commands, and assigns
  a locally administered MAC address based on the USB port path when available.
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

The same driver ships an MBIM rule for native `02 0E 00` modems. MBIM uses
NTB16. See [MBIM mobile broadband](USB2MBIM.md) for IPv4 setup and the separate
modem capability probe.
[USB-IF CDC class specifications](https://www.usb.org/documents?search=CDC)

Run `USB2Legacy ncm` to list unclaimed interfaces that advertise native
NCM on alternate setting 0. Run
`USB2Legacy ncm INDEX capabilities` to read the current operating mode
and advertised extensions when that alternate is active and the interface
advertises the NCM 1.1 capability bit. The diagnostic names medium, wake, and offload capabilities and
prints additional capability bytes in hexadecimal. It uses read-only
requests and leaves the active transport mode and alternate setting in
place. [NCM 1.1 extended capability requests](https://www.usb.org/sites/default/files/NCM11.pdf#page=57)
