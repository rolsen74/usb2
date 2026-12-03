# USB2 for AmigaOS 4

USB2 is a USB host stack for AmigaOS 4. It supports UHCI, OHCI, EHCI, and xHCI host controllers.

## Install

1. Copy `usb2.kmod` to `SYS:Kickstart/`. Add `MODULE Kickstart/usb2.kmod` to your USB2 Kicklayout entry.
2. Copy the archive's `Devs/` and `Libs/` contents to `DEVS:` and `LIBS:`, keeping their subdirectories.
3. Reboot. Run the utilities from `Tools/`. For networking, select `usb2ethernet.device` and the unit assigned to your adapter.

Copy `Prefs/USB2` and `Prefs/USB2.info` to `SYS:Prefs/` to set default units and edit Wi-Fi profiles. [USB2Prefs guide](Doc/USB2Prefs.md)

At boot, USB2 also opens libraries matching `LIBS:USB2/pci_#?.Driver`, such as
`pci_X5000_Audio.Driver`. Each library probes its own hardware and registers
its services during initialization. A successfully opened library stays
resident for the rest of the boot session.

## Guides

- Host controllers and built-in drivers. [EHCI](Doc/EHCI.md), [OHCI](Doc/OHCI.md), [UHCI](Doc/UHCI.md), [xHCI](Doc/XHCI.md), [hubs](Doc/HUB.md), [HID](Doc/HID.md), [mass storage](Doc/MSD.md)
- USB classes. [Audio](Doc/Audio.md), [AHI](Doc/AHI.md), [video](Doc/Video.md), [printers](Doc/Printer.md), [PTP and MTP](Doc/PTP.md), [serial](Doc/PL2303.md), [smart cards](Doc/SmartCard.md)
- Networking. [RTL8152](Doc/RTL8152.md), [RTL8188EU](Doc/RTL8188.md), [RT2870](Doc/RT2870.md), [Wi-Fi setup](Doc/USB2WirelessManager.md)
- Bluetooth requires the companion stack. [Bluetooth2](https://github.com/rolsen74/bt2), [USB Bluetooth guide](Doc/USB2BluetoothTest.md)
- Tools and controllers. [USB2Analyzer](Doc/USB2Analyzer.md), [Competition Pro](Doc/CompPro.md), [Xbox 360](Doc/Xbox360.md)

---

<details>
<summary>USB class support</summary>

**Untested** marks implementations awaiting validation. Remove the marker after testing.

| Host controller | Status |
| --- | --- |
| UHCI | Supported (Untested) |
| OHCI | Supported |
| EHCI | Supported |
| xHCI | Supported (Untested) |

The table covers the entries on the [USB-IF Defined Class Codes page](https://www.usb.org/defined-class-codes). It also lists the CDC control subclasses and a few protocol values that the individual class specifications define in more detail. `--` means the USB-IF summary leaves the field to the class specification or vendor. Status describes the implementation in this repository, including its Shell tools. **Partial** means the description identifies the available subset.

| Class | Subclass | Protocol | Status | Description |
| --- | --- | --- | --- | --- |
| `0x00` | `0x00` | `0x00` | Supported | Device class is determined from its interface descriptors. |
| `0x01` | `--` | `--` | Partial (Untested) | Playback and capture on compatible UAC1–UAC4 devices, including native float and encoded transport. UAC4 mode switching and grouped controls. MIDI 1.0 and 2.0 support. [Audio](Doc/Audio.md), [MIDI](Doc/USB2MIDI.md) |
| `0x02` | `--` | `--` | Partial (Untested) | Communications and CDC Control. Support depends on the subclass and protocol below. [USB-IF CDC specifications](https://www.usb.org/documents?search=CDC) |
| `0x02` | `0x01` | `--` | Supported (Untested) | Direct Line Control. Hook state, ring notifications, and optional pulse dialing and auxiliary-jack controls. [USB2CDC](Doc/USB2CDC.md#direct-line-control-02-01) |
| `0x02` | `0x02` | `--` | Partial (Untested) | Abstract Control Model (ACM). Serial transport, encapsulated commands and responses, device line coding readback, runtime DTR/RTS and capability-gated interrupt or bulk notifications. The `02/02/FF` binding is reserved for RNDIS. [CDC ACM serial](Doc/PL2303.md), [RNDIS](Doc/CDC_ECM.md) |
| `0x02` | `0x03` | `--` | Supported (Untested) | Telephone Control. PSTN line and ringer controls, call and line notifications, and Wireless Mobile encapsulated AT commands. [USB2CDC](Doc/USB2CDC.md) |
| `0x02` | `0x04` | `--` | Partial (Untested) | ISDN Multi-Channel Control. Validated terminal topology and interface mapping, parameter requests, framed interrupt or bulk notifications, raw bulk and isochronous I/O, and continuous duplex streaming with gap reporting on compatible EHCI, OHCI, UHCI, and xHCI controllers with Contiguous Frame ID support. Applications provide ISDN call control and protocol wrappers. [USB2CDC](Doc/USB2CDC.md#multi-channel-control-02-04) |
| `0x02` | `0x05` | `0x00` | Supported (Untested) | CAPI Control. CAPI 2.0 profile reads and framed USB message transport with inline `DATA_B3` data. [USB2CDC](Doc/USB2CDC.md#capi-control-02-05) |
| `0x02` | `0x06` | `0x00` | Supported (Untested) | Ethernet Networking Control Model (ECM) through `usb2ethernet.device`, with carrier and bitrate notifications, device statistics, multicast and power-pattern filters, selective USB 2.0 suspend and remote resume, and exclusive promiscuous mode. [CDC Ethernet](Doc/CDC_ECM.md) |
| `0x02` | `0x07` | `0x00` | Partial (Untested) | ATM Networking Control. Bulk Type 1 cell streams, advertised Type 2 and 3 segments, raw isochronous service intervals, statistics, and link notifications. Empty isochronous OUT intervals are unavailable. [USB2CDC](Doc/USB2CDC.md#atm-networking-control-02-07) |
| `0x02` | `0x08` | `0x00` | Supported (Untested) | Wireless Handset Control. Discovers the interfaces that make up a logical handset. [USB2CDC](Doc/USB2CDC.md) |
| `0x02` | `0x09` | `--` | Supported (Untested) | Device Management. Validates the command descriptor and interrupt endpoint at attach. Exposes encapsulated commands, responses and retryable Response Available notifications through the CDC SDK. [USB2CDC](Doc/USB2CDC.md#device-management-02-09) |
| `0x02` | `0x0A` | `--` | Supported (Untested) | Mobile Direct Line Model USB transport. GUID and Detail descriptors, model-defined control and notifications on the default control alternate, and raw transfers on CDC bulk data interfaces. [USB2CDC](Doc/USB2CDC.md#mobile-direct-line-model-02-0a) |
| `0x02` | `0x0B` | `0x00` | Supported (Untested) | OBEX packet transport and service descriptor decoding. Applications provide the object-exchange session. [USB2CDC](Doc/USB2CDC.md#obex-02-0b-00) |
| `0x02` | `0x0C` | `0x07` | Supported (Untested) | Ethernet Emulation Model (EEM) through `usb2ethernet.device`, with receive bundles that can span multiple USB reads. [CDC Ethernet](Doc/CDC_ECM.md) |
| `0x02` | `0x0D` | `0x00` | Supported (Untested) | Network Control Model (NCM) with NTB16, NTB32, NCM 1.1 Extended NTBs, unified medium notification negotiation, and transmit aggregation. SANA-II reports the negotiated rate and uses advertised hardware Ethernet filters and statistics. Optional capabilities include FCS, VLAN, checksum and transmit segmentation offload, TCP/UDP receive coalescing, RSS, ARP/IPv6 NS/mDNS presence, and wake filters with wake-reason reporting. Selective USB 2.0 suspend and remote resume are available on OHCI, UHCI, and EHCI. Applications configure presence and offloads through SANA-II. USB2Legacy reports transport parameters and extended capabilities. [CDC Ethernet](Doc/CDC_ECM.md), [USB2MBIM](Doc/USB2MBIM.md) |
| `0x02` | `0x0D` | `0xFE` | Supported (Untested) | Native NCM Ethernet with external command-set GUID and details, encapsulated requests and responses, and response-ready notifications. Compatible dual-mode modems can use MBIM. [CDC Ethernet](Doc/CDC_ECM.md#ncm-external-command-set), [USB2MBIM](Doc/USB2MBIM.md) |
| `0x02` | `0x0E` | `0x00` | Partial (Untested) | Mobile Broadband Interface Model (MBIM). Primary IPv4, IPv6 or dual-stack SANA-II session with carrier authentication, automatic reconnect, and live IP configuration reporting. IPv6 can use static settings or SLAAC in the host TCP/IP stack. Data uses NTB16 or NTB32. USB2MBIM supports fragmented commands and replies, dual-mode modem probes, SIM PIN1, radio control and modem diagnostics. Additional IP sessions and DSS use raw datagram queues through the SDK and the `stream` Shell command. Additional IP sessions wait for the modem’s session MTU before accepting traffic. [USB2MBIM](Doc/USB2MBIM.md) |
| `0x03` | `--` | `--` | Partial | Keyboards, mice, pen tablets, touchscreens, touchpads, and native gamepad polling. Includes calibrated touchscreen input, two-finger touchpad scrolling, touch frame history, playback controls, and raw HID reports. AmigaInput integration is pending. [HID](Doc/HID.md) |
| `0x05` | `--` | `--` | Partial (Untested) | Physical Interface Device class. USB2 discovers HID PID reports, reads feature reports including pool information and device-wide gain, and sends output or feature reports. Dedicated Device Gain Feature reports support setting and readback. Supports interrupt OUT and PID state snapshots. Applications manage force-feedback effects. [HID and PID](Doc/HID.md#physical-interface-devices) |
| `0x06` | `0x01` | `0x01` | Supported | Still Image Capture using PTP, with reported storage capacity and free space in DOS volume information, per-store write protection, device-reported file modification dates and directory refresh on ObjectAdded, ObjectRemoved, and ObjectInfoChanged. MTP recognition through the DeviceInfo vendor extension ID is untested. [PTP and MTP](Doc/PTP.md) |
| `0x07` | `0x01` | `0x00` |  | Reserved printer protocol. |
| `0x07` | `0x01` | `0x01` | Supported (Untested) | Unidirectional USB printing and IEEE 1284 identification through `usb2printer.device`. [Printer](Doc/Printer.md) |
| `0x07` | `0x01` | `0x02` | Supported (Untested) | Printing and IEEE 1284 identification on bidirectional interfaces through `usb2printer.device`. [Printer](Doc/Printer.md) |
| `0x07` | `0x01` | `0x03` | Partial (Untested) | IEEE 1284.4 (DOT4) printing through the `PRINT` channel and IEEE 1284 identification. Physical printer testing is pending. [Printer](Doc/Printer.md) |
| `0x07` | `0x01` | `0x04` | Partial (Untested) | IPP-over-USB printer attributes including loaded paper size, source, and type, plus copy, side, paper, quality, resolution, color mode, pages-per-impression, orientation, output bin, finishing, page-range, and job priority capabilities, consumable supply levels, printer identification, format validation and job submission with optional copy counts, print sides, paper selection, print quality, resolution, color mode, pages per impression, orientation, job names, output bin selection, multiple finishing operations, page ranges, and job priority, queue and completed-job listing, job status and progress counters for impressions, sheets, and processed data, cancellation, indefinite or named-period hold, and release from Shell. [USB2Legacy](Doc/USB2Legacy.md#ipp-over-usb) |
| `0x07` | `0x01` | `0xFF` | Device-specific | Vendor-specific printer protocol. [USB Printer Class specification](https://www.usb.org/sites/default/files/usbprint11a021811.pdf) |
| `0x08` | `--` | `--` | Partial | Mass storage using Bulk-Only Transport, UFI CB and CBI, and experimental high-speed UAS with multi-LUN discovery. Optional per-LUN SCSI serial, designator, block limits, block device characteristics, logical block provisioning, and caching mode queries on transparent SCSI units. [Mass storage](Doc/MSD.md) |
| `0x08` | `0x04` | `0x00` | Supported (Untested) | Full-speed single-LUN UFI floppy storage using Control/Bulk/Interrupt transport with media geometry. [Mass storage](Doc/MSD.md#ufi-controlbulkinterrupt) |
| `0x08` | `0x04` | `0x01` | Supported (Untested) | Full-speed single-LUN UFI floppy storage using Control/Bulk transport with REQUEST SENSE completion and media geometry. [Mass storage](Doc/MSD.md#ufi-controlbulk) |
| `0x08` | `0x04` | `0x50` | Supported (Untested) | UFI floppy storage using Bulk-Only Transport with media geometry. [Mass storage](Doc/MSD.md#ufi-floppy-geometry) |
| `0x09` | `0x00` | `0x00` | Supported | Full-speed USB hub. [Hub driver](Doc/HUB.md) |
| `0x09` | `0x00` | `0x01` | Supported | High-speed hub with one transaction translator. [Hub driver](Doc/HUB.md) |
| `0x09` | `0x00` | `0x02` | Partial | High-speed hub with multiple transaction translators. USB2 uses its single-translator alternate setting. [Hub driver](Doc/HUB.md) |
| `0x09` | `0x00` | `0x03` | Supported | SuperSpeed hub on xHCI. [Hub driver](Doc/HUB.md) |
| `0x0A` | `--` | `--` | Partial (Untested) | CDC Data interfaces paired with supported CDC control drivers. [USB2CDC](Doc/USB2CDC.md), [CDC Ethernet](Doc/CDC_ECM.md) |
| `0x0B` | `--` | `--` | Partial (Untested) | Smart card class. CCID `0x00/0x00` with slot-change notifications, T=0/T=1 slot parameters, reader clock and data-rate inventory, and extended APDU exchange on capable readers, ICCD Version A `0x00/0x01` status, ATR retrieval, and short APDU exchange, and ICCD Version B `0x00/0x02` ATR retrieval, power-off, slot status, short APDU exchange, and chained extended APDU exchange on capable readers. [Smart cards](Doc/SmartCard.md) · [ICCD Version A](Doc/USB2Legacy.md#iccd-version-a-0b-00-01) · [ICCD Version B](Doc/USB2Legacy.md#iccd-version-b-0b-00-02) |
| `0x0D` | `0x00` | `0x00` | Partial (Untested) | USB Content Security. Descriptor decoding, channel settings, and notifications. Content protection methods are pending. [USB2Legacy](Doc/USB2Legacy.md#usb-content-security-0d-00-00) |
| `0x0E` | `--` | `--` | Partial (Untested) | USB Video Class (UVC). MJPEG and YUY2 camera capture. Brightness, contrast, gain, saturation, and sharpness queries on idle bound cameras. USB2Legacy covers all 19 standard Processing Unit controls with current values, applicable ranges and defaults, synchronous writes with readback, and Camera Terminal autofocus, auto-exposure mode, and absolute exposure time. [Video](Doc/Video.md) · [USB2Legacy](Doc/USB2Legacy.md#uvc-processing-unit-controls) |
| `0x0F` | `--` | `--` | Supported (Untested) | Personal Healthcare Device Class transport. Endpoint status and QoS, raw and metadata-grouped bulk transfers, and Interrupt IN capture. [USB2Legacy](Doc/USB2Legacy.md#personal-healthcare-0f-00-00) |
| `0x10` | `0x01` | `0x00` |  | AVControl (undefined protocol). |
| `0x10` | `0x01` | `0x10` | Partial (Untested) | AVControl 1.0. Reads AV descriptions and supports addressed current and staged property reads and writes, plus immediate and event-synchronized commits of staged values from Shell. [USB2AV](Doc/USB2AV.md) |
| `0x10` | `0x02` | `0x00` |  | AVData video streaming (undefined protocol). |
| `0x10` | `0x02` | `0x10` | Partial (Untested) | AVData video streaming 1.0. Raw isochronous capture. [USB2AV](Doc/USB2AV.md) |
| `0x10` | `0x03` | `0x00` |  | AVData audio streaming (undefined protocol). |
| `0x10` | `0x03` | `0x10` | Partial (Untested) | AVData audio streaming 1.0. Raw isochronous capture. [USB2AV](Doc/USB2AV.md) |
| `0x11` | `0x00` | `0x00` | Supported (Untested) | Billboard. The stack reads capabilities and Analyzer displays alternate-mode status. [USB2Analyzer](Doc/USB2Analyzer.md) |
| `0x12` | `0x00` | `0x00` | Partial (Untested) | USB Type-C Bridge descriptors and USB PPM queries for platform capabilities with feature flags and revisions, connector capabilities and detailed status, bounded connector-change watching, current, advertised, and maximum local Source PDO pages, local Sink PDO pages, partner Source and Sink PDO pages, and command error details. PDO queries decode Fixed, Battery, and Variable Supply capabilities, plus SPR PPS and SPR AVS Source capabilities. [USB2Legacy](Doc/USB2Legacy.md#usb-type-c-bridge-12-00-00) |
| `0x13` | `0x00` | `0x00` | Partial (Untested) | VESA USB Bulk Display. Analyzer decodes stream sink mappings and validates the data and notification endpoints for the selected alternate setting. The Shell tool supports notification monitoring, raw command and response transfers, time-correlation reports, and pre-encoded primary, secondary, and cursor data. [USB2Legacy](Doc/USB2Legacy.md#vesa-bulk-display) |
| `0x14` | `0x00` | `0x01` | Partial (Untested) | MCTP 1.x management-controller and managed-device endpoints. High-speed packet transport and direct bus-owner discovery, EID assignment and role reporting, endpoint and network UUID queries, message type inventory, base or message-type version queries, peer rate-limit reporting, vendor capability inventory, routing table pages, and hot-plug monitoring. [USB2Legacy](Doc/USB2Legacy.md#mctp-over-usb-14-00-01-and-14-01-01) |
| `0x14` | `0x00` | `0x02` |  | Reserved for MCTP 2.x management-controller and managed-device endpoints. [DMTF DSP0283](https://www.dmtf.org/sites/default/files/standards/documents/DSP0283_1.1.0.pdf) |
| `0x14` | `0x01` | `0x01` | Partial (Untested) | MCTP 1.x host interface endpoint. High-speed packet transport and direct bus-owner discovery, EID assignment and role reporting, endpoint and network UUID queries, message type inventory, base or message-type version queries, peer rate-limit reporting, vendor capability inventory, routing table pages, and hot-plug monitoring. [USB2Legacy](Doc/USB2Legacy.md#mctp-over-usb-14-00-01-and-14-01-01) |
| `0x14` | `0x01` | `0x02` |  | Reserved for MCTP 2.x host interface endpoints. [DMTF DSP0283](https://www.dmtf.org/sites/default/files/standards/documents/DSP0283_1.1.0.pdf) |
| `0x3C` | `0x00` | `0x00` | Partial (Untested) | I3C Device Class over USB. Primary controller initialization, target details, available buffer size, decoded initialization and notification capabilities, advertised HDR modes, SDR private reads and writes, decoded initialization, address-change and bus-error notifications, and raw bulk exchange. [USB2Legacy](Doc/USB2Legacy.md#usb-i3c-3c-00-00) |
| `0xDC` | `0x01` | `0x01` | Partial (Untested) | USB 2.0 compliance fixture single-step Device Descriptor read for `1A0A:0107`. [USB2Legacy](Doc/USB2Legacy.md#usb-20-compliance-fixture) |
| `0xDC` | `0x02` | `0x00` | Not implemented | Vendor-defined debug target. |
| `0xDC` | `0x02` | `0x01` | Partial (Untested) | GNU remote debugging capability query over DbC. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xDC` | `0x03` | `0x00` |  | Undefined protocol. |
| `0xDC` | `0x03` | `0x01` | Not implemented | Vendor-defined trace over an xHCI Debug Capability (DbC). |
| `0xDC` | `0x04` | `0x00` |  | Undefined protocol. |
| `0xDC` | `0x04` | `0x01` | Not implemented | Vendor-defined design-for-debug or test protocol over DbC. |
| `0xDC` | `0x05` | `0x00` | Not implemented | Vendor-defined trace over a general-purpose Debug Device Capability (DvC) endpoint. |
| `0xDC` | `0x05` | `0x01` | Partial (Untested) | GNU remote debugging capability query over DvC. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xDC` | `0x06` | `0x00` |  | Undefined protocol. |
| `0xDC` | `0x06` | `0x01` | Not implemented | Vendor-defined design-for-debug or test protocol over DvC. |
| `0xDC` | `0x07` | `0x00` |  | Undefined protocol. |
| `0xDC` | `0x07` | `0x01` | Not implemented | Vendor-defined trace over DvC. |
| `0xDC` | `0x08` | `0x00` |  | Undefined protocol. |
| `0xE0` | `0x01` | `0x01` | Supported (Untested) | USB Bluetooth HCI transport. Requires the companion Bluetooth stack. [USB2Bluetooth](Doc/USB2BluetoothTest.md) |
| `0xE0` | `0x01` | `0x02` | Partial (Untested) | UWB Radio Control Interface. Raw command and event access. [USB2UWB](Doc/USB2UWB.md) |
| `0xE0` | `0x01` | `0x03` | Supported (Untested) | Remote NDIS over Ethernet. [RNDIS](Doc/CDC_ECM.md) |
| `0xE0` | `0x01` | `0x04` | Partial (Untested) | Bluetooth Alternate MAC/PHY (AMP) controller capability query. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xE0` | `0x02` | `0x01` | Partial (Untested) | Wireless USB Host Wire Adapter control and data. Descriptor and remote-pipe inspection on WAMP devices. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xE0` | `0x02` | `0x02` | Partial (Untested) | Wireless USB Device Wire Adapter control and data. Descriptor and remote-pipe inspection on WAMP devices. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xE0` | `0x02` | `0x03` | Not implemented | Wireless USB Device Wire Adapter isochronous interface. |
| `0xEF` | `0x01` | `0x01` | Partial (Untested) | ActiveSync bulk transport. A client supplies the sync protocol. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xEF` | `0x01` | `0x02` | Partial (Untested) | Palm Sync transport and HotSync endpoint selection. A client supplies the sync protocol. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xEF` | `0x02` | `0x01` | Supported (Untested) | Composite device with Interface Association Descriptors. USB2 groups interfaces by function. |
| `0xEF` | `0x02` | `0x02` | Partial (Untested) | Wireless USB Wire Adapter Multifunction Peripheral. Adapter and remote-pipe inspection. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xEF` | `0x03` | `0x01` | Partial (Untested) | Wireless USB Cable-Based Association. Wired request and response transport. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xEF` | `0x04` | `0x01` | Supported (Untested) | RNDIS over Ethernet. [RNDIS](Doc/CDC_ECM.md) |
| `0xEF` | `0x04` | `0x02` | Partial (Untested) | RNDIS over Wi-Fi. Advertised signal strength for associated adapters, control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. Wi-Fi diagnostics report the advertised SSID, BSSID, supported and current radio network types, and infrastructure mode. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x04` | `0x03` | Partial (Untested) | RNDIS over WiMAX. Control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x04` | `0x04` | Partial (Untested) | RNDIS over WWAN. Control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x04` | `0x05` | Partial (Untested) | RNDIS carrying raw IPv4 datagrams. Control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x04` | `0x06` | Partial (Untested) | RNDIS carrying raw IPv6 datagrams. Control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x04` | `0x07` | Partial (Untested) | RNDIS over GPRS. Control and capability queries, plus link state, speed, supported and active media, physical medium, frame limits, hardware status, packet counters, and vendor ID, version, and description when supported, plus station addresses and multicast capacity on 802.3 devices. [USB2Legacy](Doc/USB2Legacy.md#rndis-media-control) |
| `0xEF` | `0x05` | `0x00` | Supported (Untested) | USB3 Vision GenCP memory control. Register reads, acknowledged writes, and stacked operations on cameras that advertise them. [USB2Legacy](Doc/USB2Legacy.md#usb3-vision-control) |
| `0xEF` | `0x05` | `0x01` | Partial (Untested) | USB3 Vision legacy and MultiEvent capture of enabled event notifications without acknowledgments. [USB2Legacy](Doc/USB2Legacy.md#usb3-vision-events) |
| `0xEF` | `0x05` | `0x02` | Partial (Untested) | USB3 Vision single-frame and counted sequence capture from a configured stream, with image leader and trailer metadata, common pixel-format names, failed-frame status reporting, and single-frame Mono8, unpacked Mono10, unpacked Mono12, unpacked Mono14, or Mono16 PGM and RGB8 or BGR8 PPM export. [USB2Legacy](Doc/USB2Legacy.md#usb3-vision-stream) |
| `0xEF` | `0x06` | `0x01` | Not implemented | Stream Transport Efficient Protocol (STEP) for content protection. |
| `0xEF` | `0x06` | `0x02` | Not implemented | STEP RAW content-protection transport. |
| `0xEF` | `0x07` | `0x01` | Supported (Untested) | DVB Common Interface function discovery. Lists the command interface with its associated media and CDC EEM interfaces when present. [USB2Legacy](Doc/USB2Legacy.md#dvb-common-interface-discovery) |
| `0xEF` | `0x07` | `0x01` | Partial (Untested) | DVB Common Interface command transport, Resource Manager v1 profile exchange, Application Information v1 enquiries, and Conditional Access v1 system ID discovery. [USB2Legacy](Doc/USB2Legacy.md#dvb-common-interface-commands) |
| `0xEF` | `0x07` | `0x02` | Partial (Untested) | DVB Common Interface media interface with MPEG transport-stream fragment I/O. [USB2Legacy](Doc/USB2Legacy.md) |
| `0xEF` | `0x08` | `0x01` | Partial (Untested) | OCP Secure Firmware Recovery capabilities with timing, PCI and UUID device identity, device status with state and protocol error labels, recovery configuration, recovery status, hardware status, and indirect memory-window status queries. [USB2Legacy](Doc/USB2Legacy.md#ocp-secure-firmware-recovery) |
| `0xEF` | `0x09` | `0x01` | Supported (Untested) | OCP OBMF-ICP USB message transport over bulk and advertised interrupt endpoints. Applications manage OBMF channels. [USB2Legacy](Doc/USB2Legacy.md#ocp-obmf-icp) |
| `0xFE` | `0x01` | `0x01` | Supported (Untested) | DFU runtime discovery and detach. Host-driven port reset is available over USB 1.x and 2.0 links with a nonzero detach timeout. [USB2DFU](Doc/USB2DFU.md) |
| `0xFE` | `0x01` | `0x02` | Supported (Untested) | DFU mode. Standard firmware upload and download. [USB2DFU](Doc/USB2DFU.md) |
| `0xFE` | `0x02` | `0x00` | Supported (Untested) | USB IrDA bridge class controls and bidirectional IrLAP frame transport. [USB2Legacy](Doc/USB2Legacy.md#usb-irda-bridge) |
| `0xFE` | `0x03` | `0x00` | Supported (Untested) | USB Test and Measurement Class (USBTMC). Bulk instrument commands, queries, and abort and clear recovery. [USB2TMC](Doc/USB2TMC.md) |
| `0xFE` | `0x03` | `0x01` | Supported (Untested) | USBTMC USB488. Status bytes, service requests, triggers, and remote and local controls. [USB2TMC](Doc/USB2TMC.md#usb488) |
| `0xFF` | `0x00` | `0x00` | Device-specific | Vendor-specific device or interface. USB-IF assigns no standard protocol to this combination. Binding depends on additional identifiers such as VID:PID and a matching driver rule. |
| `0xFF` | `0xFF` | `0x00` | Device-specific (Untested) | Android-style MTP with reported storage capacity and free space in DOS volume information, per-store write protection, device-reported file modification dates and directory refresh on ObjectAdded, ObjectRemoved, and ObjectInfoChanged, matched when the USB interface string is exactly `MTP`. Other interfaces with these values can use vendor-defined protocols. [PTP and MTP](Doc/PTP.md) |
| `0xFF` | `--` | `--` | Device-specific | Other vendor-specific device and interface codes. See the device's driver rules for support. [FTDI and PL2303 serial](Doc/PL2303.md), [USB-IF class codes](https://www.usb.org/defined-class-codes) |

</details>

---

<details>
<summary>Archive layout</summary>

```text
usb2/
├── Devs/
│   ├── AHI/
│   │   └── usb2.audio
│   ├── AudioModes/
│   │   └── USB2
│   ├── Firmware/
│   │   ├── rt2870.bin
│   │   ├── rt2870.licence
│   │   ├── rtl8188eufw.bin
│   │   └── rtl8188eufw.licence
│   ├── Networks/
│   │   └── usb2ethernet.device
│   ├── usb2parallel.device
│   ├── usb2printer.device
│   └── usb2serial.device
├── Kickstart/
│   └── usb2.kmod
├── Libs/
│   ├── USB2/
│   │   ├── cls_Audio.Class
│   │   ├── cls_Audio.Driver
│   │   ├── pci_AC97.Driver
│   │   ├── pci_ES1370.Driver
│   │   ├── pci_VirtIOSound.Driver
│   │   ├── cls_Bluetooth.Class
│   │   ├── cls_Bluetooth.Driver
│   │   ├── cls_CDCACM.Class
│   │   ├── cls_MTP.Class
│   │   ├── cls_PTP.Class
│   │   ├── cls_PTP.Driver
│   │   ├── cls_Printer.Class
│   │   ├── cls_Printer.Driver
│   │   ├── cls_SmartCard.Class
│   │   ├── cls_SmartCard.Driver
│   │   ├── misc_Wacom.Class
│   │   ├── misc_Wacom.Driver
│   │   ├── cls_Video.Class
│   │   ├── cls_Video.Driver
│   │   ├── misc_PlayStationEye.Class
│   │   ├── eth_RT2870.Class
│   │   ├── eth_RT2870.Driver
│   │   ├── eth_AX88772.Class
│   │   ├── eth_AX88772.Driver
│   │   ├── eth_Pegasus.Class
│   │   ├── eth_Pegasus.Driver
│   │   ├── eth_RTL8152.Class
│   │   ├── eth_RTL8152.Driver
│   │   ├── eth_RTL8188EU.Class
│   │   ├── eth_RTL8188EU.Driver
│   │   ├── eth_RTL8821CU.Class
│   │   ├── eth_RTL8821CU.Driver
│   │   ├── eth_SiS163U.Class
│   │   ├── eth_SiS163U.Driver
│   │   ├── ser_FTDI.Class
│   │   ├── ser_FTDI.Driver
│   │   ├── ser_PL2303.Class
│   │   └── ser_PL2303.Driver
│   ├── usb2wifi.library
│   ├── usb2wpa.library
│   ├── usb2wpa2.library
│   └── usb2wpa3.library
├── Prefs/
│   └── USB2
├── SDK/
│   ├── include/
│   └── lib/libusb2sdr.a
└── Tools/
    ├── USB2Analyzer
    ├── USB2AudioTest
    ├── Bluetooth
    ├── USB2Braille
    ├── USB2CAMD
    ├── USB2DFU
    ├── USB2DVBTest
    ├── USB2Gamepads
    ├── USB2MBIM
    ├── USB2MIDI
    ├── USB2SDR
    ├── USB2SDRTest
    ├── USB2SerialMonitor
    ├── USB2SmartCardTest
    ├── USB2TMC
    ├── USB2TypeC
    ├── USB2U2F
    ├── USB2VideoTest
    ├── USB2Weather
    └── USB2WirelessManager
```

</details>

---

## Build

Use the AmigaOS 4 cross-compiler. Run `make` for the stack or `make -f makefile_archive` to build `usb2.lha` with `lha` installed.

See [USB2SDR and USB2SDRTest](Doc/USB2SDRTest.md) for receiver support, capture, and live FM.

See [CAMD over USB2](Doc/USB2CAMD.md) for MIDI playback and input in CAMD applications.

See [USB MIDI](Doc/USB2MIDI.md) and [USB test and measurement](Doc/USB2TMC.md) for
the Shell tools for MIDI streaming and instrument commands.
See [USB firmware upgrade](Doc/USB2DFU.md), [CDC ECM Ethernet](Doc/CDC_ECM.md), and
[USB mass storage](Doc/MSD.md) for DFU, class-based Ethernet, and experimental UAS.

See [USB2TypeC](Doc/USB2TypeC.md) for experimental firmware-managed
cable properties, Power Delivery role swaps, and DisplayPort Alt Mode on
supported controllers.

See [Baum braille displays](Doc/USB2Braille.md) and [FIDO U2F security keys](Doc/USB2U2F.md)
for the Shell tools and QEMU setup.

See [Fine Offset weather stations](Doc/USB2Weather.md) for the USB weather reader.

## License

Copyright 2012–2026 Rene W. Olsen. [GPL-3.0-or-later](LICENSE).
