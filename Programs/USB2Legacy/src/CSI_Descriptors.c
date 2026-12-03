
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "ContentSecurity.h"

// --

static U32
CSI_MethodOffset( const U8 *channel )
{
	switch ( channel[3] )
	{
		case CSI_INTERFACE:
		case CSI_ENDPOINT:
			return ( 7 );

		case CSI_AVDATA:
			return ( 9 );
	}

	return ( 0 );
}

// --

static S32
CSI_ChannelLength( const U8 *desc )
{
	U32 start;

	if ( desc[0] < 4 )
	{
		return ( FALSE );
	}

	start = CSI_MethodOffset( desc );

	if ( ( ! start ) || ( desc[0] <= start ) )
	{
		return ( FALSE );
	}

	if ( desc[3] == CSI_AVDATA )
	{
		// Table 5-4 omits a byte after the final ID. Accept zero padding there too.
		return ( ( ( desc[0] - start ) & 1 ) || ( ! desc[desc[0] - 1] ) );
	}

	return ( ! ( ( desc[0] - start ) & 1 ) );
}

// --

static S32
CSI_SameResource( const U8 *first, const U8 *second )
{
	if ( first[3] != second[3] )
	{
		return ( FALSE );
	}

	switch ( first[3] )
	{
		case CSI_INTERFACE:
			return ( ! memcmp( first + 4, second + 4, 3 ) );

		case CSI_ENDPOINT:
			return ( first[4] == second[4] );

		case CSI_AVDATA:
			// The AVFunction and AVData entity both include their alternate setting.
			return ( ! memcmp( first + 4, second + 4, 5 ) );
	}

	return ( FALSE );
}

// --

static S32
CSI_Resources( const struct CSIConfig *csi, U32 number, const U8 *data, U32 size )
{
	const U8 *desc;
	const U8 *channel;
	U8 endpoints[256];
	U32 offset;
	U32 id;
	S32 other_csi;

	memset( endpoints, 0, sizeof( endpoints ) );

	other_csi = FALSE;

	// Descriptor framing was checked by the collection pass.
	for ( offset = 0; offset < size; offset += desc[0] )
	{
		desc = data + offset;

		if ( desc[1] == DSCTYPE_Interface )
		{
			// Alternate settings of the selected interface are mutually exclusive.
			other_csi = ( desc[2] != number ) && ( desc[5] == USBCLASS_Content_Security ) &&
				( ! desc[6] ) && ( ! desc[7] );
		}
		else if ( desc[1] == DSCTYPE_Interface_Association )
		{
			other_csi = FALSE;
		}
		else if ( desc[1] == DSCTYPE_EndPoint )
		{
			endpoints[desc[2]] = TRUE;
		}
		else if ( ( other_csi ) && ( desc[1] == CSI_CHANNEL ) && ( CSI_ChannelLength( desc ) ) )
		{
			for ( id = 1; id < 256; id++ )
			{
				channel = csi->Channels[id];

				if ( ( channel ) && ( ( id == desc[2] ) || ( CSI_SameResource( channel, desc ) ) ) )
				{
					return ( FALSE );
				}
			}
		}
	}

	for ( id = 1; id < 256; id++ )
	{
		channel = csi->Channels[id];

		if ( ! channel )
		{
			continue;
		}

		if ( channel[3] == CSI_ENDPOINT )
		{
			if ( ! endpoints[channel[4]] )
			{
				return ( FALSE );
			}
		}
		else
		{
			for ( offset = 0; offset < size; offset += desc[0] )
			{
				desc = data + offset;

				if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[2] == channel[4] ) && ( desc[3] == channel[5] ) &&
					( ( channel[3] != CSI_AVDATA ) || ( ( desc[5] == USBCLASS_AV_Device ) && ( desc[6] == 1 ) ) ) )
				{
					break;
				}
			}

			if ( offset == size )
			{
				return ( FALSE );
			}
		}
	}

	return ( TRUE );
}

// --

static S32
CSI_BCD( const U8 *version )
{
	return ( ( ( version[0] ) || ( version[1] ) ) && ( ( version[0] & 15 ) <= 9 ) &&
		( ( version[0] >> 4 ) <= 9 ) && ( ( version[1] & 15 ) <= 9 ) && ( ( version[1] >> 4 ) <= 9 ) );
}

// --

static S32
CSI_ChannelMethods( const struct CSIConfig *csi, const U8 *desc )
{
	U8 seen[256];
	U32 offset;
	U32 method;

	memset( seen, 0, sizeof( seen ) );

	for ( offset = CSI_MethodOffset( desc ); offset < desc[0]; offset += 2 )
	{
		method = desc[offset];

		if ( ( ! method ) || ( seen[method] ) || ( ! csi->Methods[method] ) ||
			( ( csi->Version == 0x0200 ) && ( desc[3] != CSI_AVDATA ) && ( desc[offset + 1] ) ) )
		{
			return ( FALSE );
		}

		seen[method] = TRUE;
	}

	return ( TRUE );
}

// --

S32
CSI_Parse( struct CSIConfig *csi, U32 number, U8 alternate, const U8 *data, U32 size )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 channels;
	U32 id;
	S32 selected;
	S32 found;
	S32 endpoint;
	S32 interrupt_in;

	channels = 0;
	selected = FALSE;
	found = FALSE;
	endpoint = FALSE;
	interrupt_in = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			return ( FALSE );
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			if ( length < 9 )
			{
				return ( FALSE );
			}

			selected = ( desc[2] == number ) && ( desc[3] == alternate );
			endpoint = FALSE;

			if ( selected )
			{
				if ( ( found ) || ( desc[5] != USBCLASS_Content_Security ) || ( desc[6] ) || ( desc[7] ) )
				{
					return ( FALSE );
				}

				found = TRUE;
			}

			continue;
		}

		if ( desc[1] == DSCTYPE_Interface_Association )
		{
			selected = FALSE;
		}

		if ( desc[1] == DSCTYPE_EndPoint )
		{
			if ( length < 7 )
			{
				return ( FALSE );
			}

			endpoint = TRUE;

			if ( ( selected ) && ( ( desc[3] & EPATT_Type_Mask ) == EPATT_Type_Interrupt ) &&
				( desc[2] & EPADR_Dir_In ) )
			{
				if ( ( interrupt_in ) || ( ! ( desc[2] & 15 ) ) || ( desc[2] & 0x70 ) )
				{
					return ( FALSE );
				}

				interrupt_in = TRUE;
			}
		}

		if ( ! selected )
		{
			continue;
		}

		switch ( desc[1] )
		{
			case CSI_GENERAL:
				if ( ( endpoint ) || ( length != 4 ) || ( csi->Version ) || ( ! CSI_BCD( desc + 2 ) ) )
				{
					return ( FALSE );
				}

				csi->Version = desc[2] | ( (U32) desc[3] << 8 );
				break;

			case CSI_CHANNEL:
				if ( ( endpoint ) || ( ! CSI_ChannelLength( desc ) ) || ( ! desc[2] ) || ( csi->Channels[desc[2]] ) )
				{
					return ( FALSE );
				}

				for ( id = 1; id < 256; id++ )
				{
					if ( ( csi->Channels[id] ) && ( CSI_SameResource( csi->Channels[id], desc ) ) )
					{
						return ( FALSE );
					}
				}

				csi->Channels[desc[2]] = desc;
				channels++;
				break;

			case CSI_METHOD:
				if ( ( endpoint ) || ( length < 6 ) || ( ! desc[2] ) || ( csi->Methods[desc[2]] ) ||
					( ! CSI_BCD( desc + 4 ) ) )
				{
					return ( FALSE );
				}

				csi->Methods[desc[2]] = desc;
				break;
		}
	}

	if ( ( offset != size ) || ( ! csi->Version ) || ( ! channels ) || ( ( csi->Methods[2] ) && ( ! interrupt_in ) ) )
	{
		return ( FALSE );
	}

	for ( id = 1; id < 256; id++ )
	{
		desc = csi->Channels[id];

		if ( ! desc )
		{
			continue;
		}

		if ( ( desc[3] == CSI_ENDPOINT ) && ( ( ! ( desc[4] & 15 ) ) || ( desc[4] & 0x70 ) ||
			( ( csi->Version == 0x0200 ) && ( ( desc[5] ) || ( desc[6] ) ) ) ) )
		{
			return ( FALSE );
		}

		if ( ! CSI_ChannelMethods( csi, desc ) )
		{
			return ( FALSE );
		}
	}

	return ( CSI_Resources( csi, number, data, size ) );
}

// --

S32
CSI_SupportsMethod( const struct CSIConfig *csi, U8 channel, U8 method )
{
	const U8 *desc;
	U32 offset;

	desc = csi->Channels[channel];

	if ( ! desc )
	{
		return ( FALSE );
	}

	if ( ! method )
	{
		return ( TRUE );
	}

	if ( ! csi->Methods[method] )
	{
		return ( FALSE );
	}

	for ( offset = CSI_MethodOffset( desc ); offset < desc[0]; offset += 2 )
	{
		if ( desc[offset] == method )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

void
CSI_Show( const struct CSIConfig *csi )
{
	const U8 *desc;
	U32 id;
	U32 offset;

	printf( "Content Security %X.%02X\n", (unsigned) ( csi->Version >> 8 ), (unsigned) ( csi->Version & 255 ) );

	for ( id = 1; id < 256; id++ )
	{
		desc = csi->Channels[id];

		if ( ! desc )
		{
			continue;
		}

		printf( "Channel %u, ", (unsigned) id );

		switch ( desc[3] )
		{
			case CSI_INTERFACE:
				printf( "interface %u alternate %u LUN %u", desc[4], desc[5], desc[6] );
				break;

			case CSI_ENDPOINT:
				printf( "endpoint %02X", desc[4] );
				break;

			case CSI_AVDATA:
				printf( "AVControl interface %u alternate %u, entity %u alternate %u",
					desc[4], desc[5], desc[6] | ( (unsigned) desc[7] << 8 ), desc[8] );
				break;
		}

		fputs( ", methods", stdout );

		for ( offset = CSI_MethodOffset( desc ); offset < desc[0]; offset += 2 )
		{
			printf( " %u", desc[offset] );
		}

		putchar( '\n' );
	}

	for ( id = 1; id < 256; id++ )
	{
		desc = csi->Methods[id];

		if ( desc )
		{
			printf( "Method %u version %X.%02X, string index %u\n", (unsigned) id, desc[5], desc[4], desc[3] );
		}
	}
}

// --
