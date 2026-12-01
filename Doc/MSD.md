# USB Mass Storage

The MSD driver exposes devices through `usb2disk.device`. Its standard
transport is USB Bulk-Only Transport (BOT), which accepts SCSI transparent,
ATAPI CD/DVD, UFI floppy, and SFF-8070i interfaces. BOT probes LUNs 0–15
up to the maximum reported by the device and uses LUN 0 if the query fails.

- Block reads and writes support 32-bit and 64-bit byte offsets. The driver
  requires sector-aligned offsets and lengths and uses SCSI READ/WRITE(10)
  or READ/WRITE(16) as needed. The 16-byte commands require the SCSI
  transparent subclass.
- `TD_SEEK`, `TD_FORMAT`, and their 64-bit counterparts are implemented.
  `TD_FORMAT` writes the supplied sector data without issuing SCSI FORMAT UNIT.
- Removable media is checked every two seconds. The driver tracks media
  presence and disk changes and signals registered `TD_ADDCHANGEINT` handlers.
- On supported removable drives, `TD_EJECT` loads media when `io_Length` is
  0 and ejects it when `io_Length` is 1. `TD_MOTOR` sends START STOP UNIT for
  UFI and SFF floppy devices.
- CD-ROM media is reported as write-protected. `CMD_UPDATE` synchronizes the
  cache on supported writable devices.

## Limitations

- USB floppy drives using CBI transport are not supported.
- Exec queue and device-control commands `CMD_START`, `CMD_STOP`, `CMD_FLUSH`,
  and `CMD_RESET` are unsupported. Use `TD_MOTOR` for a supported floppy
  motor and `CMD_UPDATE` to commit buffered writes.
- `TD_REMOVE`, `TD_GETNUMTRACKS`, `TD_RAWREAD`, `TD_RAWWRITE`, and the ETD
  commands are unsupported. `TD_GETGEOMETRY` returns the device's sector size
  and a synthetic track layout, with the sector count capped at `0xffffffff`.
  `NSCMD_TD_GETGEOMETRY64` returns the full count.
- The recent CD/DVD, floppy, media-change, and 64-bit paths build successfully
  but have not been verified with physical drives in this workspace.

## Build and install

The default `usb2.kmod` includes the BOT driver and registers
`usb2disk.device`. Automatic volume discovery uses AmigaOS's
`mounter.library`. If the library is unavailable, applications can still
open and use the raw disk unit.

Build the distribution with `make -f makefile_archive`
and follow the [stack installation steps](../README.md#install). Use
`make -f makefile_archive DRV_MSD=0` to build an archive without mass storage.

## Validation

AmigaOS 4.1 Final Edition on an emulated Sam460 booted with the
storage-enabled module. A USB disk on emulated EHCI opened as
`usb2disk.device` unit 0 with the mounter unavailable. A 512-byte read,
write, and readback passed both with the disk connected at boot and
with it plugged in after boot.

## Experimental USB Attached SCSI

To build with a single-command USB Attached SCSI transport for high-speed
devices, use `make -f makefile_archive MSD_UAS=1`. USB2 selects a
SCSI transparent UAS alternate setting with all four required bulk pipes,
then issues SCSI REPORT LUNS before publishing units through
`usb2disk.device`. Sparse peripheral-addressed LUNs on bus zero are
supported. A device that returns an unsupported-command sense code
uses LUN 0. UAS takes precedence over BOT on eligible high-speed
interfaces. If a transport error leaves the command state uncertain,
reconnect the device before retrying.

SuperSpeed UAS requires bulk streams. Use a device with a BOT alternate
setting for SuperSpeed storage on this stack. On emulated AmigaOS 4.1,
QEMU's `usb-uas` on EHCI exposed sparse LUNs 0 and 3. Both passed
independent 512-byte read, write, and readback checks. Both open UAS
units rejected reads after detach, and the separate `usb-bot` unit
remained readable. Physical UAS validation is pending.
