# USB CCID Smart Cards

USB2 binds standard bulk CCID reader interfaces with class `0B`, subclass
`00`, and protocol `00`. A reader receives the lowest available unit
number, from 0 to 31. Each slot can be queried independently. Calls are
synchronous and slots on one reader share a USB command queue.

Copy `cls_SmartCard.Class` and `cls_SmartCard.Driver` from the archive's
`usb2/Libs/USB2/` directory to `LIBS:USB2/`. Reboot to load the class rule,
then connect the reader. Run these commands from a Shell in the archive's
`usb2/Tools/` directory.

```text
USB2SmartCardTest
USB2SmartCardTest UNIT=0 SLOT=0
USB2SmartCardTest UNIT=0 SLOT=0 ATR
USB2SmartCardTest UNIT=0 WATCH
USB2SmartCardTest UNIT=0 CAPABILITIES
USB2SmartCardTest UNIT=0 SLOT=0 PARAMETERS
USB2SmartCardTest UNIT=0 SLOT=0 APDUFILE=Work:command.bin
```

The first command lists readers. The second checks whether a card is
present in slot 0. `ATR` powers on the card, prints its answer to reset
and leaves it active. Power-on requires a reader with automatic voltage
selection.

AmigaOS 4 applications can open the active `cls_SmartCard.Driver` library
and obtain its `ccid` version 1 interface. The declarations are in
`inc_Public/interfaces/usb2smartcard.h` in the source tree. Call `GetInfo`
for each unit to enumerate readers. Use `Command` to check a slot, power a
card on or off, or send a short APDU to a reader that supports APDU-level
exchange. Exchange responses include the card's two status bytes. Command
replies also provide the slot state and CCID reader error. Provide an output buffer
of at least `USB2SMARTCARD_ATR_MAX` for power-on or
`USB2SMARTCARD_APDU_RESPONSE_MAX` for exchange.

The driver also exposes `ccid-instance` version 2. Use `GetInstance` to get
the reader instance and pass it to `CommandInstance`. The command fails if
that unit now belongs to another reader. The original `ccid` interface
looks up the current reader on each call. Neither interface reserves a
slot across several calls or detects a different card in the same slot.

A too-small output buffer is rejected before the operation starts, with
the required capacity in the reply. A transport error after dispatch can
leave the outcome of an APDU unknown. If the reader cannot recover after
a fault, reconnect it to register a fresh instance.

On readers with an interrupt IN endpoint, `WATCH` reports insertions and
removals across all slots from the time the watch starts. Ctrl+C ends the
watch. Status and APDU requests can continue while it runs.

Native clients use `ccid-events` version 1 for the same notifications.
Get the reader instance through `ccid-instance`, then initialize a
cursor with `GetCursor`. Poll `ReadEvent` for one complete slot-change
bitmap. `USB2SC_NoEvent` means the cursor is current. The driver retains
16 frames. On `USB2SC_EventOverflow`, the cursor moves to the oldest
retained frame. A detached or replaced reader returns `USB2SC_NoReader`.
An interrupt transfer failure stops event capture with `USB2SC_USBError`
until the reader is reconnected. Bulk commands remain available.

`CAPABILITIES` reports the descriptor's default and maximum clocks in
kHz and data rates in bps. It queries discrete entries only when the
reader advertises a nonzero count. A zero clock count denotes just the
default and maximum clocks, which can coincide. A zero data-rate count
denotes the interval from the default through the maximum data rate. The tool reports failure
of either list separately.

Native callers use `ccid-capabilities` version 1 with the reader
instance from `GetInstance`. `GetCapabilities` returns the fixed values
and advertised list counts. `GetValues` accepts a caller-owned buffer
with capacity in `ULONG` entries and returns its result count. A small
buffer yields `USB2SC_BufferTooSmall` and the required count before any
USB request. Each list has a separate result and a failed transfer leaves
its output buffer untouched. Queries use the reader's command queue.
[USB-IF CCID §5.1 and §5.3](https://www.usb.org/sites/default/files/DWG_Smart-Card_CCID_Rev110.pdf#page=24)

`PARAMETERS` displays the reader's current T=0 or T=1 communication
settings for one slot. It does not activate the card or change settings.
The command reports an empty slot or a reader error if parameters are
unavailable.

Native callers use `ccid-parameters` version 1. Pass the reader instance
from `GetInstance` and the slot to `GetParameters`. A successful call
reports the protocol and its five or seven parameter bytes. The reply
also gives the slot state, and the output parameters remain untouched
on failure. [USB-IF CCID request](https://www.usb.org/sites/default/files/DWG_Smart-Card_CCID_Rev110.pdf#page=31) · [USB-IF CCID response](https://www.usb.org/sites/default/files/DWG_Smart-Card_CCID_Rev110.pdf#page=51)

`APDUFILE` sends one binary extended-format APDU to an active card. The
reader must advertise extended APDU exchange. Run `ATR` first if the
card is inactive. The tool displays the response data in hexadecimal
followed by SW1 and SW2. A completed exchange can carry a card error
in those status bytes.

Native callers use `USB2SCC_ExchangeExtended` with `CommandInstance`
on driver 1.6 or later. Provide an output buffer of the encoded Le plus
two bytes, or two bytes for a command without Le. An extended Le of zero
denotes 65,536 data bytes. The driver chains blocks to the reader's
advertised message size and publishes a complete response. A failure
after dispatch can leave the outcome unknown.
[USB-IF CCID XfrBlock](https://www.usb.org/sites/default/files/DWG_Smart-Card_CCID_Rev110.pdf#page=30)

The driver is experimental. PC/SC integration, PIN-pad commands, and TPDU
or character-level exchanges are outside this implementation.
The QEMU `usb-ccid` reader registered and reported an empty slot on AmigaOS 4.1.
Card power-on,
APDU exchange in QEMU, and physical reader testing are pending.

The [USB2Legacy ICCD Version A diagnostic](USB2Legacy.md#iccd-version-a-0b-00-01)
reports ICC command execution status and can activate the card to read
its ATR before powering it off. It can also exchange one short APDU on
interfaces that advertise T=1 short APDU exchange.
The [Version B diagnostic](USB2Legacy.md#iccd-version-b-0b-00-02) also
supports ATR retrieval and verifies the slot state after power-off. It
can exchange one short APDU on interfaces that advertise T=1 APDU exchange.
