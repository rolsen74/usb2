# USB2 CDC control and data access

Install `cls_CDCControl.Driver` and the matching `cls_CDC_*.Class` files
in `LIBS:USB2/`. Reboot to load the rules. Use the numeric index from
`Tools/USB2CDC list` to select an interface. Numeric arguments accept
decimal and `0x` hexadecimal. The SDK interface in `interfaces/usb2cdc.h`
provides the same operations to AmigaOS clients.

```text
USB2CDC list
USB2CDC descriptors DEVICE FILE
USB2CDC read DEVICE REQUEST VALUE LENGTH FILE
USB2CDC write DEVICE REQUEST VALUE [FILE]
```

`descriptors` saves the raw USB configuration descriptor. `read` saves
the data returned by a class request. `write` optionally reads its binary
payload from a file. Requests are validated for the interface's subclass.
The codes and binary payloads below follow the USB-IF class specifications.
[USB-IF CDC specifications](https://www.usb.org/documents?search=CDC)

## Direct Line Control (02 01)

Use write requests `10` through `15` for auxiliary line, hook state, pulse
setup, pulse dialing, pulse timing, and auxiliary ringing. All send a
value and no payload. For example, `USB2CDC write 0 0x11 0` puts interface
0 on hook. Auxiliary line and pulse operations require the corresponding
device capabilities. This exposes the PSTN control requests to applications.
