# USB2TypeC

USB2TypeC is an experimental AmigaOS 4 Shell tool for a Cypress/Infineon
CCGx controller running UCSI 1.0 through 1.2 firmware with the CCGx I²C
register map. The controller must be reachable through `i2c.resource`.
Use the bus number, 7-bit decimal address, and one-based connector number
from the board documentation. Run the tool only on a controller assigned
to this OS so that it is the sole UCSI policy manager.

`USB2TypeC BUS ADDRESS CONNECTOR INIT` starts the CCGx UCSI interface,
resets the policy manager, and enables command completion. The default
report shows port status and the locally advertised alternate-mode entries.
Omit `INIT` for subsequent commands to avoid resetting the firmware's policy
state. Repeat initialization to recover a timed-out command. Initialization
can change existing policy settings.

- Run `USB2TypeC BUS ADDRESS CONNECTOR CABLE` to query an attached cable
  through UCSI firmware that advertises Cable Details support. The output shows
  the controller-reported maximum speed, current capability, plug type,
  active or passive cable type, VBUS continuity, lane direction, and latency
  code. Active cables also show alternate mode support. The firmware may
  reject the query when cable details are unavailable. `INIT` is optional.
  Run `ROLE` and `CAM` as separate commands.
- Append `ROLE SOURCE` or `ROLE SINK` to request a USB Power Delivery role
  swap on a connected port with a PD contract. The tool queries the final
  power direction. The firmware and partner decide the contract.
- Append `CAM index PINS mask` to request DisplayPort source mode. Use
  a displayed DisplayPort CAM index (SVID `FF01`) and a pin mask of 4, 8,
  or 16 for assignment C, D, or E. The tool checks the connector and
  partner advertisements and verifies the firmware's active CAM.
  Use `PINS 0` to exit the selected active mode. Display output also
  requires the board to route a GPU DisplayPort signal to the connector.

The AmigaOS cross-build and host controller simulation have passed.
Register transactions and port behavior on physical boards are unverified.
This tool uses firmware-managed port operations. USB4 router discovery,
tunnel management, and generic xHCI connector control require separate
platform drivers.

The command layout follows the [UCSI specification](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/usb-type-c-ucsi-spec.pdf).
The [Linux CCGx driver](https://github.com/torvalds/linux/blob/master/drivers/usb/typec/ucsi/ucsi_ccg.c)
documents the controller's mailbox and interrupt registers.

## Host test

Run from the repository root with a C compiler.

```sh
cc -std=c11 -Wall -Wextra -Werror Programs/USB2TypeC/Test/Controller.c \
    Programs/USB2TypeC/src/CCG_Start.c Programs/USB2TypeC/src/UCSI_*.c \
    -o /tmp/usb2-typec-controller
/tmp/usb2-typec-controller
```
