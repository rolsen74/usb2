
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "Vision.h"

// --

#define VISION_STREAM_MAX ( 16U * 1024 * 1024 )

struct VisionStream
{
	U32 Leader;
	U32 Payload;
	U32 Count;
	U32 Final1;
	U32 Final2;
	U32 Trailer;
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
ReadFrame( struct USB2_EPResource *in, const struct VisionStream *layout, U8 *payload, U8 *header, U32 *valid )
{
	U64 block;
	U64 bytes;
	U32 received;
	U32 idx;
	U32 length;
	U32 declared;
	S32 actual;

	actual = Legacy_BulkTransfer( in, header, layout->Leader, TRUE );

	if ( ( actual < 20 ) || ( memcmp( header, "U3VL", 4 ) ) )
	{
		return ( FALSE );
	}

	declared = Legacy_VisionLE( header + 6, 2 );

	if ( ( declared < 20 ) || ( declared > (U32) actual ) )
	{
		return ( FALSE );
	}

	block = Legacy_VisionLE( header + 8, 8 );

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

		actual = Legacy_BulkTransfer( in, payload + received, length, TRUE );

		if ( ( actual < 0 ) || ( ( idx < layout->Count ) && ( (U32) actual != length ) ) )
		{
			return ( FALSE );
		}

		received += actual;
	}

	actual = Legacy_BulkTransfer( in, header, layout->Trailer, TRUE );

	if ( ( actual < 28 ) || ( memcmp( header, "U3VT", 4 ) ) ||
		( Legacy_VisionLE( header + 8, 8 ) != block ) || ( Legacy_VisionLE( header + 16, 2 ) ) )
	{
		return ( FALSE );
	}

	declared = Legacy_VisionLE( header + 6, 2 );

	bytes = Legacy_VisionLE( header + 20, 8 );

	if ( ( declared < 28 ) || ( declared > (U32) actual ) || ( ! bytes ) || ( bytes > received ) )
	{
		return ( FALSE );
	}

	*valid = bytes;

	printf( "Block %llu, %u payload bytes\n", (unsigned long long) block, (unsigned) *valid );

	return ( TRUE );
}

// --

static S32
Capture( struct USB2_EPResource *in, const struct VisionStream *layout, const char *path )
{
	FILE *file;

	U8 *buffer;
	U64 payload_max;
	U32 header_max;
	U32 valid;
	U32 written;
	S32 result;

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

	result = FALSE;

	if ( ReadFrame( in, layout, buffer, buffer + payload_max, &valid ) )
	{
		file = fopen( path, "wb" );

		if ( file )
		{
			written = fwrite( buffer, 1, valid, file );

			result = ( fclose( file ) == 0 ) && ( written == valid );
		}
	}

	free( buffer );

	return ( result );
}

// --

S32
Legacy_VisionStream( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct VisionStream layout;
	struct USB2_EPResource *in;

	S32 result;

	if ( ( argc != 1 ) || ( ! GetLayout( target->Interface.FKT_ID, &layout ) ) )
	{
		return ( FALSE );
	}

	in = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	result = Capture( in, &layout, argv[0] );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
