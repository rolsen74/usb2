# USB2Legacy

## ActiveSync (EF 01 01)

`USB2Legacy activesync` lists interfaces with the ActiveSync class code
and a bulk endpoint pair. On a device that declares the class at device
level, the list includes its bulk interfaces for explicit selection.

```text
USB2Legacy activesync INDEX INPUT OUTPUT LIMIT [PAIR]
```

The tool opens the selected interface for one exchange, sends the
line-control request that starts the legacy ActiveSync transport, and
then transfers binary data. Use `-` for INPUT to skip writing or
`0` for LIMIT to skip reading. PAIR is the zero-based endpoint pair
index. It defaults to the second pair if the interface has two pairs.
The calling application supplies the ActiveSync session protocol.

## Palm Sync (EF 01 02)

`USB2Legacy palm` lists Palm Sync devices. Start HotSync on the handheld
first if its USB sync interface only appears during a session.

```text
USB2Legacy palm INDEX INPUT OUTPUT LIMIT [PAIR]
```

The tool queries Palm connection information and selects the reported
HotSync endpoints when available. Supply PAIR to use a descriptor-order
endpoint pair instead. The tool
sends the Palm close notification after the exchange. The calling
application supplies the Palm HotSync protocol.

## Wireless USB Wire Adapter (EF 02 02)

`USB2Legacy wamp` lists wire adapter interfaces on devices with the
Wire Adapter Multifunction Peripheral device code.
`USB2Legacy wamp INDEX` shows the wire adapter descriptor.
`USB2Legacy wamp INDEX RPIPE` reads a remote-pipe descriptor from the
adapter. RPIPE is zero-based.

Adapter inspection is available over wired USB. Downstream Wireless USB
enumeration and transfers require a Wireless USB host controller driver.

## Wireless USB Cable-Based Association (EF 03 01)

```text
USB2Legacy cbaf
USB2Legacy cbaf INDEX
USB2Legacy cbaf INDEX get DATAINDEX FILE
USB2Legacy cbaf INDEX send DATAINDEX FILE
```

The first command lists association interfaces. Selecting one displays
its association request table. Use the advertised data index for
`get` or `send`. The tool reads an association request into a file or
sends an Association Models Supplement response from a file. The calling
application supplies host information and the connection context and
manages the Wireless USB radio session.
