# USB2Analyzer

`USB2Analyzer` is a graphical view of devices connected to `usb2.device` on
AmigaOS 4. It shows host controllers, hubs, devices, and interfaces in a tree.
Select a device or interface to inspect its descriptors in the Field, Size,
Value, and Description columns. Expand or collapse descriptor groups in
the properties pane.
For USB-C Billboard devices (`11 00 00`), expand **Binary Object Store**
in the device properties. It shows the preferred mode, the status of each
Alternate or USB4 mode, available help strings, and power or USB Power
Delivery failure details reported by the device.
The tree updates when the USB stack reports connection changes.
The Device Tree, Classes, Memory, and Active IORequests views each load a
snapshot when the analyzer opens.
Use the **Device Tree**, **Classes**, and **Memory** tabs above the top-left list
to switch views. **Classes** reads the USB stack's loaded driver rules and
sorts groups by class, subclass, and protocol. The **Classes** column shows
these three values in hex, and **Description** shows the class name. Groups
start collapsed after **Refresh** and keep their state when you switch tabs.
Expand one to see each rule's priority and VID:PID in the
first column and its title in the second. Rules sort by highest priority
first within each group, with ties in the stack's original order. `--`
means any class, subclass, or protocol. Rules that match any device show
`----:----`. Click **Refresh** to load the current rules.

The **Memory** tab shows each stack memory pool, including the 4 KiB, 8 KiB,
and 20 KiB buffer pools. **Allocated** counts all objects or buffer slots
held by the pool. **In use** counts those currently checked out. **Used bytes**
measures the live data, and **Total bytes** includes cached objects, DMA
backing pages, and page rounding. The tracked total sums the displayed pools
and registered DMA I/O buffers. Click **Refresh** to take a new snapshot.
Click any column header to sort the snapshot and click it again to reverse
the order. **Tracked total** stays at the top.

Use **Up** and **Down** to select visible rows on the active top-left tab.
In the tree tabs, **Left** collapses the selected branch and **Right** expands it.

For USB Bulk Display interfaces, the analyzer shows the protocol version,
stream sink count, each primary sink-to-endpoint mapping, and the shared
secondary and notification channels. It checks endpoint types and
directions against the selected alternate setting and flags incomplete
or conflicting maps.

## Build and run

Build from the repository root with the AmigaOS 4 cross-compiler:

```sh
make -C Programs/USB2Analyzer
```

Boot AmigaOS 4 with the USB2 stack installed, then run
`Programs/USB2Analyzer/bin/USB2Analyzer`. The distribution archive places it
at `usb2/Tools/USB2Analyzer`; it can be run from the extracted `Tools/`
directory. Run it without arguments to open the GUI. The Project menu uses
the AmigaOS 4 menu class, which requires Intuition 54.6 or later. Use
Right Amiga + `?` for **About** and Right Amiga + `Q` for **Quit**.
Choose **Edit > Preferences...** to select a Workbench window, a Workbench
clone, or a custom screen. Use **Screen mode** to select a custom mode.
**Use** applies the settings for the current boot, **Save** keeps them
across reboots, and **Cancel** discards the changes.

## Save the USB tree

Choose **Project > Save tree** and save the suggested `USB2Tree.txt`
file. From an AmigaShell, use:

```text
USB2Analyzer SAVETREE RAM:USB2Tree.txt
```

The Shell command saves the report without opening a window. Both exports
include host controllers, hubs, ports, and devices. The ASCII report shows
the same descriptor groups and fields as the properties pane. It includes
the device and hub descriptors, the raw manufacturer, product, and serial
string descriptors, and the full cached configuration stream (index 0).
That stream includes all interface alternate settings, endpoint descriptors,
and class-specific or vendor-specific records supplied with the configuration.
Fully decoded device, interface, and endpoint descriptors appear as fields.
Extra bytes and undecoded records retain their raw data.
The export reads the descriptors exposed by `usb2.device`.

## Inspect I/O requests

**Active IORequests** shows requests in progress across the stack. Click
**Refresh** for a new snapshot, or press **Auto Refresh** to update twice a
second. **Auto Refresh** starts off and stays pressed while enabled. Click a
column header to sort the snapshot or a request row to inspect its device,
endpoint, requested bytes, and captured state. This view requires
`usb2.device` 1.124 or later.

**Device Capture** logs completed requests for the checked controllers,
devices, or interfaces in the tree. Check the items you want, then choose
**Start**. **Stop** ends capture, and **Clear** empties the log. The log keeps
the latest 256 visible entries, including requested and transferred byte
counts and the completion status. Capture records stack request metadata.
It requires `usb2.device` 1.123 or later and a successful notification
subscription.
