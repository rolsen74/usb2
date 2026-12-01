
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "MCTP.h"

// --

#define MCTP_DMTF_HIGH 0x1a
#define MCTP_DMTF_LOW 0xb4
#define MCTP_PACKET_MIN 5
#define MCTP_MAX_FRAME 255

// --

S32
Legacy_MCTPValidFrames( const U8 *data, U32 size )
{
	U32 offset;
	U32 length;
	U8 destination;

	offset = 0;
	destination = 0;

	if ( size > MCTP_USB_PACKET )
	{
		return ( FALSE );
	}

	while ( size - offset >= MCTP_USB_HEADER + MCTP_PACKET_MIN )
	{
		length = data[offset + 3];

		if ( ( data[offset] != MCTP_DMTF_HIGH ) || ( data[offset + 1] != MCTP_DMTF_LOW ) ||
			( length < MCTP_USB_HEADER + MCTP_PACKET_MIN ) || ( length > size - offset ) ||
			( ( data[offset + 4] & 15 ) != 1 ) )
		{
			return ( FALSE );
		}

		if ( ! offset )
		{
			destination = data[offset + 5];
		}
		else if ( destination != data[offset + 5] )
		{
			return ( FALSE );
		}

		offset += length;
	}

	return ( ( offset ) && ( offset == size ) );
}

// --

void
Legacy_MCTPFrameHeader( U8 *data, U8 size )
{
	data[0] = MCTP_DMTF_HIGH;
	data[1] = MCTP_DMTF_LOW;
	data[2] = 0;
	data[3] = size;
}

// --

static S32
Send( struct USB2_EPResource *resource, const char *path, S32 framed )
{
	FILE *file;

	U8 data[MCTP_USB_PACKET + 1];
	U32 length;
	U32 offset;
	S32 valid;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	offset = framed ? 0 : MCTP_USB_HEADER;

	length = fread( data + offset, 1, framed ? sizeof( data ) : MCTP_MAX_FRAME + 1 - offset, file );

	valid = ! ferror( file );

	fclose( file );

	if ( ! valid )
	{
		return ( FALSE );
	}

	if ( ! framed )
	{
		if ( ( length < MCTP_PACKET_MIN ) || ( length > MCTP_MAX_FRAME - offset ) || ( ( data[offset] & 15 ) != 1 ) )
		{
			return ( FALSE );
		}

		length += offset;
		data[offset] &= 15;

		Legacy_MCTPFrameHeader( data, length );
	}
	else
	{
		if ( ! Legacy_MCTPValidFrames( data, length ) )
		{
			return ( FALSE );
		}

		for ( offset = 0; offset < length; offset += data[offset + 3] )
		{
			data[offset + 2] = 0;
			data[offset + 4] &= 15;
		}
	}

	return ( Legacy_BulkTransfer( resource, data, length, FALSE ) == (S32) length );
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path )
{
	FILE *file;

	U8 data[MCTP_USB_PACKET];
	S32 actual;
	U32 written;

	actual = Legacy_BulkTransfer( resource, data, sizeof( data ), TRUE );

	if ( ( actual <= 0 ) || ( ! Legacy_MCTPValidFrames( data, actual ) ) )
	{
		return ( FALSE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, actual, file );

	return ( ( fclose( file ) == 0 ) && ( written == (U32) actual ) );
}

// --

static S32
Control( struct USB2_Register *reg, const struct LegacyTarget *target, U8 owner, U8 endpoint,
	enum MCTPControlMode mode, U8 selector )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	S32 result;

	in = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	out = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, target->Outputs[0] );

	result = FALSE;

	if ( out )
	{
		if ( ( in->EndPointMax == MCTP_USB_PACKET ) && ( out->EndPointMax == MCTP_USB_PACKET ) )
		{
			result = Legacy_MCTPControl( in, out, owner, endpoint, mode, selector );
		}

		if ( out->IORequests[0]->io_Error == USB2Err_Host_Stall )
		{
			USB2_EPRes_Destall( out );
		}

		USB2_EPRes_Release( out );
	}

	if ( in->IORequests[0]->io_Error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( in );
	}

	USB2_EPRes_Release( in );

	return ( result );
}

// --

S32
Legacy_MCTP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;
	enum MCTPControlMode mode;

	U8 endpoint;
	U32 owner;
	U32 target_eid;
	U32 selector;
	S32 read;
	S32 framed;
	S32 discover;
	S32 needs_eid;
	S32 result;

	if ( ( argc < 2 ) || ( argc > 4 ) )
	{
		return ( FALSE );
	}

	discover = ! strcmp( argv[0], "discover" );

	mode = MCTP_CONTROL_EID;
	selector = MCTP_BASE_VERSION;

	if ( ! strcmp( argv[0], "get-uuid" ) )
	{
		mode = MCTP_CONTROL_UUID;
	}
	else if ( ! strcmp( argv[0], "get-network-id" ) )
	{
		mode = MCTP_CONTROL_NETWORK_ID;
	}
	else if ( ! strcmp( argv[0], "get-types" ) )
	{
		mode = MCTP_CONTROL_TYPES;
	}
	else if ( ! strcmp( argv[0], "get-version" ) )
	{
		mode = MCTP_CONTROL_VERSION;

		if ( argc == 4 )
		{
			if ( ( ! Legacy_Number( argv[3], MCTP_BASE_VERSION, &selector ) ) ||
				( ( selector > MCTP_VERSION_TYPE_MAX ) && ( selector != MCTP_BASE_VERSION ) ) )
			{
				fputs( "MCTP version type must be 0x00 through 0x7D or 0xFF.\n", stderr );

				return ( FALSE );
			}

			argc--;
		}
	}
	else if ( ! strcmp( argv[0], "get-rate-limit" ) )
	{
		mode = MCTP_CONTROL_RATE_LIMIT;
	}
	else if ( ! strcmp( argv[0], "get-vendor-support" ) )
	{
		mode = MCTP_CONTROL_VENDOR_SUPPORT;
	}
	else if ( ! strcmp( argv[0], "get-routing-table" ) )
	{
		mode = MCTP_CONTROL_ROUTING_TABLE;
		selector = 0;

		if ( argc == 4 )
		{
			if ( ! Legacy_Number( argv[3], 0xfe, &selector ) )
			{
				fputs( "MCTP routing table handle must be 0x00 through 0xFE.\n", stderr );

				return ( FALSE );
			}

			argc--;
		}
	}

	needs_eid = ( discover ) || ( mode != MCTP_CONTROL_EID );

	if ( ( needs_eid ) || ( ! strcmp( argv[0], "get-eid" ) ) )
	{
		target_eid = 0;

		if ( ( argc != ( needs_eid ? 3 : 2 ) ) ||
			( ! Legacy_Number( argv[1], MCTP_EID_MAX, &owner ) ) || ( owner < MCTP_EID_MIN ) )
		{
			return ( FALSE );
		}

		if ( ( needs_eid ) && ( ( ! Legacy_Number( argv[2], MCTP_EID_MAX, &target_eid ) ) ||
			( target_eid < MCTP_EID_MIN ) || ( target_eid == owner ) ) )
		{
			return ( FALSE );
		}

		return ( Control( reg, target, owner, target_eid, mode, selector ) );
	}

	read = ! strcmp( argv[0], "receive" );
	framed = ! strcmp( argv[0], "send-frames" );

	if ( ( argc != 2 ) || ( ( ! read ) && ( ! framed ) && ( strcmp( argv[0], "send" ) ) ) )
	{
		return ( FALSE );
	}

	endpoint = read ? target->Inputs[0] : target->Outputs[0];

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, endpoint );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = ( resource->EndPointMax == MCTP_USB_PACKET ) &&
		( ( read ) ? Receive( resource, argv[1] ) : Send( resource, argv[1], framed ) );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
