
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

S32
CSI_Parse( struct CSIConfig *csi, U32 number, const U8 *data, U32 size )
{
	const U8 *desc;
	U32 offset;
	U32 length;
	U32 header;
	U32 channels;
	U32 methods;
	S32 selected;

	channels = 0;
	methods = 0;
	selected = FALSE;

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
			selected = ( length >= 9 ) && ( desc[2] == number ) && ( ! desc[3] ) &&
				( desc[5] == USBCLASS_Content_Security ) && ( ! desc[6] ) && ( ! desc[7] );

			continue;
		}

		if ( ! selected )
		{
			continue;
		}

		switch ( desc[1] )
		{
			case CSI_GENERAL:
			{
				if ( ( length != 4 ) || ( csi->Version ) || ( ( ! desc[2] ) && ( ! desc[3] ) ) )
				{
					return ( FALSE );
				}

				csi->Version = desc[2] | ( (U32) desc[3] << 8 );
				break;
			}

			case CSI_CHANNEL:
			{
				if ( ( length < 4 ) || ( ! desc[2] ) || ( csi->Channels[desc[2]] ) )
				{
					return ( FALSE );
				}

				header = CSI_MethodOffset( desc );

				if ( ( ! header ) || ( length < header + 2 ) || ( ( length - header ) & 1 ) )
				{
					return ( FALSE );
				}

				csi->Channels[desc[2]] = desc;
				channels++;
				break;
			}

			case CSI_METHOD:
			{
				if ( ( length < 6 ) || ( ! desc[2] ) || ( csi->Methods[desc[2]] ) )
				{
					return ( FALSE );
				}

				csi->Methods[desc[2]] = desc;
				methods++;
				break;
			}
		}
	}

	return ( ( offset == size ) && ( csi->Version ) && ( channels ) && ( methods ) );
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
