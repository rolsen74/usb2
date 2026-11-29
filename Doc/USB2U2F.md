# FIDO U2F security keys in USB2

`Tools/USB2U2F` uses the `usb2.device` interface to claim an available FIDO HID application with unnumbered 64-byte interrupt reports. It supports the USB transport used by QEMU's `u2f-passthru` and compatible physical USB keys.

On a Linux host, pass the HID raw node of your security key to QEMU on an existing USB bus. The QEMU process needs read and write access to that node.

```text
-device u2f-passthru,hidraw=/dev/hidrawN
```

Run the following commands from the AmigaOS Shell.

```text
USB2U2F
USB2U2F DEVICE 0 VERSION
USB2U2F DEVICE 0 PING 128
USB2U2F DEVICE 0 APDU 00030000000000
```

Without arguments the tool lists available FIDO HID interfaces. Commands default to the first listed device. Each command allocates a fresh channel and releases the interface afterward. `VERSION` checks for the U2F version response, `PING` checks an echo, and `APDU` takes one hexadecimal command without spaces and prints the response, including its final two status bytes. The example sends the U2F version APDU. A successful Shell status from `APDU` means a response arrived. Applications must check the APDU status word and handle any touch prompts, retries, and registration or authentication data. Browser and WebAuthn integration requires an application.

[QEMU U2F devices](https://www.qemu.org/docs/master/system/devices/usb-u2f.html) · [FIDO U2F HID protocol](https://fidoalliance.org/specs/fido-u2f-v1.2-ps-20170411/fido-u2f-hid-protocol-v1.2-ps-20170411.pdf)
