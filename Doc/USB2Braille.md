# Baum braille displays in USB2

QEMU's `usb-braille` presents a Baum SuperVario as an FTDI serial device with USB ID `0403:fe72`. Install `ser_FTDI.Class` and `ser_FTDI.Driver` under `LIBS:USB2` and restart the guest. USB2 exposes the display through `usb2serial.device`. Use USB2 Prefs to identify the unit when multiple serial devices are connected.

A QEMU build with BrlAPI support can connect the emulated device to a host display managed by BRLTTY. Add the following options to a QEMU machine with an existing USB bus.

```text
-chardev braille,id=brl -device usb-braille,chardev=brl
```

Use `Tools/USB2Braille` to write cell dot masks or inspect incoming Baum protocol bytes from the Shell.

```text
USB2Braille UNIT 0 CELLS 01030000
USB2Braille UNIT 0 LISTEN
```

Supply one hexadecimal byte per display cell, with no spaces. The example is for a four-cell display. Use the host display width, up to 84 cells, and append `00` for blank cells. Bit 0 represents dot 1, through bit 7 for dot 8. `LISTEN` prints one raw byte per line until Ctrl-C. You can combine `CELLS` and `LISTEN` in one command. The tool uses Baum framing over 19200 baud, 8 data bits, no parity, and one stop bit.

The Shell tool exposes display output and raw input for applications that handle their own braille translation and key mapping. Workbench screen reading requires a separate application.

[QEMU USB devices](https://www.qemu.org/docs/master/system/devices/usb.html) · [QEMU Baum protocol implementation](https://github.com/qemu/qemu/blob/master/chardev/baum.c)
