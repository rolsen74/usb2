# USB2UWB

The UWB Radio Controller driver binds to interfaces with USB class
`E0 01 02`. It reads the controller's MAC address and the length of its
locally stored information elements. The driver submits radio-control
commands over endpoint zero and receives confirmations on the interface's
interrupt IN endpoint.

Install `cls_UWB.Class` and `cls_UWB.Driver` from the archive's `Libs/USB2`
directory into `LIBS:USB2/`, then reboot so the stack loads the class rule.
Connect the adapter and run `USB2UWB` from the archive's `Tools/` directory
to list bound controllers and their probe results. If one query fails, the
tool reports that field as unavailable. USB2Analyzer identifies the interface
as **UWB Radio Control Interface**.

This driver provides controller identification and diagnostics. Wireless USB
host connections, UWB networking, and ranging require additional protocol
support.

The match code comes from the [USB-IF class codes](https://usb.org/defined-class-codes).
The commands follow Wireless USB 1.0 section 8.6 and the shared event formats
in the [Wireless Host Controller Interface specification](https://www.intel.co.jp/content/dam/www/public/us/en/documents/technical-specifications/wireless-host-controller-ubs-interface-specification.pdf).
