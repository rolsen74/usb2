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
