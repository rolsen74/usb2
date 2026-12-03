# USB HID

The HID driver handles USB keyboards and mice in boot and report modes
and binds standalone HID Keypad and Pointer collections. Keyboard
rollover preserves the affected key array while processing valid
modifier updates. Report-mode keyboards use their interrupt OUT
endpoint for LEDs when available. LED failures receive bounded retries.
Horizontal AC Pan works with Mouse, Pointer and Consumer Control
collections.
The driver uses the cached HID class descriptor where it is valid.
Report mode drops incomplete packets before decoding them, so missing fields
do not generate false key or button releases.

USB HID pen tablet support handles absolute X/Y, pressure, proximity, tip
and barrel buttons, tilt and twist across numbered reports. Unavailable
hover coordinates preserve the last valid position. Eraser contact is
available as a primary pointer action. See [QEMU Wacom PenPartner](Wacom.md)
for the external tablet driver, which shares held-button state with the
built-in HID driver when both come from the current archive.

USB HID touchscreen collections map one finger to the AmigaOS pointer. Touch
presses the left mouse button, movement while held drags, and lifting releases
the button. Touchscreens that report multiple contacts in parallel or hybrid
mode keep the pointer on the same finger for the duration of the drag. Lift all
fingers before starting a new drag if a second finger is still down. AmigaOS
receives one pointer for Workbench and mouse-only programs.

Applications can query `USB2Tag_Attr_HIDTouchFrames` with ID zero or a
touch interface ID. The stack returns one `USB2_HIDTouchFrame` per touch
collection. Each is the latest complete frame and overwrites the
previous frame. The call returns the required byte count and copies only
whole records. A zero sequence indicates that the device has yet to
report a complete frame. Contacts include identity, tip, confidence and
descriptor-relative coordinates. Scan Time and truncation flags indicate
when the device reported a scan time or the frame exceeded the 32-contact
snapshot limit.

Query `USB2Tag_Attr_HIDTouchHistory` for the last eight complete frames
per collection, oldest first within each collection. Poll by sequence and
detect gaps if frames arrive faster than the reader. Both attributes
include touchscreen and native touchpad collections.

Native Digitizer Touch Pad collections support relative pointer movement,
physical clicks, and two-finger horizontal and vertical scrolling. For a
compatible Precision Touchpad, the stack requests native mode once the
touchpad worker has started. The compatibility mouse remains usable when
mode negotiation fails.

Use `USB2Tag_Attr_HIDTouchCalibration` with the interface ID and a
`USB2_HIDTouchCalibration` structure to read or change the current pointer
calibration. Crop bounds range from 0 to 65535 on each axis. Rotation is
zero to three clockwise quarter turns. Calibration applies to pointer
events from the next completed frame and lasts until the interface
detaches. The raw snapshots retain their original coordinates.

Consumer Control reports can emit AmigaOS raw keys for stop, play/pause,
previous and next track, shuffle, and repeat. Those events can be used by
applications that handle the corresponding raw keys. Volume increment,
decrement and mute control USB2 AHI playback unit 0. Changes take effect
when that playback control is available and apply to the current session.

Generic USB HID gamepad and joystick collections expose up to six absolute
axes, 32 buttons, and an optional hat switch. Standalone D-pad directions also
map to the hat. Run `Tools/USB2Gamepads`
from the archive to see the advertised controls and latest input.
Controllers are visible before the first report, with a zero sequence
number until input arrives.

Native clients can use `USB2Tag_Attr_HIDGamepadCollections` to enumerate
every supported application collection. Each record combines the current
state and capabilities and carries a collection ordinal alongside the
interface ID. Array and variable buttons are supported. Axes can use
full-width 32-bit logical ranges.

Existing clients can use `USB2Tag_Attr_HIDGamepadCaps` to enumerate controllers
and read their declared axes, buttons, hat, and HID PID output or feature
report flags. Query `USB2Tag_Attr_HIDGamepads` for the controller state.
The older attributes retain the first gamepad collection on each
interface. All three attributes accept ID zero or an interface ID. They return the required byte count and copy whole records.
An interface ID identifies the controller until detachment. Refresh the
list after reconnecting.

These attributes provide discovery and polling for a future AmigaInput
driver. Building that driver needs the AmigaInput driver SDK.

## Raw HID reports

Query `USB2Tag_Attr_HIDReports` with ID zero or an interface ID to enumerate
report-mode interfaces managed by the built-in driver. Each record gives the
application collection ordinal, usage, report ID, type, and exact byte length.
The result is the required buffer size and only whole records are copied.

Use `USB2Tag_Attr_HIDReportTransfer` with the interface ID and a
`USB2_HIDReportTransfer` header followed by exactly those report bytes.
Set `Read` to 1 for Input, Output, or Feature reads supported by the device.
`USB2_HID_REPORT_PID_STATE` records return the latest interrupt sample
after one arrives. Interrupt recovery invalidates that sample until a
fresh report arrives. Other reads use control GET_REPORT. A write requires
`USB2_HID_REPORT_WRITABLE` and the report ID prefix when the descriptor
uses report IDs. The caller owns the buffer until the synchronous return.
Success returns the full buffer size. Zero indicates failure.

## Physical Interface Devices

USB2 loads HID report descriptors for class `0x05` interfaces that
advertise standard PID reports. The same report transport is available
on HID class `0x03` controllers with PID output or feature reports.

```text
USB2Gamepads PID
USB2Gamepads PID GET SELECTOR FILE
USB2Gamepads PID SET SELECTOR FILE
USB2Gamepads PID POOL SELECTOR
USB2Gamepads PID GAIN SELECTOR [VALUE]
USB2Gamepads PID INFO
USB2Gamepads PID STATE [INTERFACE]
USB2Gamepads PID DESCRIPTOR INTERFACE FILE
```

The first command prints each report as
`interface-id:type:report-id` followed by its length. Copy that selector
into the relevant command. The interface ID changes on reconnection. `GET` saves a feature report. `SET` sends an output or
feature report from a binary file. The file must match the advertised
length and include the report ID byte for numbered reports. Run the
list again after a controller connects or disconnects.

Native clients enumerate reports with `USB2Tag_Attr_PIDReports` and
transfer them with `USB2Tag_Attr_PIDTransfer` on the interface ID.
The transfer returns the full buffer size on success. A feature read
fills the transfer's data buffer in place. PID Output uses interrupt OUT
when available. EP0 SET_REPORT handles devices without interrupt OUT and
writes that stall before the report can have been accepted. A stall on a
trailing zero-length packet can follow an accepted report, so that
transfer returns an error after clearing the halt. Requests are
serialized with the HID worker. Input dispatch continues between
synchronous requests.

`PID INFO` lists report IDs, lengths, and the PID usage for each recognized
report role, including PID State Input. `PID DESCRIPTOR` saves the interface's
raw report descriptor. `PID STATE` displays the latest state per report ID,
including the fields present, sample sequence, and system uptime at
receipt. Omit the interface to show all matching interfaces. Interface
arguments take the 16 hexadecimal digits before the first colon.

Use `USB2Tag_Attr_PIDReportInfo` for `struct USB2_PIDReportInfo` records
and `USB2Tag_Attr_PIDStates` for `struct USB2_PIDState` records. Both take
ID zero or an interface ID, return the required byte count, and copy
whole records. A state record with `Valid` clear is waiting for a fresh
sample. State is the latest sample for a report ID, so several effect
transitions can share one record over time. `USB2Tag_Attr_HIDReportDescriptor`
takes an interface ID and returns the descriptor length. Supply a buffer
of at least that size to copy all bytes.

Use `PID POOL SELECTOR` on a listed PID Pool Feature report to read the
advertised RAM pool size, simultaneous effect count, and management
and sharing flags. Fields are shown when the descriptor defines them.
Native clients can query `USB2Tag_Attr_PIDPools` on the interface ID for
the field locations, keyed by report ID. The extended
`USB2Tag_Attr_PIDPoolInfo` returns `struct USB2_PIDPoolInfo` records.
These add ROM pool size, ROM effect count, pool alignment, and sizes of
the recognized parameter block types when the device defines them.

`PID GAIN SELECTOR` reads the device-wide force-feedback gain and its
logical range from the selected Device Gain Feature report. Append a
decimal value in that range to set the gain and read it back. A write
requires a report whose sole data field is the gain. The stack preserves
report padding and verifies the value before reporting success.
For controllers with an Output gain report, use `PID GAIN SELECTOR VALUE`
with its Output selector. A standalone Output gain write confirms that
the transport accepted the report.

Native clients call `USB2_Attr_Set` with `USB2Tag_Attr_PIDGain`, the
interface ID, and a `struct USB2_PIDGain`. Set `ReportID` from the chosen
report and zero the reserved bytes. Use `USB2_PID_GAIN_READ_FEATURE`,
`USB2_PID_GAIN_VERIFY_FEATURE`, or `USB2_PID_GAIN_WRITE_OUTPUT` in
`Write`. Success returns the structure size and fills the logical
range. A failed Feature write verification can leave the new value
active. Query the Feature report again to confirm its state.

For a device-managed pool, `USB2Tag_Attr_PIDAllocate` runs the Create New
Effect and Block Load Feature requests as one operation within the
selected HID interface. Set the report IDs and lengths using the
Create Effect and Block Load roles. Supply `struct USB2_PIDAllocate`
followed by the complete Create report bytes, including its report ID
when numbered, then space for the complete Block Load reply. Zero
`Reserved`. A full-size return means both transfers completed. Decode
the device's Block Load status before using the handle. On failure,
`Created` indicates that the Create transfer completed before the Load
failed, so software should account for a possible device allocation
before retrying.

Applications manage Set Effect, parameters, playback, stop, and Block
Free. Driver-managed pool allocation and movement, live custom-force
streaming, and native AmigaInput force-feedback integration remain
pending.

[USB-IF Physical Interface Devices specification](https://www.usb.org/sites/default/files/pid1_02.pdf)

## Keyboard regression test

Run `python3 Drivers/HID/Test/keyboard_qualifiers.py` from the repository root
with a host C compiler. The test checks Backspace and Left Amiga + Left Shift + E
with Num Lock off and on, including a keyboard that sends modifiers and keys
in separate numbered reports. It checks the raw events that USB2 submits to
`input.device`. On the Amiga, verify Backspace in the affected MUI field and
the configured shortcut in AmiDock with Num Lock in both states.

## Build and install

This driver is enabled in the default `usb2.kmod` build by
`DRV_HID=1`. Build with `make` from the repository root and follow the
[stack installation steps](../README.md#install).
