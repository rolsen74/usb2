# USB Mass Storage

The MSD driver exposes devices through `usb2disk.device`. Its standard
transport is USB Bulk-Only Transport (BOT), which accepts SCSI transparent,
Reduced Block Commands (RBC), ATAPI CD/DVD, UFI floppy, and SFF-8070i
interfaces. BOT probes LUNs 0–15
up to the maximum reported by the device and uses LUN 0 if the query fails.

- Block reads and writes support 32-bit and 64-bit byte offsets. The driver
  requires sector-aligned offsets and lengths and uses SCSI READ/WRITE(10)
  or READ/WRITE(16) as needed. The 16-byte commands require the SCSI
  transparent subclass.
- `TD_SEEK`, `TD_FORMAT`, and their 64-bit counterparts are implemented.
  `TD_FORMAT` writes the supplied sector data without issuing SCSI FORMAT UNIT.
- The driver polls removable media every two seconds between request batches.
  A reported medium change or capacity change invalidates cached geometry and
  cancels queued writes, formats, and raw SCSI mutations for that unit.
  `TD_ADDCHANGEINT` signals registered handlers.
- `TD_EJECT` loads media with `io_Length` 0 and ejects it with `io_Length` 1
  on supported removable drives. Eject checks the medium and completes any
  required cache sync before sending START STOP UNIT. A failed sync aborts
  eject. UFI drives use `TD_MOTOR` for motor control.
- `CMD_UPDATE` synchronizes the cache on writable devices that support it.
  When the SCSI caching mode page reports write caching disabled, the driver
  can complete the update without a sync command. CD-ROM media is write-protected.
- `ETD_READ`, `ETD_WRITE`, `ETD_UPDATE`, `ETD_CLEAR`, `ETD_MOTOR`,
  `ETD_SEEK`, `ETD_FORMAT`, and the four NSD extended 64-bit variants use
  `IOExtTD`. Pass the maximum acceptable disk-change count in `iotd_Count`
  and leave `iotd_SecLabel` null. [AmigaOS trackdisk documentation](https://wiki.amigaos.net/wiki/Trackdisk_Device)
- `CMD_STOP` holds pending requests for the selected unit after active
  I/O finishes. `CMD_START` resumes the queue. `CMD_FLUSH` aborts queued
  requests. Exec `AbortIO()` handles active USB transfers and held change
  interrupts as well as queued requests.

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
The driver also reads this page during media discovery and uses a reported
maximum to cap each ordinary block transfer.
[T10 Block Limits VPD](https://www.t10.org/ftp/t10/document.03/03-028r2.pdf#page=3) · [Block Limits zero values](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068h.pdf#page=354)

Run `USB2Legacy scsi-block-characteristics UNIT` to read VPD page 0xB1
from a direct-access USB mass storage LUN that advertises it. The command
displays the nominal rotation rate or non-rotating status and nominal
form factor. Unreported and reserved values are shown separately.
[Seagate SCSI Commands Reference §4.4.3](https://www.seagate.com/files/staticfiles/support/docs/manual/Interface%20manuals/100293068h.pdf#page=351)

Run `USB2Legacy scsi-provisioning UNIT` to read VPD page 0xB2 from an
advertising direct-access LUN. It reports the provisioning type and
whether the LUN supports UNMAP or using WRITE SAME (10) or (16) to unmap
blocks. Applications can explicitly request UNMAP through `HD_SCSICMD`
when the LUN advertises it. The driver checks the descriptor list, media
generation, write protection, current capacity, reported limits, and
reported alignment. Filesystem discard integration is unavailable.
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

## UFI physical format

Applications can send a single-track UFI FORMAT UNIT through `HD_SCSICMD`
on BOT, CB, or CBI. The driver checks the requested track, side, and format
parameters against the mounted medium's READ FORMAT CAPACITIES response.
Supported geometries are 720 KiB, 1,232 blocks of 1,024 bytes, and 1,440 KiB.
The command uses a 120-second completion timeout and checks capacity after
success. A geometry change advances the media generation and fences queued
mutations. [USB-IF UFI specification](https://www.usb.org/sites/default/files/usbmass-ufi10.pdf#page=16)

## UFI Control/Bulk/Interrupt

USB2 binds full-speed single-LUN UFI floppy devices with protocol 0 and
bulk IN, bulk OUT, and interrupt IN endpoints. `usb2disk.device` exposes
the unit through the same media and block interfaces used by BOT. The
driver issues 12-byte UFI command blocks over ADSC, moves data over bulk,
and reads ASC and ASCQ from the command-completion interrupt.

Supported commands cover inquiry, sense, capacity, media state, mode
sense and select, block reads and writes, verify without comparison
data, and single-track physical format. ADSC and bulk stalls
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

- `CMD_RESET`, `TD_REMOVE`, `TD_GETNUMTRACKS`, raw tracks, and sector
  labels are unsupported. `TD_GETGEOMETRY` caps the sector count at
  `0xffffffff`. `NSCMD_TD_GETGEOMETRY64` returns the full count.
- QIC tape, lockable storage, and IEEE 1667 need separate command-set support.
- Physical RBC, UFI format, active cancellation, discard, and cache-flush
  behavior still need runtime validation.

## Build and install

The default `usb2.kmod` includes BOT, UFI CB and UFI CBI and registers
`usb2disk.device`. Automatic volume discovery uses AmigaOS's
`mounter.library`. If the library is unavailable, applications can still
open and use the raw disk unit.

Build the distribution with `make -f makefile_stack`
and follow the [stack installation steps](../README.md#install). Use
`make -f makefile_stack DRV_MSD=0` to build an archive without mass storage.

## Validation

AmigaOS 4.1 Final Edition on an emulated Sam460 booted with the
storage-enabled module. A USB disk on emulated EHCI opened as
`usb2disk.device` unit 0 with the mounter unavailable. A 512-byte read,
write, and readback passed both with the disk connected at boot and
with it plugged in after boot.

## Experimental USB Attached SCSI

The single-command USB Attached SCSI transport for high-speed devices is
enabled by default in development builds. To enable it in the stack
archive, use `make -f makefile_stack MSD_UAS=1`.
USB2 selects a SCSI transparent UAS alternate setting with all four
required bulk pipes, then issues SCSI REPORT LUNS before publishing units through
`usb2disk.device`. Sparse peripheral-addressed LUNs on bus zero are
supported. A device that returns an unsupported-command sense code
uses LUN 0. LUNs are staged until discovery completes. When UAS discovery
fails and the stack can safely select a valid BOT alternate, USB2 tries BOT.
An uncertain runtime UAS failure schedules port recovery and re-enumeration.
The old units detach and the driver reports the failed command.

UAS serializes commands and has a fixed LUN inventory for each attachment.
It supports single-level bus-zero peripheral addresses. SuperSpeed UAS
requires bulk streams. Use a device with a BOT alternate
setting for SuperSpeed storage on this stack. On emulated AmigaOS 4.1,
QEMU's `usb-uas` on EHCI exposed sparse LUNs 0 and 3. Both passed
independent 512-byte read, write, and readback checks. Both open UAS
units rejected reads after detach, and the separate `usb-bot` unit
remained readable. Physical UAS validation is pending.
