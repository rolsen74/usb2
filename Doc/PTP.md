# USB PTP and MTP

cls_PTP.Driver uses one `PTP:` volume for compatible PTP cameras, MTP phones,
and media players. Browse and download files from each device's directory.
Uploads require an advertised upload operation and a target store that
reports read/write access through `GetStorageInfo`.

`cls_PTP.Class` matches the USB Still Image Capture interface (`06/01/01`).
The driver reads the DeviceInfo vendor extension ID to identify MTP on that
interface. `cls_MTP.Class` also recognizes Android-style vendor interfaces
(`FF/FF/00`) with bulk input, bulk output, and interrupt input. The
driver looks for the interface name `MTP` in the device's advertised
languages or an interface-specific `MTP` Microsoft OS 1.0 Compatible ID.
The filesystem requires DOS 53.95 or later on AmigaOS 4.

## Build and install

```sh
make -C Drivers/PTP
```

Copy `cls_PTP.Driver`, `cls_PTP.Class`, and `cls_MTP.Class` from the archive's
`usb2/Libs/USB2/` directory to `LIBS:USB2/` and reboot. Connect a camera
in PTP mode or unlock an MTP-capable phone and select **File transfer** in
its USB settings. Open `PTP:` in Workbench or use `List PTP:` in Shell.

## Browse and copy

Each device appears under the model name reported by DeviceInfo.
`Apple iPhone` appears as `iPhone`. If a name is already in use, the driver
appends a suffix such as `-2`. A device without a model name appears as
`Camera-<USB ID>` for PTP or `Device-<USB ID>` for MTP. Storage directories
use the volume label or storage description reported by the device, with
suffixes for duplicates within each device. Unnamed storage appears as
`Storage-<PTP storage ID>`. Use the names
shown by `List PTP:` and `List PTP:iPhone/` in your paths.

```text
List PTP:
List PTP:iPhone/Storage-00010001
Copy PTP:iPhone/Storage-00010001/DCIM/IMG_0001.JPG RAM:
```

Directory listings are cached for each mounted store. Failed refreshes
return an error so a stale or partial listing does not look complete.
When object notifications are unavailable, opening a directory listing
periodically fetches the current object handles again. Removing media
invalidates the old directory tree and its open handles when the driver
receives a removal event or observes the storage ID disappear. If USB event
monitoring is unavailable, a cached storage ID list can be reused for up to
two seconds. A fresh listing incorporates the device's `ObjectAdded`,
`ObjectRemoved`, and `ObjectInfoChanged` notices. When a file changes,
the driver refreshes its directory, even if the filename and size are
unchanged. Reopen the file to read its updated contents. Reads through old
locks on removed or changed objects fail. Those locks can still be closed
safely, and unrelated cached objects and open files stay available.
If the notice queue overflows, a subsequent read or listing first
reconciles affected ancestor directories against complete handle lists. If the driver can no longer identify which removal notices were lost, it
rebuilds the affected cache and old locks may need to be reopened.
The driver revalidates the cache after `UnreportedStatus` and reopens
a lost PTP session. During MTP recovery, a matching already-open reply
allows the driver to close and reopen the device session. Storage changes
refresh access, capacity and labels. MTP property-change events refresh
object metadata. On Android and on MTP devices with missing or unreliable
change notifications, a read or listing rechecks directory metadata if
three seconds have elapsed since the previous check. Where the device supports it, the driver fetches properties in
batches for small subdirectories and uses individual object information
for entries the batch cannot supply. A same-ID media
swap without a notice can still require reconnecting.
Characters that cannot be represented in an Amiga filename are replaced
with underscores.

The driver reads requested ranges when the camera supports PTP partial reads.
For other cameras it downloads the whole object into a temporary file under
`T:` on the first read and removes the file when the object is closed. Make
sure `T:` has room for the full object on those cameras. On MTP devices,
the driver uses the 64-bit Object Size property when the legacy size
overflows. It uses `GetPartialObject64` for large objects when the device
advertises it. Full-file staging remains available for other MTP devices
and requires a filesystem that supports the object's size.

Dismount `PTP:` after closing its files and disconnecting its cameras.
The next camera attach can start the volume again.

## Volume capacity

DOS volume information shows the combined capacity and free space of
the mounted PTP and MTP stores that report both byte counts through
`GetStorageInfo`. It refreshes cached values as needed on successive
queries. Stores with missing or inconsistent byte counts are omitted.
The driver increases the reported block size for large volumes to fit
the DOS counters. Use `Info PTP:` in Shell.
[PTP StorageInfo dataset, §5.5.3](https://people.ece.cornell.edu/land/courses/ece4760/FinalProjects/f2012/jmv87/site/files/pima15740-2000.pdf#page=33) · [USB-IF MTP v1.1, §5.2.2](https://www.pjrc.com/tmp/Media_Transfer_Protocol.pdf#page=48)

## Upload files

Copy to an existing directory on a writable camera storage area. For example:

```text
Copy RAM:IMG_0002.JPG "PTP:Digital Camera/Storage-00010001/DCIM/"
```

Storage directories show write access when the device reports that the store
is writable and supports uploads. The driver checks the destination store
before staging the file and again before sending it. Both read-only access
modes block uploads. A store that explicitly permits deletion can still
accept deletes when the device advertises that operation.

The file is staged under `T:` and uploaded when the destination file handle
closes. `T:` must have space for the full file. Legacy PTP uploads are
limited to 4 GiB minus 13 bytes. Devices advertising MTP
`SendObjectPropList` can accept larger objects. Compatible Android
devices can also use `SendObjectInfo` with a large-size marker and a
streamed `SendObject` after the driver checks current free space. The
device can impose a per-file size limit on either path. A failed staging
write prevents upload on close.
Use a new filename for each upload.

## Manage files

When the device advertises support, create folders, delete files,
move objects by keeping their name within the same store, and use MTP
to rename objects or set their modification time. When the device
provides per-format property information, the driver checks whether it
allows each change. The driver rejects
recursive directory deletion, moves across stores, and moves that also
change the filename. Existing files are protected from implicit replacement.

## Camera commands

`Tools/USB2PTP` uses the session owned by `PTP:`. Commands depend on
the operations reported by the selected camera. Press Ctrl-C to cancel
an active command. Capture requests return when the device accepts the
request. The new image can take time to appear.

```text
USB2PTP "PTP:Digital Camera" CAPTURE
USB2PTP "PTP:Digital Camera/Storage-00010001/DCIM/IMG_0001.JPG" THUMB RAM:thumb.jpg
USB2PTP "PTP:Digital Camera" DESCRIBE 0x5001 FILE RAM:battery-desc.bin
USB2PTP "PTP:Digital Camera" GETPROP 0x5001 FILE RAM:battery.bin
```

`CAPTURE` accepts an optional `FORMAT` code. `DESCRIBE` and `GETPROP`
save binary PTP datasets. `SETPROP` takes the property code and a raw
value from `FILE` in the format the camera reports.

The earlier PTP browsing and file-transfer path has been used on physical
hardware. The new recovery, MTP large-object, file management, and camera
command paths still await hardware validation.

## File modification dates

Directory listings and file inspection show valid device-reported
ObjectInfo modification dates. Dates with an explicit UTC offset are
shown in UTC. Dates without an offset retain the time reported by
the device. Absent, malformed, or out-of-range dates use the existing
node creation time.
[PTP ObjectInfo dataset](https://previewnorm.com/iso/ISO%2015740-2013%20PDF.pdf#page=23) · [PTP DateTime strings](https://previewnorm.com/iso/ISO%2015740-2013%20PDF.pdf#page=18)
