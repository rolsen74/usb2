# USB Hub Driver

The hub driver powers downstream ports, monitors status changes, and enumerates
and detaches USB devices. It accepts up to five external hub tiers. xHCI
configures the Hub slot fields with the first status endpoint and sets the
depth of external SuperSpeed hubs before downstream enumeration.
[USB 3.2 hub topology](https://e2e.ti.com/cfs-file/__key/communityserver-discussions-components-files/138/USB-3.2-Revision-1.1.pdf#page=408) · [xHCI §4.5.2](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=84)

## USB 2.0 transaction translators

On EHCI and xHCI, the driver selects an advertised multi-TT alternate before
starting downstream traffic. EHCI accounts for periodic bandwidth per
translator. xHCI records the translator route in its slot context. Both
controllers use the corresponding `CLEAR_TT_BUFFER` index. Hubs can remain in single-TT mode
when the multi-TT alternate is unavailable or safely rejected.

EHCI split isochronous capture still uses a one-frame schedule. Larger full-speed
IN packets and some same-translator combinations need a more flexible periodic
scheduler. [EHCI driver](EHCI.md)

## Status and power recovery

External SuperSpeed hubs use a two-byte status-change bitmap. The driver
backs off and reconciles port status after an interrupt failure. External
hubs also receive a periodic status sweep. A disabled or faulted port can
drain the affected device and its descendants before re-enumeration.
SuperSpeed recovery distinguishes port reset from warm link recovery and
limits repeated attempts.

Hub-wide power faults and affected port faults suspend attachment. The driver
checks that the fault has cleared, repowers affected ports, and honors the
descriptor's power-good delay before probing. Configuration admission uses
the standard USB current advertised in the configuration descriptor. Bus-powered
hubs share their upstream allowance with their children. Configuration
admission checks their combined commitments and reserves a default unit load
for each exposed downstream port. Type-C and USB Power Delivery
negotiation are separate from this policy.

Selective suspend and resume are available for eligible USB 2.0 leaf devices,
including xHCI root ports and external USB 2.0 hubs. Eligible SuperSpeed leaf
devices support explicit U3 suspend and U0 resume. Arming SuperSpeed function
remote wake and suspending a whole hub subtree remain unsupported.

## SuperSpeedPlus

USB2 reads extended port status from hubs that advertise the SuperSpeedPlus
capability. It uses the negotiated sublink rates and lane counts when it can
match the xHCI speed table. For ambiguous controller speed IDs it uses the
existing SuperSpeed fallback. SuperSpeed enumeration attempts `SET_ISOCH_DELAY` when the path descriptors
are available and continues if the request fails. U1 and U2 policy, SET_SEL latency negotiation, and port error-count
diagnostics remain open. [USB 3.2 extended port status](https://e2e.ti.com/cfs-file/__key/communityserver-discussions-components-files/138/USB-3.2-Revision-1.1.pdf#page=481)

## Build and use

The default `usb2.kmod` build includes hub support through `DRV_HUB=1`.
Run `make` from the repository root, then follow the
[stack installation steps](../README.md#install).
[USB2Analyzer](USB2Analyzer.md) displays hubs and their attached devices.
Hardware validation of the new multi-TT, power recovery, and SuperSpeed link
paths is pending.
