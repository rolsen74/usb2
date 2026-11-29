# USB2MBIM

Run `Tools/USB2MBIM` on AmigaOS 4 with USB2 active and the modem in MBIM
mode. The tool claims the first available MBIM control interface, opens
an MBIM session, queries Basic Connect Device Capabilities, and closes
the session. It reports the cellular class, supported data classes, and
maximum sessions. The tool accepts a single-fragment Device Capabilities
response.

This utility covers modem capability discovery. Establishing a mobile
data session, exchanging IP packets, and configuring TCP/IP require a
separate implementation. A cross-build has passed. Testing with physical
modems is pending.
