# USB2DFU

Put the device in its firmware-upgrade mode using its documented procedure.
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

This implementation uses standard DFU-mode requests. Runtime detach,
USB reset, and vendor-specific flashing protocols such as DfuSe are
outside the tool. Physical validation is pending.
[USB DFU 1.1 specification](https://www.usb.org/sites/default/files/DFU_1.1.pdf)
