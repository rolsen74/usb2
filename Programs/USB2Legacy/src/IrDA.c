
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
#define IRDA_CLASS_OUT ( REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface )
#define IRDA_DESCRIPTOR_TYPE 0x21
#define IRDA_INFO_MAX 2048
#define IRDA_FRAME_HEADER 2
#define IRDA_FRAME_MAX ( IRDA_FRAME_HEADER + IRDA_INFO_MAX )
#define IRDA_USB_HEADER 1
#define IRDA_USB_PACKET_MAX 64
#define IRDA_MEDIA_BUSY 0x80
#define IRDA_SPEED_MASK 0x0f

enum IrDARequest
{
	IRDA_RECEIVING = 1,
	IRDA_CHECK_MEDIA_BUSY = 3,
	IRDA_SET_RATE_SNIFF = 4,
	IRDA_SET_UNICAST = 5,
	IRDA_GET_DESCRIPTOR = 6
};

struct IrDADescriptor
{
	U8 Length;
	U8 Type;
	U8 Revision[2];
	U8 DataSizes;
	U8 WindowSizes;
	U8 TurnaroundTimes;
	U8 BaudRate[2];
	U8 ExtraBOFs;
	U8 RateSniff;
	U8 MaxUnicast;
};

// --

static S32
GetDescriptor( struct USB2_Register *reg, U16 number, struct IrDADescriptor *desc )
{
	S32 actual;

	actual = Legacy_Control( reg, IRDA_CLASS_IN, IRDA_GET_DESCRIPTOR, 0, number, (U8 *) desc, sizeof( *desc ) );

	if ( ( actual != (S32) sizeof( *desc ) ) || ( desc->Length < sizeof( *desc ) ) || ( desc->Type != IRDA_DESCRIPTOR_TYPE ) )
	{
		fputs( "Could not read the IrDA bridge descriptor.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static void
ShowDescriptor( const struct IrDADescriptor *desc )
{
	printf( "IrDA revision %02X.%02X, data sizes 0x%02X, window sizes 0x%02X, turnaround times 0x%02X\n",
		(unsigned) desc->Revision[1], (unsigned) desc->Revision[0], (unsigned) desc->DataSizes,
		(unsigned) desc->WindowSizes, (unsigned) desc->TurnaroundTimes );

	printf( "Baud rates 0x%02X%02X, extra BOFs 0x%02X, rate sniff %u, unicast addresses %u\n",
		(unsigned) desc->BaudRate[1], (unsigned) desc->BaudRate[0], (unsigned) desc->ExtraBOFs,
		(unsigned) desc->RateSniff, (unsigned) desc->MaxUnicast );
}

// --

static S32
ReadBytes( const char *path, U8 *data, U32 size )
{
	FILE *file;

	S32 length;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( -1 );
	}

	length = fread( data, 1, size, file );

	if ( ferror( file ) )
	{
		length = -1;
	}

	if ( fclose( file ) )
	{
		length = -1;
	}

	return ( length );
}

// --

static S32
SetUnicast( struct USB2_Register *reg, U16 number, U8 limit, const char *path )
{
	U8 addresses[256];
	S32 length;
	S32 index;

	length = 0;

	if ( path )
	{
		length = ReadBytes( path, addresses, (U32) limit + 1 );

		if ( ( length < 0 ) || ( length > limit ) )
		{
			fprintf( stderr, "Supply a readable unicast list with at most %u addresses.\n", (unsigned) limit );

			return ( FALSE );
		}

		for( index = 0; index < length; index++ )
		{
			if ( ( ! addresses[index] ) || ( addresses[index] > 0x7f ) )
			{
				fputs( "Unicast addresses must be in the range 0x01 to 0x7F. Use an empty list to clear the filter.\n", stderr );

				return ( FALSE );
			}
		}
	}

	if ( ! limit )
	{
		// A bridge without address filtering already accepts all valid frames.
		return ( TRUE );
	}

	return ( Legacy_Control( reg, IRDA_CLASS_OUT, IRDA_SET_UNICAST, 0, number,
		length ? addresses : NULL, length ) == length );
}

// --

static U32
ReceiveLimit( const struct IrDADescriptor *desc )
{
	U32 size;
	U8 sizes;

	size = IRDA_INFO_MAX;
	sizes = desc->DataSizes & 0x3f;

	if ( ! sizes )
	{
		return ( 0 );
	}

	// Bit 5 represents 2,048 information bytes. Each lower bit halves the size.
	while( ! ( sizes & 0x20 ) )
	{
		sizes <<= 1;
		size >>= 1;
	}

	return ( IRDA_FRAME_HEADER + size );
}

// --

static S32
Send( struct USB2_EPResource *resource, const char *path, U8 header )
{
	U8 data[IRDA_USB_HEADER + IRDA_FRAME_MAX + 1];
	S32 length;

	length = ReadBytes( path, data + IRDA_USB_HEADER, IRDA_FRAME_MAX + 1 );

	if ( ( length < 0 ) || ( length > IRDA_FRAME_MAX ) ||
		( ( length < IRDA_FRAME_HEADER ) && ( ( length ) || ( ! header ) ) ) )
	{
		fprintf( stderr, "Supply a readable IrLAP frame of %u to %u bytes, or an empty file with a setting change.\n",
			(unsigned) IRDA_FRAME_HEADER, (unsigned) IRDA_FRAME_MAX );

		return ( FALSE );
	}

	data[0] = header;
	resource->IORequests[0]->io_AddZeroPackets = TRUE;
	length += IRDA_USB_HEADER;

	return ( Legacy_BulkTransfer( resource, data, length, FALSE ) == length );
}

// --

static void
ShowStatus( U8 status )
{
	static const U32 rates[] = { 0, 2400, 9600, 19200, 38400, 57600, 115200, 576000, 1152000, 4000000 };

	U8 speed;

	speed = status & IRDA_SPEED_MASK;

	printf( "Inbound status 0x%02X\n", (unsigned) status );

	if ( status & IRDA_MEDIA_BUSY )
	{
		puts( "Infrared traffic detected." );
	}

	if ( ( speed ) && ( speed < sizeof( rates ) / sizeof( rates[0] ) ) )
	{
		printf( "Receive speed %u bit/s\n", (unsigned) rates[speed] );
	}
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path, U32 limit )
{
	FILE *file;

	// Leave room to consume the terminating short packet even at maximum frame size.
	U8 data[IRDA_USB_HEADER + IRDA_FRAME_MAX + IRDA_USB_PACKET_MAX];
	S32 actual;
	U32 written;

	actual = Legacy_BulkTransfer( resource, data, sizeof( data ), TRUE );

	if ( ( actual < IRDA_USB_HEADER ) || ( (U32) actual > IRDA_USB_HEADER + limit ) ||
		( ( actual > IRDA_USB_HEADER ) && ( actual < IRDA_USB_HEADER + IRDA_FRAME_HEADER ) ) )
	{
		return ( FALSE );
	}

	ShowStatus( data[0] );

	if ( actual == IRDA_USB_HEADER )
	{
		return ( TRUE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data + IRDA_USB_HEADER, 1, actual - IRDA_USB_HEADER, file );

	return ( ( fclose( file ) == 0 ) && ( written == (U32) ( actual - IRDA_USB_HEADER ) ) );
}

// --

static S32
TransferFrame( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;
	struct IrDADescriptor desc;

	U32 speed;
	U32 bofs;
	U32 baudRates;
	U32 limit;
	U8 endpoint;
	S32 read;
	S32 result;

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

	if ( ! GetDescriptor( reg, target->Interface.IFC_Num, &desc ) )
	{
		return ( FALSE );
	}

	baudRates = desc.BaudRate[0] | ( (U32) desc.BaudRate[1] << 8 );

	if ( ( speed ) && ( ! ( baudRates & ( 1U << ( speed - 1 ) ) ) ) )
	{
		fputs( "The bridge does not advertise the requested IrDA speed.\n", stderr );

		return ( FALSE );
	}

	limit = ReceiveLimit( &desc );

	if ( ( read ) && ( ! limit ) )
	{
		fputs( "The bridge does not advertise a valid IrLAP data size.\n", stderr );

		return ( FALSE );
	}

	endpoint = read ? target->Inputs[0] : target->Outputs[0];

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, endpoint );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = read ? Receive( resource, argv[1], limit ) : Send( resource, argv[1], ( bofs << 4 ) | speed );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
Legacy_IrDA( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct IrDADescriptor desc;

	U32 sniff;
	U16 number;
	U8 receiving;

	number = target->Interface.IFC_Num;

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "receiving" ) ) )
	{
		if ( ( Legacy_Control( reg, IRDA_CLASS_IN, IRDA_RECEIVING, 0, number, &receiving, 1 ) != 1 ) ||
			( receiving > 1 ) )
		{
			return ( FALSE );
		}

		puts( receiving ? "Receiving a frame." : "Idle." );

		return ( TRUE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "check-busy" ) ) )
	{
		if ( Legacy_Control( reg, IRDA_CLASS_OUT, IRDA_CHECK_MEDIA_BUSY, 0, number, NULL, 0 ) != 0 )
		{
			return ( FALSE );
		}

		puts( "Media check armed. Use receive to read the next indication." );

		return ( TRUE );
	}

	if ( ! argc )
	{
		if ( ! GetDescriptor( reg, number, &desc ) )
		{
			return ( FALSE );
		}

		ShowDescriptor( &desc );

		return ( TRUE );
	}

	if ( ! strcmp( argv[0], "sniff" ) )
	{
		if ( ( argc != 2 ) || ( ! Legacy_Number( argv[1], 1, &sniff ) ) || ( ! GetDescriptor( reg, number, &desc ) ) )
		{
			return ( FALSE );
		}

		if ( desc.RateSniff != 1 )
		{
			fputs( "The bridge does not advertise IrDA rate sniffing.\n", stderr );

			return ( FALSE );
		}

		return ( Legacy_Control( reg, IRDA_CLASS_OUT, IRDA_SET_RATE_SNIFF, sniff, number, NULL, 0 ) == 0 );
	}

	if ( ! strcmp( argv[0], "unicast" ) )
	{
		if ( ( argc > 2 ) || ( ! GetDescriptor( reg, number, &desc ) ) )
		{
			return ( FALSE );
		}

		return ( SetUnicast( reg, number, desc.MaxUnicast, argc == 2 ? argv[1] : NULL ) );
	}

	return ( TransferFrame( reg, target, argc, argv ) );
}

// --
