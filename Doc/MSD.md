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

## SCSI unit identification

Run `USB2Legacy scsi-serial UNIT` to read the optional SCSI Unit Serial
Number from a bound `usb2disk.device` unit. Use the Amiga device unit from
the mount configuration or from the MSD debug log for automatically
mounted disks. The tool asks that unit's LUN for its supported VPD pages
and reads page 0x80 when advertised. It accepts replies up to 1,024 bytes.
The reported SCSI serial
belongs to that logical unit. It can differ from the enclosure's USB
serial number. The command reports an unavailable page separately from
a malformed reply or an I/O failure.

Run `USB2Legacy scsi-designators UNIT` to list logical-unit identifiers
from Device Identification VPD page 0x83. The command labels each
identifier by designator type and code set. It prints binary data in
hexadecimal and escapes non-printing text bytes. It uses the same
supported-page query and 1,024-byte reply limit as `scsi-serial`.
The result includes only logical-unit identifiers. An empty result
returns a warning, and a truncated descriptor fails the query.

Run `USB2Legacy scsi-block-limits UNIT` to read Block Limits VPD page
0xB0 from a direct-access LUN that advertises it. The diagnostic reports
maximum and optimal transfer lengths and optimal transfer granularity
in logical blocks. A maximum of zero means the LUN reports no limit.
A zero optimal length or granularity means the LUN supplies no value.
This query does not change the driver's request sizing.
[T10 Block Limits VPD](https://www.t10.org/ftp/t10/document.03/03-028r2.pdf#page=3) · [Block Limits zero values](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068h.pdf#page=354)

Run `USB2Legacy scsi-block-characteristics UNIT` to read VPD page 0xB1
from a direct-access USB mass storage LUN that advertises it. The command
displays the nominal rotation rate or non-rotating status and nominal
form factor. Unreported and reserved values are shown separately.
[Seagate SCSI Commands Reference §4.4.3](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068h.pdf#page=351)

Run `USB2Legacy scsi-provisioning UNIT` to read VPD page 0xB2 from an
advertising direct-access LUN. It reports the provisioning type and
whether the LUN supports UNMAP or using WRITE SAME (10) or (16) to unmap
blocks. This is a read-only query.
[Seagate SCSI Commands Reference §4.4.11](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068h.pdf#page=369)

Run `USB2Legacy scsi-caching UNIT` to report the current write-cache
enable (WCE) and read-cache disable (RCD) settings of a direct-access USB
mass-storage LUN. The read-only query tries MODE SENSE (10) and falls
back to MODE SENSE (6) when the first request is unsupported.
[Seagate SCSI Command Reference §5.3.9](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068j.pdf#page=391)

## UFI floppy geometry

For UFI drives on CB, CBI, and Bulk-Only Transport, `TD_GETGEOMETRY`
reports heads, sectors per track, and cylinders from the drive when the
Flexible Disk Page agrees with READ CAPACITY. If the page is unavailable
or inconsistent, the driver continues to report its synthetic geometry.
A disk change or disconnect during the query returns `TDERR_DiskChanged`.

[USB-IF UFI Flexible Disk Page](https://www.usb.org/sites/default/files/usbmass-ufi10.pdf#page=26)

## UFI Control/Bulk/Interrupt

USB2 binds full-speed single-LUN UFI floppy devices with protocol 0 and
bulk IN, bulk OUT, and interrupt IN endpoints. `usb2disk.device` exposes
the unit through the same media and block interfaces used by BOT. The
driver issues 12-byte UFI command blocks over ADSC, moves data over bulk,
and reads ASC and ASCQ from the command-completion interrupt.

The supported commands cover inquiry, sense, capacity, media state,
mode sense, and ordinary block reads and writes. ADSC and bulk stalls
have separate recovery paths. After an uncertain transfer the driver
requires completion of the CBI command block reset and clears endpoint
halts before the next command. It reports the failed transfer without
replaying it. Physical CBI drive validation is pending.
[USB-IF CBI specification](https://www.usb.org/sites/default/files/usb_msc_cbi_1.1.pdf) ·
[USB-IF UFI specification](https://www.usb.org/sites/default/files/usbmass-ufi10.pdf)

## UFI Control/Bulk

USB2 also binds full-speed single-LUN UFI floppy devices using protocol
1 with bulk IN and OUT endpoints. The driver sends ADSC command blocks
and uses REQUEST SENSE to check command completion. INQUIRY uses its
own command and data result. The driver keeps the last sense result
available to callers after reading it for completion.

Loss of command or data synchronization triggers a Command Block Reset,
bulk endpoint halt and toggle clears, and a bounded sense check. Failed
or uncertain writes are reported to the caller without being replayed.
Physical Control/Bulk drive validation is pending.
[USB-IF CBI transport](https://www.usb.org/sites/default/files/usb_msc_cbi_1.1.pdf) ·
[USB-IF UFI REQUEST SENSE](https://www.usb.org/sites/default/files/usbmass-ufi10.pdf#page=37)

## Limitations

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

The default `usb2.kmod` includes BOT, UFI CB and UFI CBI and registers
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

The single-command USB Attached SCSI transport for high-speed devices is
enabled by default. To disable it, use `make -f makefile_archive MSD_UAS=0`.
USB2 selects a SCSI transparent UAS alternate setting with all four
required bulk pipes, then issues SCSI REPORT LUNS before publishing units through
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
