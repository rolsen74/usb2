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
USB2SmartCardTest UNIT=0 SLOT=0 SHORTFILE=Work:short.bin
USB2SmartCardTest UNIT=0 SLOT=0 POWEROFF
USB2SmartCardTest UNIT=0 SLOT=0 ATR VOLTAGE=2
```

The first command lists readers. The second checks whether a card is
present in slot 0. `ATR` powers on the card, prints its answer to reset
and leaves it active. `POWEROFF` deactivates the slot. On driver 1.7,
`ATR VOLTAGE=1`, `2`, or `3` requests 5 V, 3 V, or 1.8 V on a reader
that advertises the chosen voltage and leaves activation to the host.
The driver powers off the slot and waits 10 ms before applying an
explicit voltage. Use only a voltage supported by the card.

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
16 frames. `USB2SC_EventOverflow` advances the cursor to the oldest
retained frame or past a gap in interrupt capture. Query current slot
status after a gap. A detached or replaced reader returns
`USB2SC_NoReader`. The driver retries transient interrupt errors,
including an attempt to clear a stall. When retries fail, callers can
drain queued events before receiving `USB2SC_USBError`. Bulk commands
remain available. The driver logs hardware-error notifications with
their slot and sequence.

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

`SHORTFILE` sends a binary short APDU. Extended-level readers can return
chained responses to both short and extended APDUs.

Driver 1.7 adds `CommandInstance` operations for raw TPDU and character
transfers, parameter changes, and APDU-level PIN pads. The raw operations
expose the reader transport directly. Applications handle the T=0 or
T=1 protocol. For character exchange, output capacity is the expected
wire length. `USB2SCC_SetParameters` and `USB2SCC_ResetParameters` return
the applied settings. The setter is unavailable on readers using
proprietary automatic negotiation. Successful parameter reads and
changes give the driver the protocol timing used for time extensions.
When that timing is unavailable, the driver bounds the exchange with
its command deadline.

`USB2SCC_Secure` accepts a CCID PIN operation structure containing a
short VERIFY or CHANGE REFERENCE DATA template. The user enters the PIN
on a reader that advertises the requested capability. Explicit
`USB2SCC_PowerOn` uses one byte of input containing a
`USB2SmartCardVoltage` value. The original interface still uses automatic
voltage selection.

PC/SC integration and multi-command slot ownership remain pending.
The QEMU `usb-ccid` reader registered and reported an empty slot on AmigaOS 4.1.
Card power-on,
APDU exchange in QEMU, and physical reader testing are pending.

The [USB2Legacy ICCD Version A diagnostic](USB2Legacy.md#iccd-version-a-0b-00-01)
reports ICC command execution status and can retrieve an ATR or exchange
T=1 short and extended APDUs. It also supports T=0 short cases 1–3.
The [Version B diagnostic](USB2Legacy.md#iccd-version-b-0b-00-02) supports
ATR retrieval, short and extended T=1 APDUs, power-off status, and a slot
notification check on capable cards. Both ICCD paths run from the Shell.
