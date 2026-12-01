# USB HID

The HID driver handles USB keyboards and mice in boot and report modes.
Report mode drops incomplete packets before decoding them, so missing fields
do not generate false key or button releases.

Experimental USB HID pen tablet support handles absolute X/Y, optional pressure
and proximity, and tip and barrel buttons in the first input report of a pen
collection. See [QEMU Wacom PenPartner](Wacom.md) for the external tablet
driver.

Default and diagnostic AmigaOS cross builds passed. Host tests checked keyboard
report decoding, mouse movement and buttons, and tablet reports. Tablet testing
on AmigaOS hardware is pending.

USB HID touchscreen collections map one finger to the AmigaOS pointer. Touch
presses the left mouse button, movement while held drags, and lifting releases
the button. Touchscreens that report multiple contacts in parallel or hybrid
mode keep the pointer on the same finger for the duration of the drag. Lift all
fingers before starting a new drag if a second finger is still down. AmigaOS
receives one pointer, so applications receive mouse input from this path.

Consumer Control reports can emit AmigaOS raw keys for stop, play/pause,
previous and next track, shuffle, and repeat. Those events can be used by
applications that handle the corresponding raw keys.

Generic USB HID gamepad and joystick collections expose up to six absolute
axes, 32 buttons, and an optional hat switch. Run `Tools/USB2Gamepads`
from the archive to see the advertised controls and latest input.
Controllers are visible before the first report, with a zero sequence
number until input arrives.

Native clients can use `USB2Tag_Attr_HIDGamepadCaps` to enumerate controllers
and read their declared axes, buttons, hat, and HID PID output or feature
report flags. Query `USB2Tag_Attr_HIDGamepads` for the controller state.
Both attributes accept ID zero for all controllers or an interface ID for
one controller. They return the required byte count and copy whole records.
An interface ID identifies the controller until detachment. Refresh the
list after reconnecting.

These attributes provide discovery and polling for a future AmigaInput
driver. Building that driver needs the AmigaInput driver SDK.

## Physical Interface Devices

USB2 loads HID report descriptors for class `0x05` interfaces that
advertise standard PID reports. The same report transport is available
on HID class `0x03` controllers with PID output or feature reports.

```text
USB2Gamepads PID
USB2Gamepads PID GET INDEX FILE
USB2Gamepads PID SET INDEX FILE
USB2Gamepads PID POOL INDEX
USB2Gamepads PID GAIN INDEX [VALUE]
```

The first command lists report indices, interface IDs, report types,
and lengths. `GET` saves a feature report. `SET` sends an output or
feature report from a binary file. The file must match the advertised
length and include the report ID byte for numbered reports. Run the
list again after a controller connects or disconnects.

Native clients enumerate reports with `USB2Tag_Attr_PIDReports` and
transfer them with `USB2Tag_Attr_PIDTransfer` on the interface ID.
The transfer returns the full buffer size on success. A feature read
fills the transfer's data buffer in place. The stack serializes the
control requests with the HID worker while input stays available.

Use `PID POOL INDEX` on a listed PID Pool Feature report to read the
advertised RAM pool size, simultaneous effect count, and management
and sharing flags. Fields are shown when the descriptor defines them.
Native clients can query `USB2Tag_Attr_PIDPools` on the interface ID for
the field locations, keyed by report ID.

`PID GAIN INDEX` reads the device-wide force-feedback gain and its
logical range from the selected Device Gain Feature report. Append a
decimal value in that range to set the gain and read it back. A write
requires a report whose sole data field is the gain. The stack preserves
report padding and verifies the value before reporting success.
Native clients call `USB2_Attr_Set` with `USB2Tag_Attr_PIDGain`, the
interface ID, and a `struct USB2_PIDGain`. Set `ReportID` from the
chosen Feature report and zero the reserved bytes. Set `Write` to 0
to read, or to 1 with the requested `Value`. Success returns the
structure size and fills `Value`, `Minimum`, and `Maximum`. A failed
write verification can leave the new value active. Query the gain again
to confirm its state.

The calling application manages effect allocation, timing, and cleanup.
AmigaInput force-feedback integration and hardware validation are pending.

[USB-IF Physical Interface Devices specification](https://www.usb.org/sites/default/files/documents/pid1_01.pdf)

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
