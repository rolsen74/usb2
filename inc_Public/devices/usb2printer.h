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

/* Flush earlier writes in submission order and report their transfer result.
 * Finish the job (including optional form feed) when io_Length is 1.
 * With io_Length 0, the job stays open and can receive more writes.
 */
#define USB2PRINTER_CMD_DRAIN 0x8001

/* Retire earlier writes before soft-resetting protocol 1 or 2.
 * io_Data and io_Length must be zero. A successful reset clears job errors.
 */
#define USB2PRINTER_CMD_SOFT_RESET 0x8002

/* Bounded reverse read after earlier writes. io_Actual is the bytes read.
 * Supported on bidirectional protocols. Uses the caller's io_Data buffer.
 */
#define USB2PRINTER_CMD_READ_BACK 0x8003
#define USB2PRINTER_READ_MAX 65536U

#endif
