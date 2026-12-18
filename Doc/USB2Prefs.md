# USB2Prefs

Copy `Prefs/USB2` and `Prefs/USB2.info` from the USB2 archive to `SYS:Prefs/`
and run **USB2**. Choose Audio, Bluetooth, Ethernet, Keyboard, Notifications, Parallel,
Printer, Serial, Storage, or Video from the list on the left. The
selected page opens on the right. Open the **Unit** chooser in a device
page's default group to select a setting.

- **Automatic** keeps the service's normal selection.
- **First Device** uses the lowest registered compatible unit. If it is busy, the
  request can fail instead of trying a different unit.
- **Custom Device** uses the item selected with the **Custom** button. Ethernet selects a
  driver by name and uses its lowest registered unit. The other device
  pages select a unit number.

**Use** applies the choices for this session, **Save** also keeps them
across reboots, and **Cancel** discards edits. Device defaults apply on the
next open. **Use** writes to `ENV:USB2/`, and **Save** also writes to
`ENVARC:USB2/`. USB2 reads settings from their old locations until you save
them in the new folder.

## Audio

Open `Tools/USB2Mixer` for the compact Speaker and Mic panel. Each is a
vertical fader with mute and a peak meter for the default USB2 AHI device. **Mixer…**
switches to the full device and program controls in the same application.
**Volume…** switches back. Run `USB2Mixer PREFS` to open the full mixer
directly from a Shell.
The native playback mixer runs inside `usb2audio.device` and stays active
when the control panel closes.

**Connected audio devices** lists the USB playback and capture endpoints
registered with `usb2audio.device`, available PCI playback endpoints, and the configured Bluetooth output when its adapter is ready. Each row shows the name and type.
The list updates automatically while the Audio page is open. **Refresh**
checks for changes immediately. While USB enumeration is busy, the page
keeps its last complete list and refreshes it when USB becomes available.

Each row has a volume slider on the left and a device cycle list on the right.

| Unit | First choice | Listed devices |
| --- | --- | --- |
| Speaker - Unit 0 | **Automatic** picks the first compatible output | Playback outputs |
| Mic - Unit 1 | **Automatic** picks the first compatible input | Capture inputs |
| Units 2–4 | **Select** leaves the unit unassigned | Playback outputs and capture inputs |

An explicitly assigned device appears only in its unit's cycle list.
Choose **Automatic** or **Select** on that unit to make the device available
to the other compatible units. A disconnected device keeps its assignment.

Selecting a specific output immediately requests a switch for the active
USB2 AHI playback session and uses the selected unit's volume. This works
when one playback session is running. The driver needs time to open the
new output, especially over Bluetooth. **Use** applies the assignments to
future AHI sessions for this boot, and **Save** keeps them across reboots.

Each unit has a 0–100% slider. Releasing it previews the level on the
unit's active stream. At 0% playback or capture continues with silent
samples. 100% preserves the application's existing AHI gain. **Cancel**
restores the previous levels. **Use** keeps them for this boot and
**Save** keeps them across reboots.

The default microphone is selected when the next AHI session opens.
The Unit 1 slider is the capture master, including for an active
recording. An AHI application that selects a different microphone uses
its assigned Unit 2–4 level in addition to the capture master. Playback
uses the Unit 0 master in the same way.

These five units are USB2Prefs settings. Direct opens of
`usb2audio.device` keep their existing device-unit numbering.
Install USB2Prefs 1.37, `usb2.audio` 6.30, and the matching `usb2.kmod` and
`cls_Audio.Driver` from the same archive.

## Keyboard

The **Lock keys** group on the **Keyboard → Default** tab shows live Num Lock
and Caps Lock states below their settings. This works with keyboards that
have no lock LEDs.

Choose **Toggle with key** for normal Num Lock behavior. **Always on (numbers)**
fixes the keypad in numeric mode. **Always off (navigation)** fixes it in
navigation mode. Both fixed modes ignore the Num Lock key.

For Caps Lock, **Ignore key** turns Caps Lock off and ignores later presses.
**Double-tap to toggle** changes the state after two presses on the same
keyboard within the double-click delay set in AmigaOS Input preferences.
As in the CapsLock commodity, each press in a rapid sequence is compared
with the preceding press. The keyboard LED and current state follow any
accepted change. If you run the CapsLock commodity, disable it in
Commodities Exchange when using this USB2 mode.

**Use** and **Save** apply the choices immediately to connected USB keyboards.
The stack loads the saved choices at full boot, once DOS and the environment
are available.

## Notifications

The **Notifications** page has separate **Device added** and **Device removed**
settings. Each event has its own **Workbench pop-up** and **Sound** controls.
USB2 starts its own notification process when it needs to post a Workbench
pop-up. The process is included in `usb2.kmod`.
Ringhio pop-ups show the action and USB product name, followed by the driver
title and the USB VID:PID. If the driver title is unavailable, the second
line shows **USB device** followed by the VID:PID.

Cycle **Sound** through **Off**, **Built-in Sound**, and **Custom Sound**.
With **Custom Sound** selected, use the **Sound file** gadget to choose an
audio file handled by an installed AmigaOS sound datatype, such as 8SVX.
The built-in sound is a rising tone for insertion and a falling tone for
removal. It also plays if the custom sample cannot be played.

Workbench pop-ups and sound both default to **Off** for insertion and removal.
**Use** applies the settings immediately and **Save**
keeps them across reboots. Existing `USB2-Notifications` settings apply to
both events until you save separate preferences. The Master worker handles
alerts after the stack finishes booting.

## Ethernet

The **Ethernet** page has **Default**, **SSIDs**, and **Devices** subtabs.
The last two manage Wi-Fi profiles. Add, edit, or remove entries there. A device's profile can select
its saved SSID and enable autoconnect. The main **Save**, **Use**, and
**Cancel** buttons also apply to the Wi-Fi edits. The integrated editor
uses `usb2wifi.library` 1.49 or later for the **Default** subtab.

## Per-device settings

**Keyboard**, **Parallel**, **Serial**, and **Storage** each have **Default**
and **Overrides** tabs. Use **Default** for class-wide settings. On
**Overrides**, pick a connected unit from **Connected device** and choose a
setting to create a rule. You can also select, edit, or remove saved rules
for disconnected devices. USB2 identifies each interface by its USB IDs and
serial number, or by its USB port path when it has no usable serial. A storage
setting covers all LUNs on that interface.

**Storage → Overrides** also lists built-in mass-storage rules by USB ID and
firmware range. Select a row to see that rule's built-in state and any edits.
Choose **Use built-in**, **Force off**, or **Force on** for each quirk. The
choices apply to all firmware versions of the selected USB ID. **Use** and
**Save** apply quirk edits for the current boot only. Reconnect the device to
apply them.

- **Storage** starts with **Automatic** for each media type. Automatic mounts
  USB floppy drives identified by their UFI interface and CD-ROM and optical
  units read-only. It mounts hard disks and other direct-access devices
  read-write. Choose **Skip automount** to leave a raw `usb2disk.device` unit
  available for manual mounting. Read-only mode blocks disk writes and
  mutating Direct SCSI requests. Physical write protection applies in all modes.
- **Serial** lets you set baud rate, parity, and stop bits independently,
  even with no adapter connected. The defaults apply at the first open of a
  new session, with eight data bits. Applications can override the line
  settings with `SDCMD_SETPARAMS`.
- **Parallel** lets you set standard, fast, or slow I/O mode and standard or
  ACK handshaking. USB2 sets the corresponding `IOExtPar` flags when an
  application opens `usb2parallel.device`. The connected backend must support
  the selected mode. You can set the defaults before connecting an adapter.
- **Keyboard** offers **Automatic**, **Boot protocol**, and **Report protocol**
  for boot-capable USB keyboards. Automatic tries Report protocol first and
  can fall back to Boot protocol. Boot protocol requests the simple boot
  format first. Report protocol uses the keyboard's report descriptor and
  disables boot fallback if report setup fails.
- **Storage** can prefer Bulk-Only Transport for a storage interface that
  offers it. UAS selection is available in builds with `MSD_UAS=1`.
  Select **Automatic** in a device or model's **Storage transport** override
  to bypass its built-in Bulk-Only preference. [Mass-storage device quirks](MSDQuirks.md)

To override a default for a whole model, enter its USB
vendor and product IDs as `VID:PID` (for example `1234:abcd`). Enter an optional
comment in the wider field beside the ID, click **Add ID**, then select a
behavior. To edit a saved comment, select the model row, edit the field, and
click **Add ID** again. The device can be disconnected. **Use default**
inherits the next applicable setting. A rule for a specific connected or
previously saved device takes precedence over the model rule, then the page
default applies if neither has an override. Select a rule and click **Remove
override** to delete it from the list.

Reconnect a device after applying a Storage or keyboard protocol change.
USB2 loads saved choices at full boot. Devices bound before that point can
retain their early boot protocol or mounts until they are reconnected. For
a disk that was discovered early and still has no announcement or open
handle, USB2 applies the policy before the first full-boot announcement.

## Using the defaults

- AHI uses the Audio preference for each new allocation.
- `USB2Video` and `USB2Bluetooth` use the preference when you omit
  `UNIT`. An explicit unit overrides the preference. Use the matching
  Bluetooth2 module and USB Bluetooth class driver with `USB2Bluetooth`.
- Applications can open `usb2ethernet.device`, `usb2serial.device`,
  `usb2parallel.device`, `usb2printer.device`, or `usb2video.device` on
  unit **65536** (`USB2_DEFAULT_UNIT`) from a DOS process to follow the
  preference. Use that number in application or printer preferences that
  accept it. Explicit unit numbers keep their existing meaning.
- For these device opens and the Bluetooth tool, Auto uses unit 0.
  In Auto, the video tool keeps its existing camera selection.

## Reconnecting USB units

The stack matches returning devices by USB vendor ID, product ID, interface,
and serial number. A device without a usable serial must return to the same USB
port path. When built with `DRV_MSD=1`, mass storage also matches the logical
unit number on the USB device.

- Audio, serial, and printer keep an open unit reserved while the device is
  disconnected. Submit new I/O after it returns. Interrupted transfers report
  an error to the application. For AHI playback, close and reopen the
  application's AHI audio session after the output returns.
- Disk and Ethernet reuse the unit number. Existing handles remain disconnected.
  Reopen the Ethernet interface or let the disk mounter reopen the returned
  volume. Interrupted disk writes and network requests are never replayed.
- A parallel backend can use `RegisterDevice` on `usb2parallel.device` 1.7
  to reserve its open unit and route new requests after reconnect. The archive
  includes the parallel frontend.

Unit numbers can change when adapters are reconnected in a different
order. An audio endpoint without a unique serial is identified by its USB
port path.
