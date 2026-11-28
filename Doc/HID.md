# USB HID

The HID driver handles USB keyboards and mice in boot and report modes.
Report mode drops incomplete packets before decoding them, so missing fields
do not generate false key or button releases.

Experimental USB HID pen tablet support handles absolute X/Y, optional pressure
and proximity, and tip and barrel buttons in the first input report of a pen
collection. Tilt and vendor-specific tablet protocols are unsupported.

Default and diagnostic AmigaOS cross builds passed. Host tests checked keyboard
report decoding, mouse movement and buttons, and tablet reports. Tablet testing
on AmigaOS hardware is pending.

## Keyboard regression test

Run `python3 Drivers/HID/Test/keyboard_qualifiers.py` from the repository root
with a host C compiler. The test checks Backspace and Left Amiga + Left Shift + E
with Num Lock off and on, including a keyboard that sends modifiers and keys
in separate numbered reports. It checks the raw events that USB2 submits to
`input.device`. On the Amiga, verify Backspace in the affected MUI field and
the configured shortcut in AmiDock with Num Lock in both states.

## Build and install

This driver is enabled in the default `usb2.device` build by
`DRV_HID=1`. Build with `make` from the repository root and follow the
[stack installation steps](../README.md#install).
