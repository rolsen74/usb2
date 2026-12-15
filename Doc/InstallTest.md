# USB2 installer file checklist

Use the `usb2-release.lha` payload and test on a fresh AmigaOS 4 installation and an upgrade from an older USB2 installation. A file listed under **Add or update** is added on a fresh install and replaced on an upgrade when its component is selected.

## Required changes

| Action | File | Expected result |
| --- | --- | --- |
| Add or update | `SYS:Kickstart/usb2.kmod` | Embedded version `usb2.kmod 1.146 (02.12.2026)` for the current archive. The installed bytes match that archive's module. |
| Add or update | `SYS:Prefs/USB2` and `SYS:Prefs/USB2.info` | Current archive contains `USB2Prefs 1.36 (02.12.2026)` and its Workbench icon. |
| Create if absent | `SYS:Tools/` | The stock Sam460 guest had no `SYS:Tools/` drawer. Create it before copying USB2Prefs and any optional tools. |
| Add or update | `SYS:Tools/USB2` | Copy the archive's `Prefs/USB2` binary to this destination. It must report `USB2Prefs 1.36 (02.12.2026)` for the current archive. Copy `Prefs/USB2.info` to `SYS:Tools/USB2.info` for Workbench launch. |
| Add or update | `SYS:C/USB2Notify` | Copy the current helper from `C/USB2Notify` and verify it matches the archive before cleaning up the previous location. |
| Delete if present | `SYS:Libs/USB2/USB2Notify` | File is absent after both a fresh install and an upgrade. Seed the old location before the upgrade test. |
| Back up, then edit | `SYS:Kickstart/Kicklayout` | Save the original to a separate file. Duplicate the first compatible boot entry on the selected partition, remove the [old USB modules](../INSTALL.md#step-2-remove-old-usb-stack-modules) from the copy, and add exactly one `MODULE Kickstart/usb2.kmod` there. Keep the original boot entry selectable. A repeat install should reuse the USB2 entry. |
| Rename in the release drawer | `Install` → `Install.txt` and `Install.info` → `Install.txt.info` | Both renamed files are already in the current archives. The manual icon opens the text in MultiView. |

## Optional files to add or update

The paths below are relative to `SYS:`. `A/B.{Class,Driver}` means both `A/B.Class` and `A/B.Driver`.

| Component | Destinations in the current release |
| --- | --- |
| Audio | `Devs/AHI/usb2.audio`, `Devs/AudioModes/USB2`, `Libs/USB2/cls_Audio.{Class,Driver}` |
| PTP | `Libs/USB2/cls_PTP.{Class,Driver}` |
| Printer | `Devs/usb2printer.device`, `Libs/USB2/cls_Printer.{Class,Driver}` |
| Serial | `Devs/usb2serial.device`, `Libs/USB2/cls_CDCACM.Class`, `Libs/USB2/ser_FTDI.{Class,Driver}`, `Libs/USB2/ser_PL2303.{Class,Driver}` |
| Video | `Devs/usb2video.device`, `Libs/USB2/cls_Video.{Class,Driver}`, `Libs/USB2/misc_PlayStationEye.Class`, `Tools/USB2Video`, `Tools/USB2Video.info` |
| Wired networking | `Devs/Networks/usb2ethernet.device`, `Libs/USB2/eth_AX88772.{Class,Driver}`, `Libs/USB2/eth_Pegasus.{Class,Driver}`, `Libs/USB2/eth_RTL8152.{Class,Driver}`, `Libs/USB2/pci_E1000.Driver`, `Libs/USB2/pci_E1000E.Driver`, `Libs/USB2/pci_RTL8139.Driver` |
| Wi-Fi | `Devs/Networks/usb2ethernet.device`, `Devs/Firmware/rt2870.bin`, `Devs/Firmware/rt2870.licence`, `Devs/Firmware/rtl8188eufw.bin`, `Devs/Firmware/rtl8188eufw.licence`, `Libs/USB2/eth_RT2870.{Class,Driver}`, `Libs/USB2/eth_RTL8188EU.{Class,Driver}`, `Libs/usb2wifi.library`, `Libs/usb2wpa.library`, `Libs/usb2wpa2.library`, `Libs/usb2wpa3.library` |
| Wacom | `Libs/USB2/misc_Wacom.{Class,Driver}` |
| Tools | `Tools/USB2Analyzer`, `Tools/USB2Analyzer.info`, `Tools/USB2SDR`, `Tools/USB2SDR.info` |

## AmigaOS checks

Run the version commands from Shell. `FILE` reads the installed file instead of a resident module with the same name. [AmigaDOS Version documentation](https://wiki.amigaos.net/wiki/AmigaOS_Manual:AmigaDOS_Command_Reference#VERSION)

```text
Version SYS:Kickstart/usb2.kmod FILE FULL
Version SYS:Prefs/USB2 FILE FULL
Version SYS:Tools/USB2 FILE FULL
```

1. Check that `SYS:Libs/USB2/USB2Notify` is absent and `SYS:C/USB2Notify` exists. Enable notifications in USB2 preferences and connect a test device to verify the new helper starts.
2. Compare the saved `Kicklayout` with the original. Check the original boot entry and inspect the new entry for the USB module change. Cold boot the new entry, check `Version usb2.device FULL`, verify USB input, and open the installed USB2 tool. Boot the original entry to verify fallback.
3. Repeat the installation. Verify a single USB2 boot entry, matching file versions, and continued absence of the legacy notifier. Test that optional files are installed only when their components are selected.
4. Open **Install USB2** and check text and control legibility across its pages. The Workbench icon loads the [background PNG](../Installer/Background.png) using `BACKFILL`. [Installation Utility tool types](https://wiki.amigaos.net/wiki/Installation_Utility#Tool_Types)
5. On the partition page, verify that the prompt and free-space line sit immediately above and below the chooser. Select a second writable AmigaOS partition and verify that the free-space value updates on the image background. From the action page, choose **Edit Kickstart** and verify that Notepad opens that partition's `Kickstart/Kicklayout` and creates a backup beside it. Reopen the installer after saving any changes.
6. On the action page, verify that **Next** is disabled and **Previous** and **Cancel** are available. With USB2 installed, choose **Remove** using the matching release and verify that the six component checkboxes start checked. Select only **USB2 Tools**, advance, and verify that the review lists the matching Tools files and keeps Kicklayout. With more than one page of matches, use **More files** to inspect the rest of the list. Click **Previous** to return to the same selection and **Previous** again to return to the action menu. Open **Remove** again, confirm removal, and verify the installed matches and installer-created boot entry are gone and that the original boot entries and saved settings are present. Check that removal preserves modified files and stops if a custom boot entry still references USB2.
7. Open **Install / Update** and verify that all six components and **Ask before overwrite** start checked. Seed two installed files that differ from the release. Click **Next** and verify the log shows completed copies, followed by the old and new filenames, versions, and modification dates. Verify **Next** is disabled while the comparison is visible. Choose **Skip** and verify that the two rows become one skipped result before the next comparison. Choose **Update** and verify the copy is logged and the file is replaced. Cancel at a comparison and verify prior copies remain and the pending file stays intact. Skip the usb2.kmod update or install just Prefs or Tools with **USB2 Stack** unchecked and verify that Kicklayout stays intact. A new USB2 boot entry should be added with a backup when the stack is installed, without an overwrite comparison for Kicklayout.

## QEMU smoke test

The Sam460ex AmigaOS 4.1 guest used disposable disk overlays and a temporary test script with files extracted from `usb2-release.lha`. The test seeded and deleted `SYS:Libs/USB2/USB2Notify`, and `SYS:C/USB2Notify` was present after reboot.

The test verified the saved `Kicklayout` against the original and checked that a repeat run left one USB2 test entry. The original entry booted to Workbench with the USB2 entry appended. On another overlay, the test entry was temporarily placed first for a cold boot. AmigaOS reported both the installed `usb2.kmod` and the running `usb2.device` as `1.146`. After creating the `SYS:Tools/` drawer, AmigaOS reported the installed `SYS:Tools/USB2` as `USB2Prefs 1.36`. It found the companion icon and opened the preferences window when the executable was launched from Shell.

Installation Utility uses `BACKFILL` at the image's native size. The 640 × 448 background from the release archive displayed the plug above the navigation buttons on the options and review pages in QEMU.

The release wizard was exercised on a fresh Sam460ex overlay with a seeded legacy notifier. The installed files were checked after reboot. AmigaOS reported `usb2.kmod 1.146` and `USB2Prefs 1.36` at the required paths. The old notifier was gone, the new notifier and Tools icon were present, Kicklayout had a backup and the USB2 boot entry, and the selected USB audio class was installed. Host-side tests exercised all optional file groups, repeat installation, and rollback after a destination error.

A live notifier popup and optional hardware operation remain to be tested.
