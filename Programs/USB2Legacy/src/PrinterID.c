
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <devices/usb2printer.h>

// --

static S32
KeySpace( U8 byte )
{
	return ( ( byte == ' ' ) || ( ( byte >= '\t' ) && ( byte <= '\r' ) ) );
}

// --

static void
PrintField( const U8 *data, U32 length, const char *label, const char *key, const char *alias )
{
	const U8 *end;
	const U8 *separator;
	const U8 *colon;
	const U8 *keyEnd;

	U32 fieldLength;
	U32 index;
	U8 byte;

	end = data + length;

	while( data < end )
	{
		separator = memchr( data, ';', end - data );

		if ( ! separator )
		{
			separator = end;
		}

		colon = memchr( data, ':', separator - data );

		if ( ( colon ) && ( colon + 1 < separator ) )
		{
			keyEnd = colon;

			while( ( data < keyEnd ) && ( KeySpace( *data ) ) )
			{
				data++;
			}

			while( ( data < keyEnd ) && ( KeySpace( keyEnd[-1] ) ) )
			{
				keyEnd--;
			}

			fieldLength = keyEnd - data;

			if ( ( ( fieldLength == strlen( key ) ) && ( ! memcmp( data, key, fieldLength ) ) ) ||
				( ( fieldLength == strlen( alias ) ) && ( ! memcmp( data, alias, fieldLength ) ) ) )
			{
				printf( "%s: ", label );

				for ( index = 0 ; index < (U32) ( separator - colon - 1 ) ; index++ )
				{
					byte = colon[1 + index];

					if ( ( byte < 32 ) || ( byte >= 127 ) || ( byte == '\\' ) )
					{
						printf( "\\x%02X", (unsigned int) byte );
					}
					else
					{
						putchar( byte );
					}
				}

				putchar( '\n' );

				return;
			}
		}

		data = separator;

		if ( data < end )
		{
			data++;
		}
	}

	printf( "%s: unavailable\n", label );
}

// --

S32
Legacy_PrinterID( const char *unitText )
{
	struct IOStdReq *request;
	struct MsgPort *port;

	U8 id[USB2PRINTER_DEVICE_ID_MAX];
	U32 unit;
	U32 length;
	S32 result;
	S32 error;

	if ( ! Legacy_Number( unitText, LEGACY_LIMIT, &unit ) )
	{
		fputs( "USB2Legacy printer-id: invalid unit.\n", stderr );

		return ( RETURN_WARN );
	}

	port = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! port )
	{
		return ( RETURN_FAIL );
	}

	request = AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *request ), ASOIOR_ReplyPort, port, TAG_END );

	if ( ! request )
	{
		FreeSysObject( ASOT_PORT, port );

		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	error = OpenDevice( "usb2printer.device", unit, (PTR) request, 0 );

	if ( ! error )
	{
		request->io_Command = USB2PRINTER_CMD_GET_DEVICE_ID;
		request->io_Data = id;
		request->io_Length = sizeof( id );

		error = DoIO( (PTR) request );

		length = request->io_Actual;

		if ( ( ! error ) && ( length > 2 ) && ( length <= sizeof( id ) ) )
		{
			PrintField( id + 2, length - 2, "Manufacturer", "MFG", "MANUFACTURER" );

			PrintField( id + 2, length - 2, "Model", "MDL", "MODEL" );

			PrintField( id + 2, length - 2, "Command sets", "CMD", "COMMAND SET" );

			result = RETURN_OK;
		}
		else
		{
			fprintf( stderr, "Unit %lu: IEEE 1284 identification failed (%ld).\n", (unsigned long) unit, (long) error );
		}

		CloseDevice( (PTR) request );
	}
	else
	{
		fprintf( stderr, "Could not open usb2printer.device unit %lu (%ld).\n", (unsigned long) unit, (long) error );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --
