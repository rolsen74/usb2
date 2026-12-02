# USB PTP and MTP

cls_PTP.Driver uses one `PTP:` volume for compatible PTP cameras, MTP phones,
and media players. Browse and download files from each device's directory.
Uploads require the device to advertise `SendObjectInfo` and `SendObject`
and to report the target store as read/write through `GetStorageInfo`.

`cls_PTP.Class` matches the USB Still Image Capture interface (`06/01/01`).
The driver reads the DeviceInfo vendor extension ID to identify MTP on that
interface. `cls_MTP.Class` also recognizes Android-style vendor interfaces
(`FF/FF/00`) that identify themselves with the USB interface name `MTP`.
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

Directory listings are cached for each mounted store. Removing media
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
Reconnect to refresh changes the device did not report or a same-ID swap missed by polling.
Characters that cannot be represented in an Amiga filename are replaced
with underscores.

The driver reads requested ranges when the camera supports PTP partial reads.
For other cameras it downloads the whole object into a temporary file under
`T:` on the first read and removes the file when the object is closed. Make
sure `T:` has room for the full object on those cameras. Objects whose size
cannot be represented in the standard PTP object record cannot be copied.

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
modes are write-protected, including the mode that permits object deletion
on the device.

The file is staged under `T:` and uploaded when the destination file handle
closes. `T:` must have space for the full file. Uploads are limited to
4 GiB minus 13 bytes by the USB PTP container size. A successful close makes
the new file visible in `PTP:`. The camera may limit which file types or
filenames it accepts. Use a new filename for each upload. The driver protects
existing files and folders against replacement, renaming, and deletion.

Directory browsing, downloads, and uploads have been tested with a mocked
camera. MTP identification and shared-volume browsing and transfers have
been tested with mocked devices. Testing on physical hardware is pending.

## File modification dates

Directory listings and file inspection show valid device-reported
ObjectInfo modification dates. Dates with an explicit UTC offset are
shown in UTC. Dates without an offset retain the time reported by
the device. Absent, malformed, or out-of-range dates use the existing
node creation time.
[PTP ObjectInfo dataset](https://previewnorm.com/iso/ISO%2015740-2013%20PDF.pdf#page=23) · [PTP DateTime strings](https://previewnorm.com/iso/ISO%2015740-2013%20PDF.pdf#page=18)
