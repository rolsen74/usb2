# USB2DFU

List the runtime interfaces and select the device to switch into DFU
update mode.

```text
USB2DFU RUNTIME
USB2DFU DETACH DEVICE 0
```

For a self-detaching device, USB2DFU sends `DFU_DETACH` and the device
reconnects on its own. Run `USB2DFU` after it reconnects to find its
update-mode index.

On USB 1.x or 2.0 links, the updated stack can also switch devices that
require a host reset and advertise a nonzero detach timeout. The hub waits
briefly for the selected device's pending I/O, sends `DFU_DETACH`, and
submits a reset for its port before the advertised deadline. USB2DFU
reports the new update-mode index for `ALT 0` after the same port
re-enumerates in DFU mode. Retry once pending I/O or controller activity
finishes if the tool reports that either is busy. A failed reset can
trigger normal USB recovery. Device-side reset timing remains untested.

Run `USB2DFU` from the archive's `Tools/` directory to list DFU-mode
interfaces that offer the requested alternate setting. `ALT` selects the
firmware target within the interface and defaults to 0. For `UPLOAD` or
`DOWNLOAD`, `DEVICE` selects a zero-based index from the list for that
alternate setting and defaults to 0.

```text
USB2DFU
USB2DFU ALT 1
USB2DFU UPLOAD RAM:firmware.bin DEVICE 0 ALT 0
USB2DFU DOWNLOAD Work:firmware.dfu DEVICE 0 ALT 0
```

`UPLOAD` reads firmware from the device into a new or empty file if the
target advertises upload support. The output is raw firmware data. A failed
or interrupted upload can leave a partial file.

`DOWNLOAD` accepts images up to 64 MiB with a 16-byte DFU suffix and valid
CRC. A vendor ID of `FFFF` matches any device. Otherwise the suffix must
match the selected DFU-mode vendor ID and, unless the suffix product ID
is `FFFF`, the product ID. USB2DFU sends the payload in blocks up to the
target's advertised transfer size, sends a zero-length block, and polls
the device for the result. If the device reports that it is waiting for
a reset, follow its documented reset procedure. Check the installed
firmware after the device restarts.

The tool uses standard DFU requests. Vendor-specific flashing protocols
such as DfuSe are outside its scope. Physical validation is pending.
[USB DFU 1.1 specification](https://www.usb.org/sites/default/files/DFU_1.1.pdf)
