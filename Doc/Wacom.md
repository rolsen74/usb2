# QEMU Wacom PenPartner

`misc_Wacom.Driver` supports QEMU's `usb-wacom-tablet` device on AmigaOS 4.
It checks USB ID `056a:0000` and the QEMU manufacturer string before
switching the device into absolute tablet mode.

Host pointer movement positions the pen. Left click represents tip contact
with a fixed pressure, right click is the barrel switch, and the middle
button represents the eraser switch. QEMU supplies neither continuous
pressure nor proximity.

## Install and run

Copy `misc_Wacom.Class` and `misc_Wacom.Driver` from the archive's
`usb2/Libs/USB2/` directory to `LIBS:USB2/`. Reboot to load the rule.
Attach the tablet to a full-speed-capable controller such as OHCI.

```sh
-device pci-ohci,id=tabletusb \
-device usb-wacom-tablet,bus=tabletusb.0,id=pen
```

To hotplug it, start with the controller and run this in the QEMU monitor
after Workbench starts.

```text
device_add usb-wacom-tablet,bus=tabletusb.0,id=pen
```

Build the driver with `make -C Drivers/HID_Wacom`. Run
`python3 Drivers/HID_Wacom/Test/wacom_tablet.py` to check the coordinate
limits, pressure and switch mapping, and handling of truncated reports.

On an emulated Sam460 running AmigaOS 4.1, the external driver moved the
Workbench pointer and opened RAM Disk with a double-click both when the
tablet was attached at boot and when it was hotplugged.
