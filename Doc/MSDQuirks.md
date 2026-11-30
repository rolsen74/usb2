# Mass-storage device quirks

USB2 applies built-in workarounds for selected mass-storage hardware. Each
entry matches a USB vendor ID, product ID, and inclusive `bcdDevice` range.
The firmware version comes from the USB device descriptor. Rules from both
sources can apply to the same device.

Open **USB2Prefs → Storage → Overrides** to see the matching USB IDs,
firmware ranges, and workarounds. Each field can follow the built-in rules
or be forced off or on for that USB ID across all firmware versions.
**Use** or **Save** applies these edits for the current boot only. Reconnect
the device to reapply the quirks.

| Upstream flag | USB2 behavior |
|---|---|
| Linux `US_FL_IGNORE_UAS` | Use the device's Bulk-Only Transport alternate setting, if offered. |
| Linux `US_FL_SINGLE_LUN`, FreeBSD `UQ_MSC_NO_GETMAXLUN` | Skip the Bulk-Only Get Max LUN request and probe LUN 0. |
| Linux `US_FL_FIX_CAPACITY` | Treat the reported last LBA as a block count when determining the geometry of a Bulk-Only direct-access disk. |
| Linux `US_FL_IGNORE_RESIDUE`, FreeBSD `UQ_MSC_IGNORE_RESIDUE` | Use the observed USB byte count for successful Bulk-Only reads and commands without data. USB2 still checks the command status, signature, and tag, and uses the reported residue on writes. |

In a UAS-enabled build, a device marked `US_FL_IGNORE_UAS` needs Bulk-Only
Transport to bind with its built-in rule. To try the normal transport selection
for that device, select **Automatic** for **Storage transport** in its specific
model or device rule in USB2 Prefs and reconnect it. **Use default** keeps the
built-in rule in effect. Mount settings apply independently of these quirks.

The table uses matching entries from the Linux and FreeBSD static tables.
Legacy transports, vendor-specific initializers, host-controller checks, and
other flags are outside this conversion.

- [Linux USB mass-storage quirks](https://github.com/torvalds/linux/blob/master/drivers/usb/storage/unusual_devs.h)
- [Linux UAS quirks](https://github.com/torvalds/linux/blob/master/drivers/usb/storage/unusual_uas.h)
- [FreeBSD USB quirks](https://cgit.freebsd.org/src/tree/sys/dev/usb/quirk/usb_quirk.c)
- [FreeBSD USB vendor and product IDs](https://cgit.freebsd.org/src/tree/sys/dev/usb/usbdevs)

## Attribution

Linux table data is adapted under GPL-2.0-or-later. Copyright (c) 2000 Adam J.
Richter, Copyright (c) 2000–2002 Matthew Dharm, and Copyright (c) 2013 Hans de
Goede.

The FreeBSD table data carries the [BSD-2-Clause notice](../Drivers/MSD/MSD_Quirks_FreeBSD.LICENSE).
