
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_LEGACY_CONTENT_SECURITY_H
#define USB2_LEGACY_CONTENT_SECURITY_H

#define CSI_GENERAL 0x21
#define CSI_CHANNEL 0x22
#define CSI_METHOD 0x23

#define CSI_INTERFACE 0x01
#define CSI_ENDPOINT 0x02
#define CSI_AVDATA 0x80

struct CSIConfig
{
	const U8 *Channels[256];
	const U8 *Methods[256];
	U32 Version;
};

S32 CSI_Parse( struct CSIConfig *csi, U32 number, const U8 *data, U32 size );
S32 CSI_SupportsMethod( const struct CSIConfig *csi, U8 channel, U8 method );
void CSI_Show( const struct CSIConfig *csi );

#endif
