
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define IRDA_CLASS_IN ( REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface )
#define IRDA_DESCRIPTOR_SIZE 12
#define IRDA_FRAME_MAX 2048

// --

static S32
Send( struct USB2_EPResource *resource, const char *path, U8 header )
{
	FILE *file;

	U8 data[1 + IRDA_FRAME_MAX + 1];
	U32 length;
	S32 valid;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	length = fread( data + 1, 1, sizeof( data ) - 1, file );
	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( length > IRDA_FRAME_MAX ) ||
		( ( length < 2 ) && ( ( length ) || ( ! header ) ) ) )
	{
		return ( FALSE );
	}

	data[0] = header;
	resource->IORequests[0]->io_AddZeroPackets = TRUE;
	length++;

	return ( Legacy_BulkTransfer( resource, data, length, FALSE ) == (S32) length );
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path )
{
	FILE *file;

	// Leave room for the terminating packet when the frame ends on a packet boundary.
	U8 data[1 + IRDA_FRAME_MAX + 64];
	S32 actual;
	U32 written;

	actual = Legacy_BulkTransfer( resource, data, sizeof( data ), TRUE );

	if ( ( actual < 1 ) || ( actual == 2 ) || ( actual > 1 + IRDA_FRAME_MAX ) )
	{
		return ( FALSE );
	}

	printf( "Inbound status 0x%02X\n", (unsigned) data[0] );

	if ( actual == 1 )
	{
		return ( TRUE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data + 1, 1, actual - 1, file );

	return ( ( fclose( file ) == 0 ) && ( written == (U32) ( actual - 1 ) ) );
}

// --

S32
Legacy_IrDA( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 desc[IRDA_DESCRIPTOR_SIZE];
	U8 endpoint;
	U16 number;
	U32 speed;
	U32 bofs;
	S32 read;
	S32 result;

	number = target->Interface.IFC_Num;

	if ( ! argc )
	{
		if ( ( Legacy_Control( reg, IRDA_CLASS_IN, 6, 0, number, desc, sizeof( desc ) ) != sizeof( desc ) ) ||
			( desc[0] < sizeof( desc ) ) || ( desc[1] != 0x21 ) )
		{
			return ( FALSE );
		}

		printf( "IrDA revision %02X.%02X, data sizes 0x%02X, window sizes 0x%02X, turnaround times 0x%02X\n",
			(unsigned) desc[3], (unsigned) desc[2], (unsigned) desc[4], (unsigned) desc[5], (unsigned) desc[6] );

		printf( "Baud rates 0x%02X%02X, extra BOFs 0x%02X, rate sniff %u, unicast addresses %u\n",
			(unsigned) desc[8], (unsigned) desc[7], (unsigned) desc[9], (unsigned) desc[10], (unsigned) desc[11] );

		return ( TRUE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "receiving" ) ) )
	{
		if ( ( Legacy_Control( reg, IRDA_CLASS_IN, 1, 0, number, desc, 1 ) != 1 ) || ( desc[0] > 1 ) )
		{
			return ( FALSE );
		}

		puts( desc[0] ? "Receiving a frame." : "Idle." );

		return ( TRUE );
	}

	speed = 0;
	bofs = 0;

	read = ! strcmp( argv[0], "receive" );

	if ( ( argc < 2 ) || ( argc > 4 ) ||
		( ( read ) && ( argc != 2 ) ) || ( ( ! read ) && ( strcmp( argv[0], "send" ) ) ) ||
		( ( argc >= 3 ) && ( ! Legacy_Number( argv[2], 9, &speed ) ) ) ||
		( ( argc == 4 ) && ( ! Legacy_Number( argv[3], 8, &bofs ) ) ) )
	{
		return ( FALSE );
	}

	endpoint = read ? target->Inputs[0] : target->Outputs[0];

	resource = Legacy_BulkEndpoint( reg, number, endpoint );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = read ? Receive( resource, argv[1] ) : Send( resource, argv[1], ( bofs << 4 ) | speed );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
