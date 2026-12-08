# USB2 Stack Installation Notes

To install the new USB2 stack, the recommended approach is to create a new boot configuration in Kickstart/Kicklayout rather than modifying your existing one. This allows you to safely test the new stack while keeping your original configuration intact.

## Step 1: Clone Existing Configuration

Copy your default configuration section (for example “AmigaOS 4.1”) and rename it to something like:

```
LABEL AmigaOS 4.1 (USB2)
```

## Step 2: Remove Old USB Stack Modules

In the new section only, remove the following modules from the Kickstart list:

```
MODULE Kickstart/usbresource.library
MODULE Kickstart/usbsys.device
MODULE Kickstart/bootmouse.usbfd
MODULE Kickstart/bootkeyboard.usbfd
MODULE Kickstart/hub.usbfd
MODULE Kickstart/massstorage.usbfd
MODULE Kickstart/uhci.usbhcd
MODULE Kickstart/ohci.usbhcd
MODULE Kickstart/ehci.usbhcd
```

These belong to the old USB stack and must not be loaded together with USB2.

## Step 3: Add USB2 Module

In the same location where the old USB modules were listed, add:

```
MODULE Kickstart/usb2.kmod
```

Do NOT load any of the old USB stack components together with usb2.kmod.

## Important Notes

* Only modify the new configuration section.
* Keep your original configuration unchanged as a fallback.
* Do not mix old USB stack modules with usb2.kmod.
* If the system fails to boot, select your original configuration from the boot menu.

After saving the updated Kicklayout, reboot and select the new configuration to test the USB2 stack.

Here is an example of an Amiga X5000 config section.

```asm
; Configuration name
LABEL AmigaOS 4.1 (USB2)
EXEC Kickstart/loader
MODULE Kickstart/kernel
;
MODULE Kickstart/FastFileSystem
MODULE Kickstart/CDFileSystem
MODULE Kickstart/NGFileSystem
MODULE Kickstart/SmartFileSystem
;
MODULE Kickstart/battclock.resource.kmod
MODULE Kickstart/bootmenu.kmod
MODULE Kickstart/bootimage
MODULE Kickstart/bootsd.resource.kmod
MODULE Kickstart/con-handler.kmod
MODULE Kickstart/console.device.kmod
MODULE Kickstart/dos.library.kmod
MODULE Kickstart/diskboot.kmod
MODULE Kickstart/diskboot.config
MODULE Kickstart/elf.library.kmod
MODULE Kickstart/env-handler.kmod
MODULE Kickstart/FileSystem.resource.kmod
MODULE Kickstart/gadtools.library.kmod
MODULE Kickstart/hunk.library.kmod
MODULE Kickstart/input.device.kmod
MODULE Kickstart/intuition.library.kmod
MODULE Kickstart/keyboard.device.kmod
MODULE Kickstart/keymap.library.kmod
MODULE Kickstart/mounter.library
MODULE Kickstart/newlib.library.kmod
MODULE Kickstart/nonvolatile.library.kmod
MODULE Kickstart/petunia.library.kmod
MODULE Kickstart/ram-handler.kmod
MODULE Kickstart/ramdrive.device.kmod
MODULE Kickstart/ramlib.kmod
MODULE Kickstart/shell.kmod
MODULE Kickstart/strap.kmod
MODULE Kickstart/timer.device.kmod
;
MODULE Kickstart/graphics.library.kmod
MODULE Kickstart/PCIGraphics.card
MODULE Kickstart/RadeonHD.chip
MODULE Kickstart/ATIRadeon.chip
MODULE Kickstart/3DLabsPermedia2.chip
MODULE Kickstart/3dfxVoodoo.chip
;
MODULE Kickstart/p5020sata.device.kmod
MODULE Kickstart/sii3112ide.device.kmod
MODULE Kickstart/sii3114ide.device.kmod
MODULE Kickstart/sii3512ide.device.kmod
MODULE Kickstart/sii0680ide.device.kmod
MODULE Kickstart/lsi53c8xx.device.kmod
MODULE Kickstart/it8212ide.device.kmod
;
MODULE Kickstart/usb2.kmod
MODULE Kickstart/xena.resource.kmod
```

## QEMU PCI Ethernet

Install the matching `usb2.kmod` and copy the PCI Ethernet drivers from
`usb2/Libs/USB2` in the archive to `LIBS:USB2` in the guest. The drivers
load during USB2 startup.

| QEMU device | Driver | PCI ID |
| --- | --- | --- |
| `e1000` | `pci_E1000.Driver` | `8086:100e` |
| `e1000e` | `pci_E1000E.Driver` | `8086:10d3` |
| `rtl8139` | `pci_RTL8139.Driver` | `10ec:8139` |

For example, use `-netdev user,id=guestnet -device e1000,netdev=guestnet`
to attach an e1000 to the Sam460ex guest. In an existing launcher, replace
the device model on the existing `-device` argument. In AmigaOS TCP/IP
preferences, select `DEVS:Networks/usb2ethernet.device` from the archive and
the unit assigned at boot. The USB2 debug log gives the unit number.
With a single registered Ethernet adapter, use unit 0. Enable DHCP when
using QEMU's default user networking.
