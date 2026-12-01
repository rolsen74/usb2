/* SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DEVICES_USB2PRINTER_H
#define DEVICES_USB2PRINTER_H

/* IOStdReq on an open usb2printer.device unit. io_Data and io_Length
 * describe the output buffer. io_Actual includes the two-byte big-endian
 * IEEE 1284 length field. The returned bytes are not NUL-terminated.
 * IOERR_BADLENGTH means the buffer is too small, IOERR_NOCMD means the
 * printer stalled the identity request, and ParErr_LineErr means a USB
 * error or malformed/incomplete reply. io_Actual is zero on failure.
 */
#define USB2PRINTER_CMD_GET_DEVICE_ID 0x8000
#define USB2PRINTER_DEVICE_ID_MAX 1024U

#endif
