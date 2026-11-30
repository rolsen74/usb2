/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_MCTP_H
#define USB2_LEGACY_MCTP_H

#define MCTP_USB_HEADER 4
#define MCTP_USB_PACKET 512
#define MCTP_EID_MIN 8
#define MCTP_EID_MAX 254

S32 Legacy_MCTPValidFrames( const U8 *data, U32 size );
void Legacy_MCTPFrameHeader( U8 *data, U8 size );
S32 Legacy_MCTPControl( struct USB2_EPResource *in, struct USB2_EPResource *out, U8 owner, U8 endpoint );

#endif
