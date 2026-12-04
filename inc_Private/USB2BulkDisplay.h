/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef USB2_BULK_DISPLAY_DESCRIPTORS_H
#define USB2_BULK_DISPLAY_DESCRIPTORS_H

#define USB2_BDP_DESC 0x21
#define USB2_BDP_NOTIFICATION_SIZE 64U

static inline S32
USB2_BDPInterface( const U8 *data, U32 length )
{
	return ( ( length >= 9 ) && ( data[1] == DSCTYPE_Interface ) &&
		( data[5] == USBCLASS_Bulk_Display ) && ( ! data[6] ) && ( ! data[7] ) );
}

static inline S32
USB2_BDPHasInterface( const U8 *data, U32 length )
{
	U32 size;

	while ( length >= 2 )
	{
		size = data[0];

		if ( ( size < 2 ) || ( size > length ) )
		{
			break;
		}

		if ( USB2_BDPInterface( data, size ) )
		{
			return ( TRUE );
		}

		data += size;
		length -= size;
	}

	return ( FALSE );
}

static inline S32
USB2_BDPVersion( const U8 *descriptor )
{
	return ( ( descriptor[2] >> 4 <= 9 ) && ( ( descriptor[2] & 15 ) <= 9 ) &&
		( descriptor[3] >> 4 <= 9 ) && ( ( descriptor[3] & 15 ) <= 9 ) && ( descriptor[3] ) );
}

static inline S32
USB2_BDPEndpoint( const U8 *descriptor, U32 available, U32 speed )
{
	const U8 *companion;

	U32 packet;

	if ( ( available < 7 ) || ( descriptor[0] != 7 ) || ( ! ( descriptor[2] & 15 ) ) ||
		( descriptor[2] & 0x70 ) || ( speed < USBSPEED_High ) )
	{
		return ( FALSE );
	}

	packet = descriptor[4] | ( (U32) descriptor[5] << 8 );

	companion = descriptor + 7;

	if ( ( speed >= USBSPEED_Super ) && ( ( available < 13 ) ||
		( companion[0] != 6 ) || ( companion[1] != 0x30 ) ) )
	{
		return ( FALSE );
	}

	if ( descriptor[2] & EPADR_Dir_In )
	{
		return ( ( descriptor[3] == EPATT_Type_Interrupt ) &&
			( packet == USB2_BDP_NOTIFICATION_SIZE ) && ( descriptor[6] == 1 ) &&
			( ( speed < USBSPEED_Super ) || ( ( ! companion[2] ) && ( ! companion[3] ) &&
				( companion[4] ) && ( companion[4] <= USB2_BDP_NOTIFICATION_SIZE ) && ( ! companion[5] ) ) ) );
	}

	if ( descriptor[3] != EPATT_Type_Bulk )
	{
		return ( FALSE );
	}

	if ( speed == USBSPEED_High )
	{
		return ( ( packet == 512 ) && ( ! descriptor[6] ) );
	}

	return ( ( packet == 1024 ) && ( companion[2] == 15 ) &&
		( ! companion[3] ) && ( ! companion[4] ) && ( ! companion[5] ) );
}

#endif
