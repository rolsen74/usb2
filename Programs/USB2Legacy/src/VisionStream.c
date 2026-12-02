
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "Vision.h"

#include <proto/dos.h>
#include <stdint.h>

// --

#define VISION_STREAM_MAX ( 16U * 1024 * 1024 )
#define VISION_STAGE_DIR ".tmp"
#define VISION_STAGE_FILE VISION_STAGE_DIR "/frame.raw"
#define VISION_PAYLOAD_IMAGE 0x0001
#define VISION_PAYLOAD_IMAGE_CHUNK 0x4001
#define VISION_MONO8 0x01080001U
#define VISION_MONO10 0x01100003U
#define VISION_MONO12 0x01100005U
#define VISION_MONO14 0x01100025U
#define VISION_MONO16 0x01100007U
#define VISION_RGB8 0x02180014U
#define VISION_BGR8 0x02180015U
#define VISION_IMAGE_LEADER_SIZE 52

struct VisionStream
{
	U32 Leader;
	U32 Payload;
	U32 Count;
	U32 Final1;
	U32 Final2;
	U32 Trailer;
};

struct VisionFrameMetadata
{
	const char *Name;
	U64 Timestamp;
	U32 PixelFormat;
	U32 Width;
	U32 Height;
	U32 OffsetX;
	U32 OffsetY;
	U32 ActualHeight;
	U32 ChunkLayout;
	U16 PaddingX;
	U16 Type;
	S32 HasTimestamp;
	S32 HasImage;
	S32 HasImageRegion;
	S32 HasCompleteImageLeader;
	S32 HasActualHeight;
	S32 HasChunkLayout;
};

// --

static S32
FindControl( USB2_ID function, struct LegacyTarget *control )
{
	U32 idx;

	for ( idx = 0; ; idx++ )
	{
		memset( control, 0, sizeof( *control ) );

		if ( ! USB2_Ifc_FindTags( USB2Tag_Find_Index, idx, USB2Tag_Find_Copy, &control->Interface, TAG_END ) )
		{
			return ( FALSE );
		}

		if ( ( control->Interface.FKT_ID == function ) &&
			( Legacy_Match( control, USBCLASS_Miscellaneous, 5, 0, FALSE, 0 ) ) &&
			( control->InputCount == 1 ) && ( control->OutputCount == 1 ) )
		{
			return ( TRUE );
		}
	}
}

// --

static S32
ReadLayout( struct USB2_EPResource *in, struct USB2_EPResource *out, struct VisionStream *layout )
{
	struct VisionControl control;

	U8 data[8];
	U64 stream;
	U32 idx;
	U32 values[6];

	Legacy_VisionInit( &control, in, out );

	control.RequestID = 1;

	if ( ( ! Legacy_VisionBootstrap( &control ) ) || ( control.Bootstrap > (U64) -1 - 0x27 ) ||
		( ! Legacy_VisionRead( &control, control.Bootstrap + 0x20, 8, data ) ) )
	{
		return ( FALSE );
	}

	stream = Legacy_VisionLE( data, 8 );

	if ( ( ! stream ) || ( stream > (U64) -1 - 0x2f ) ||
		( ! Legacy_VisionRead( &control, stream + 4, 4, data ) ) || ( ! ( data[0] & 1 ) ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < 6; idx++ )
	{
		if ( ! Legacy_VisionRead( &control, stream + 0x18 + idx * 4, 4, data ) )
		{
			return ( FALSE );
		}

		values[idx] = Legacy_VisionLE( data, 4 );
	}

	layout->Leader = values[0];
	layout->Payload = values[1];
	layout->Count = values[2];
	layout->Final1 = values[3];
	layout->Final2 = values[4];
	layout->Trailer = values[5];

	return ( TRUE );
}

// --

static S32
GetLayout( USB2_ID function, struct VisionStream *layout )
{
	struct LegacyTarget control;
	struct USB2_Register *reg;
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U32 number;
	S32 result;

	if ( ! FindControl( function, &control ) )
	{
		return ( FALSE );
	}

	reg = USB2_Reg_RegisterTags( USB2Tag_Reg_InterfaceID, &control.Interface.IFC_ID,
		USB2Tag_Reg_Title, "USB3 Vision Stream Control", TAG_END );

	if ( ! reg )
	{
		return ( FALSE );
	}

	number = control.Interface.IFC_Num;
	result = FALSE;

	out = Legacy_BulkEndpoint( reg, number, control.Outputs[0] );

	if ( out )
	{
		in = Legacy_BulkEndpoint( reg, number, control.Inputs[0] );

		if ( in )
		{
			result = ReadLayout( in, out, layout );

			USB2_EPRes_Release( in );
		}

		USB2_EPRes_Release( out );
	}

	Legacy_Unregister( reg );

	return ( result );
}

// --

static S32
Interrupted( void )
{
	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		fputs( "Frame capture interrupted.\n", stderr );

		return ( TRUE );
	}

	return ( FALSE );
}

// --

static S32
ReadTransfer( struct USB2_EPResource *in, U8 *data, U32 length )
{
	struct USB2_IORequest *io;

	U32 signals;
	S32 interrupted;
	S32 error;

	interrupted = FALSE;

	if ( Interrupted() )
	{
		return ( -1 );
	}

	io = in->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Length = length;
	io->io_Data = data;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = LEGACY_TIMEOUT;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		signals = Wait( in->MsgPortBit | SIGBREAKF_CTRL_C );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			interrupted = TRUE;

			if ( ! CheckIO( (PTR) io ) )
			{
				AbortIO( (PTR) io );
			}

			break;
		}
	}

	error = WaitIO( (PTR) io );

	io->io_Data = NULL;

	interrupted |= CheckSignal( SIGBREAKF_CTRL_C );

	if ( interrupted )
	{
		fputs( "Frame capture interrupted.\n", stderr );
	}
	else if ( error == USB2Err_Host_Timeout )
	{
		fputs( "Timed out waiting for USB3 Vision stream data.\n", stderr );
	}
	else if ( error == USB2Err_Device_Detached )
	{
		fputs( "USB3 Vision device detached.\n", stderr );
	}
	else if ( error )
	{
		if ( error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( in );
		}

		fprintf( stderr, "USB3 Vision stream read failed (USB error %ld).\n", (long) error );
	}
	else if ( io->io_Actual <= length )
	{
		return ( io->io_Actual );
	}
	else
	{
		fputs( "USB3 Vision stream read exceeded the transfer buffer.\n", stderr );
	}

	return ( -1 );
}

// --

static void
ReadFrameMetadata( struct VisionFrameMetadata *metadata, const U8 *leader, U32 length )
{
	*metadata = (struct VisionFrameMetadata) { 0 };

	metadata->Type = Legacy_VisionLE( leader + 18, 2 );

	switch ( metadata->Type )
	{
		case VISION_PAYLOAD_IMAGE:
			metadata->Name = "image";
			break;
		case VISION_PAYLOAD_IMAGE_CHUNK:
			metadata->Name = "image with chunk data";
			break;
		case 0x4000:
			metadata->Name = "chunk data";
			break;
		case 0x1001:
			metadata->Name = "GenDC container";
			break;
		case 0x1002:
			metadata->Name = "GenDC component data";
			break;
		default:
			return;
	}

	if ( length >= 28 )
	{
		metadata->Timestamp = Legacy_VisionLE( leader + 20, 8 );
		metadata->HasTimestamp = TRUE;
	}

	if ( ( length >= 40 ) && ( ( metadata->Type == VISION_PAYLOAD_IMAGE ) ||
		( metadata->Type == VISION_PAYLOAD_IMAGE_CHUNK ) ) )
	{
		metadata->PixelFormat = Legacy_VisionLE( leader + 28, 4 );
		metadata->Width = Legacy_VisionLE( leader + 32, 4 );
		metadata->Height = Legacy_VisionLE( leader + 36, 4 );
		metadata->HasImage = TRUE;
		metadata->HasCompleteImageLeader = ( length >= VISION_IMAGE_LEADER_SIZE );

		if ( length >= 50 )
		{
			metadata->OffsetX = Legacy_VisionLE( leader + 40, 4 );

			metadata->OffsetY = Legacy_VisionLE( leader + 44, 4 );

			metadata->PaddingX = Legacy_VisionLE( leader + 48, 2 );

			metadata->HasImageRegion = TRUE;
		}
	}
}

// --

static void
ShowFrameMetadata( const struct VisionFrameMetadata *metadata )
{
	static const struct
	{
		U32 Format;
		const char *Name;
	} formats[] =
	{
		{ VISION_MONO8, "Mono8" },
		{ VISION_MONO10, "Mono10" },
		{ VISION_MONO12, "Mono12" },
		{ VISION_MONO14, "Mono14" },
		{ VISION_MONO16, "Mono16" },
		{ 0x01080008, "BayerGR8" },
		{ 0x01080009, "BayerRG8" },
		{ 0x0108000a, "BayerGB8" },
		{ 0x0108000b, "BayerBG8" },
		{ VISION_RGB8, "RGB8" },
		{ VISION_BGR8, "BGR8" }
	};

	U32 idx;

	printf( "  Payload type 0x%04X (%s)", (unsigned) metadata->Type, metadata->Name ? metadata->Name : "unknown" );

	if ( metadata->HasTimestamp )
	{
		printf( ", device timestamp %llu", (unsigned long long) metadata->Timestamp );
	}

	if ( metadata->HasImage )
	{
		printf( ", pixel format 0x%08X", (unsigned) metadata->PixelFormat );

		for ( idx = 0; idx < sizeof( formats ) / sizeof( *formats ); idx++ )
		{
			if ( formats[idx].Format == metadata->PixelFormat )
			{
				printf( " (%s)", formats[idx].Name );

				break;
			}
		}

		printf( ", %u x %u", (unsigned) metadata->Width, (unsigned) metadata->Height );
	}

	if ( metadata->HasImageRegion )
	{
		printf( ", offset %u x %u, X padding %u bytes", (unsigned) metadata->OffsetX,
			(unsigned) metadata->OffsetY, (unsigned) metadata->PaddingX );
	}

	if ( metadata->HasActualHeight )
	{
		printf( ", trailer height %u", (unsigned) metadata->ActualHeight );
	}

	if ( metadata->HasChunkLayout )
	{
		printf( ", chunk layout ID 0x%08X", (unsigned) metadata->ChunkLayout );
	}

	putchar( '\n' );
}

// --

static S32
ReadFrame( struct USB2_EPResource *in, const struct VisionStream *layout, U8 *payload, U8 *header,
	U32 *valid, U64 *block, struct VisionFrameMetadata *metadata )
{
	U64 trailer_block;
	U64 bytes;
	U32 received;
	U32 idx;
	U32 length;
	U32 declared;
	U16 status;
	S32 actual;

	actual = ReadTransfer( in, header, layout->Leader );

	if ( actual < 0 )
	{
		return ( FALSE );
	}

	if ( ( actual < 20 ) || ( memcmp( header, "U3VL", 4 ) ) )
	{
		fputs( "Invalid USB3 Vision block leader.\n", stderr );

		return ( FALSE );
	}

	declared = Legacy_VisionLE( header + 6, 2 );

	if ( ( declared < 20 ) || ( declared > (U32) actual ) )
	{
		fputs( "Invalid USB3 Vision block leader size.\n", stderr );

		return ( FALSE );
	}

	*block = Legacy_VisionLE( header + 8, 8 );

	ReadFrameMetadata( metadata, header, declared );

	received = 0;

	for ( idx = 0; idx < layout->Count + 2; idx++ )
	{
		length = layout->Payload;

		if ( idx >= layout->Count )
		{
			length = idx == layout->Count ? layout->Final1 : layout->Final2;

			if ( ! length )
			{
				continue;
			}
		}

		actual = ReadTransfer( in, payload + received, length );

		if ( actual < 0 )
		{
			return ( FALSE );
		}

		if ( ( idx < layout->Count ) && ( (U32) actual != length ) )
		{
			fputs( "Short USB3 Vision payload transfer.\n", stderr );

			return ( FALSE );
		}

		received += actual;
	}

	actual = ReadTransfer( in, header, layout->Trailer );

	if ( actual < 0 )
	{
		return ( FALSE );
	}

	if ( ( actual < 28 ) || ( memcmp( header, "U3VT", 4 ) ) )
	{
		fputs( "Invalid USB3 Vision block trailer.\n", stderr );

		return ( FALSE );
	}

	trailer_block = Legacy_VisionLE( header + 8, 8 );

	if ( trailer_block != *block )
	{
		fprintf( stderr, "USB3 Vision block ID mismatch, leader %llu, trailer %llu.\n",
			(unsigned long long) *block, (unsigned long long) trailer_block );

		return ( FALSE );
	}

	declared = Legacy_VisionLE( header + 6, 2 );

	if ( ( declared < 28 ) || ( declared > (U32) actual ) )
	{
		fputs( "Invalid USB3 Vision trailer size.\n", stderr );

		return ( FALSE );
	}

	status = Legacy_VisionLE( header + 16, 2 );

	if ( status )
	{
		fprintf( stderr, "USB3 Vision block %llu failed with trailer status 0x%04X.\n",
			(unsigned long long) trailer_block, (unsigned) status );

		return ( FALSE );
	}

	bytes = Legacy_VisionLE( header + 20, 8 );

	if ( ( ! bytes ) || ( bytes > received ) )
	{
		fputs( "Invalid USB3 Vision payload length.\n", stderr );

		return ( FALSE );
	}

	if ( ( declared >= 32 ) && ( ( metadata->Type == VISION_PAYLOAD_IMAGE ) ||
		( metadata->Type == VISION_PAYLOAD_IMAGE_CHUNK ) ) )
	{
		metadata->ActualHeight = Legacy_VisionLE( header + 28, 4 );

		metadata->HasActualHeight = TRUE;
	}

	if ( ( declared >= 36 ) && ( metadata->Type == VISION_PAYLOAD_IMAGE_CHUNK ) )
	{
		metadata->ChunkLayout = Legacy_VisionLE( header + 32, 4 );

		metadata->HasChunkLayout = TRUE;
	}

	*valid = bytes;

	return ( TRUE );
}

// --

static S32
CanSaveImage( const struct VisionFrameMetadata *metadata, U32 length, U32 channels )
{
	U32 pixel_size;

	pixel_size = 0;

	if ( channels == 1 )
	{
		if ( metadata->PixelFormat == VISION_MONO8 )
		{
			pixel_size = 1;
		}
		else if ( ( metadata->PixelFormat == VISION_MONO10 ) ||
			( metadata->PixelFormat == VISION_MONO12 ) || ( metadata->PixelFormat == VISION_MONO14 ) ||
			( metadata->PixelFormat == VISION_MONO16 ) )
		{
			pixel_size = 2;
		}
	}
	else if ( ( channels == 3 ) &&
		( ( metadata->PixelFormat == VISION_RGB8 ) || ( metadata->PixelFormat == VISION_BGR8 ) ) )
	{
		pixel_size = 3;
	}

	return ( ( metadata->Type == VISION_PAYLOAD_IMAGE ) && ( pixel_size ) &&
		( metadata->HasCompleteImageLeader ) && ( ! metadata->PaddingX ) && ( metadata->HasActualHeight ) &&
		( metadata->Width ) && ( metadata->Height ) && ( metadata->ActualHeight == metadata->Height ) &&
		( metadata->Width <= VISION_STREAM_MAX / metadata->Height ) &&
		( ! ( length % pixel_size ) ) && ( metadata->Width * metadata->Height == length / pixel_size ) );
}

// --

static S32
SaveFrame( const char *path, const char *staging, const U8 *payload, U32 length, const struct VisionFrameMetadata *metadata, U32 channels )
{
	FILE *file;

	size_t written;
	U32 max_value;
	S32 closed;

	file = fopen( staging ? staging : path, "wb" );

	if ( file )
	{
		written = 0;
		max_value = 255;

		if ( metadata->PixelFormat == VISION_MONO10 )
		{
			max_value = 1023;
		}
		else if ( metadata->PixelFormat == VISION_MONO12 )
		{
			max_value = 4095;
		}
		else if ( metadata->PixelFormat == VISION_MONO14 )
		{
			max_value = 16383;
		}
		else if ( metadata->PixelFormat == VISION_MONO16 )
		{
			max_value = 65535;
		}

		if ( ( ! channels ) || ( fprintf( file, "P%c\n%lu %lu\n%u\n", channels == 1 ? '5' : '6',
			(unsigned long) metadata->Width, (unsigned long) metadata->Height,
			(unsigned) max_value ) >= 0 ) )
		{
			written = fwrite( payload, 1, length, file );
		}

		closed = fclose( file );

		if ( ( ! closed ) && ( written == length ) )
		{
			if ( ! staging )
			{
				return ( TRUE );
			}

			if ( ! Interrupted() )
			{
				// AmigaDOS Rename refuses to replace an existing output file.
				if ( Rename( staging, path ) )
				{
					return ( TRUE );
				}

				if ( IoErr() == ERROR_OBJECT_EXISTS )
				{
					fprintf( stderr, "Frame file already exists at %s.\n", path );
				}
				else
				{
					fprintf( stderr, "Could not finish saving frame file %s.\n", path );
				}
			}
		}
		else
		{
			fprintf( stderr, "Could not write frame file %s.\n", path );
		}
	}
	else
	{
		fprintf( stderr, "Could not open frame file %s for writing.\n", path );
	}

	if ( ( staging ) && ( ! Delete( staging ) ) && ( IoErr() != ERROR_OBJECT_NOT_FOUND ) )
	{
		fprintf( stderr, "Could not remove staged frame file %s.\n", staging );
	}

	return ( FALSE );
}

// --

static S32
Capture( struct USB2_EPResource *in, const struct VisionStream *layout, const char *path, U32 count, S32 counted, U32 channels )
{
	struct VisionFrameMetadata metadata;

	const char *output;
	char *paths;
	char *name;
	char *directory;
	char *staging;
	BPTR lock;
	size_t capacity;
	U8 *buffer;
	U64 payload_max;
	U64 block;
	U64 expected;
	U32 header_max;
	U32 valid;
	U32 captured;
	U32 sample;
	U32 swap;
	U8 first;
	S32 interrupted;
	S32 cleaned;

	if ( ( layout->Leader < 20 ) || ( layout->Leader > LEGACY_LIMIT ) ||
		( layout->Trailer < 28 ) || ( layout->Trailer > LEGACY_LIMIT ) ||
		( ( layout->Count ) && ( ! layout->Payload ) ) )
	{
		return ( FALSE );
	}

	payload_max = (U64) layout->Payload * layout->Count;

	if ( payload_max > VISION_STREAM_MAX )
	{
		return ( FALSE );
	}

	payload_max += (U64) layout->Final1 + layout->Final2;

	if ( ( ! payload_max ) || ( payload_max > VISION_STREAM_MAX ) )
	{
		return ( FALSE );
	}

	header_max = layout->Leader > layout->Trailer ? layout->Leader : layout->Trailer;

	buffer = malloc( payload_max + header_max );

	if ( ! buffer )
	{
		return ( FALSE );
	}

	paths = NULL;
	name = NULL;
	directory = NULL;
	staging = NULL;
	capacity = 0;
	output = path;
	captured = 0;
	expected = 0;
	interrupted = FALSE;
	cleaned = TRUE;

	if ( ( counted ) || ( channels ) )
	{
		capacity = strlen( path );

		if ( capacity <= SIZE_MAX / 3 - sizeof( VISION_STAGE_FILE ) )
		{
			capacity += sizeof( VISION_STAGE_FILE );

			paths = malloc( 3 * capacity );
		}

		if ( ! paths )
		{
			free( buffer );

			return ( FALSE );
		}

		directory = paths + capacity;
		staging = directory + capacity;

		if ( counted )
		{
			name = paths;
			output = name;
		}

		snprintf( directory, capacity, "%s" VISION_STAGE_DIR, path );

		snprintf( staging, capacity, "%s" VISION_STAGE_FILE, path );

		lock = CreateDir( directory );

		if ( ! lock )
		{
			fprintf( stderr, "Could not create frame staging directory %s.\n", directory );

			free( paths );

			free( buffer );

			return ( FALSE );
		}

		UnLock( lock );
	}

	while ( captured < count )
	{
		if ( ! ReadFrame( in, layout, buffer, buffer + payload_max, &valid, &block, &metadata ) )
		{
			break;
		}

		if ( ( captured ) && ( block != expected ) )
		{
			fprintf( stderr, "USB3 Vision block discontinuity, expected %llu, received %llu.\n",
				(unsigned long long) expected, (unsigned long long) block );
		}

		if ( name )
		{
			snprintf( name, capacity, "%s-%05u.raw", path, (unsigned) captured + 1 );
		}

		if ( ( channels ) && ( ! CanSaveImage( &metadata, valid, channels ) ) )
		{
			fprintf( stderr, "%s output requires a complete %s image with unpadded rows.\n",
				channels == 1 ? "PGM" : "PPM", channels == 1 ? "Mono8, unpacked Mono10, Mono12, Mono14, or Mono16" : "RGB8 or BGR8" );

			break;
		}

		swap = 0;

		if ( ( channels == 1 ) &&
			( ( metadata.PixelFormat == VISION_MONO10 ) || ( metadata.PixelFormat == VISION_MONO12 ) ||
			  ( metadata.PixelFormat == VISION_MONO14 ) || ( metadata.PixelFormat == VISION_MONO16 ) ) )
		{
			// Convert little-endian USB3 Vision samples to PGM byte order.
			swap = 1;
		}
		else if ( ( channels == 3 ) && ( metadata.PixelFormat == VISION_BGR8 ) )
		{
			swap = 2;
		}

		if ( swap )
		{
			for ( sample = 0; sample < valid; sample += swap + 1 )
			{
				if ( ( metadata.PixelFormat == VISION_MONO10 ) && ( buffer[sample + 1] & 0xfc ) )
				{
					fputs( "Mono10 sample has nonzero upper padding bits.\n", stderr );

					break;
				}

				if ( ( metadata.PixelFormat == VISION_MONO12 ) && ( buffer[sample + 1] & 0xf0 ) )
				{
					fputs( "Mono12 sample has nonzero upper padding bits.\n", stderr );

					break;
				}

				if ( ( metadata.PixelFormat == VISION_MONO14 ) && ( buffer[sample + 1] & 0xc0 ) )
				{
					fputs( "Mono14 sample has nonzero upper padding bits.\n", stderr );

					break;
				}

				first = buffer[sample];
				buffer[sample] = buffer[sample + swap];
				buffer[sample + swap] = first;
			}

			if ( sample != valid )
			{
				break;
			}
		}

		if ( ( Interrupted() ) || ( ! SaveFrame( output, staging, buffer, valid, &metadata, channels ) ) )
		{
			break;
		}

		printf( "Block %llu, %u payload bytes\n", (unsigned long long) block, (unsigned) valid );

		ShowFrameMetadata( &metadata );

		expected = block + 1;
		captured++;

		interrupted = Interrupted();

		if ( interrupted )
		{
			break;
		}
	}

	if ( ( directory ) && ( ! Delete( directory ) ) )
	{
		fprintf( stderr, "Could not remove frame staging directory %s.\n", directory );

		cleaned = FALSE;
	}

	free( paths );

	free( buffer );

	if ( counted )
	{
		printf( "Captured %u of %u frames.\n", (unsigned) captured, (unsigned) count );
	}

	return ( ( captured == count ) && ( ! interrupted ) && ( cleaned ) );
}

// --

S32
Legacy_VisionStream( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct VisionStream layout;
	struct USB2_EPResource *in;

	const char *path;
	U32 count;
	U32 channels;
	S32 counted;
	S32 result;

	count = 1;

	counted = ( argc == 3 ) && ( ! strcmp( argv[0], "--count" ) );
	channels = 0;

	if ( ( argc == 2 ) && ( argv[1][0] ) )
	{
		if ( ! strcmp( argv[0], "--pgm" ) )
		{
			channels = 1;
		}
		else if ( ! strcmp( argv[0], "--ppm" ) )
		{
			channels = 3;
		}
	}

	if ( counted )
	{
		if ( ( ! Legacy_Number( argv[1], LEGACY_LIMIT, &count ) ) || ( ! count ) || ( ! argv[2][0] ) )
		{
			fputs( "Specify a frame count from 1 to 65535 and an output prefix.\n", stderr );

			return ( FALSE );
		}

		path = argv[2];
	}
	else if ( channels )
	{
		path = argv[1];
	}
	else if ( argc == 1 )
	{
		path = argv[0];
	}
	else
	{
		return ( FALSE );
	}

	if ( ! GetLayout( target->Interface.FKT_ID, &layout ) )
	{
		fputs( "Could not read the configured USB3 Vision stream layout.\n", stderr );

		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	result = Capture( in, &layout, path, count, counted, channels );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
