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
axes, 32 buttons, and an optional hat switch. Move a control and run
`Tools/USB2Gamepads` from the archive to view the latest report. Native USB2
applications can read the same state with `USB2Tag_Attr_HIDGamepads` and ID
zero. The attribute returns the required byte count and copies whole
`USB2_GamepadState` records into the supplied buffer. The gamepad path
provides one state per USB interface. AmigaInput registration and force
feedback require separate support.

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
