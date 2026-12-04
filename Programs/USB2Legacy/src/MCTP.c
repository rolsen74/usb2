
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "MCTPOwner.h"

#include <proto/dos.h>

// --

#define MCTP_DMTF_HIGH 0x1a
#define MCTP_DMTF_LOW 0xb4
#define MCTP_PACKET_MIN 5

// --

U32
Legacy_MCTPFrameLength( const U8 *data, S32 legacy )
{
	return ( ( legacy ? 0 : ( data[2] & 31U ) << 8 ) | data[3] );
}

// --

static S32
ValidFrames( const U8 *data, U32 size, S32 legacy )
{
	U32 offset;
	U32 length;
	U8 destination;

	offset = 0;
	destination = 0;

	while ( size - offset >= MCTP_USB_HEADER + MCTP_PACKET_MIN )
	{
		length = Legacy_MCTPFrameLength( data + offset, legacy );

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

S32
Legacy_MCTPValidFrames( const U8 *data, U32 size, S32 spanning, S32 *legacy )
{
	*legacy = FALSE;

	if ( ( ! spanning ) && ( size > MCTP_USB_PACKET ) )
	{
		return ( FALSE );
	}

	if ( ValidFrames( data, size, FALSE ) )
	{
		return ( TRUE );
	}

	// Non-spanning 1.0.1 peers use the same interface codes with byte 2 reserved.
	*legacy = ! spanning;

	return ( ( *legacy ) && ( ValidFrames( data, size, TRUE ) ) );
}

// --

void
Legacy_MCTPFrameHeader( U8 *data, U32 size )
{
	data[0] = MCTP_DMTF_HIGH;
	data[1] = MCTP_DMTF_LOW;
	data[2] = size >> 8;
	data[3] = size;
}

// --

S32
Legacy_MCTPRead( struct USB2_EPResource *resource, U8 **buffer, U64 deadline, S32 spanning )
{
	U8 *grown;
	U64 now;
	U32 chunk;
	U32 used;
	S32 actual;
	S32 discard;
	S32 result;

	chunk = spanning ? MCTP_SPAN_BUFFER : MCTP_USB_PACKET;
	used = 0;
	discard = FALSE;
	result = -1;
	*buffer = NULL;

	do
	{
		now = Legacy_MCTPNow();

		if ( ( ! now ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			break;
		}

		if ( now >= deadline )
		{
			result = ( ( ! used ) && ( ! discard ) ) ? -2 : -1;
			break;
		}

		grown = realloc( *buffer, used + chunk );

		if ( ! grown )
		{
			break;
		}

		*buffer = grown;

		actual = Legacy_BulkTransferIO( resource, grown + used, chunk, TRUE, deadline - now );

		if ( actual < 0 )
		{
			if ( ( ! used ) && ( ! discard ) &&
				( resource->IORequests[0]->io_Error == USB2Err_Host_Timeout ) &&
				( ! resource->IORequests[0]->io_Actual ) )
			{
				result = -2;
			}
			break;
		}

		if ( ! discard )
		{
			used += actual;

			if ( used > MCTP_FILE_LIMIT )
			{
				discard = TRUE;
				used = 0;
			}
		}

		if ( ( ! spanning ) || ( actual != (S32) chunk ) )
		{
			if ( ! discard )
			{
				return ( used );
			}

			break;
		}
	}
	while ( TRUE );

	free( *buffer );

	*buffer = NULL;

	return ( result );
}

// --

S32
Legacy_MCTPWrite( struct USB2_EPResource *resource, U8 *data, U32 size, U32 timeout, S32 spanning )
{
	U64 deadline;
	U64 now;
	U32 offset;
	U32 chunk;
	U32 maximum;
	S32 actual;

	if ( ! spanning )
	{
		return ( Legacy_BulkTransferIO( resource, data, size, FALSE, timeout ) );
	}

	maximum = resource->EndPointMax;

	if ( ( ! maximum ) || ( MCTP_SPAN_BUFFER % maximum ) )
	{
		return ( -1 );
	}

	now = Legacy_MCTPNow();

	if ( ! now )
	{
		return ( -1 );
	}

	deadline = now + timeout;
	offset = 0;

	while ( offset < size )
	{
		chunk = size - offset;

		if ( chunk > MCTP_SPAN_BUFFER )
		{
			chunk = MCTP_SPAN_BUFFER;
		}

		actual = Legacy_BulkTransferIO( resource, data + offset, chunk, FALSE, deadline - now );

		if ( actual != (S32) chunk )
		{
			return ( -1 );
		}

		offset += chunk;

		if ( ( offset == size ) && ( size % maximum ) )
		{
			return ( size );
		}

		now = Legacy_MCTPNow();

		if ( ( ! now ) || ( now >= deadline ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			return ( -1 );
		}
	}

	// The stack emits a ZLP for an explicit zero-length bulk write.
	actual = Legacy_BulkTransferIO( resource, NULL, 0, FALSE, deadline - now );

	return ( actual == 0 ? (S32) size : -1 );
}

// --

S32
Legacy_MCTPSelect( struct USB2_Register *reg, const struct LegacyTarget *target, U8 *previous )
{
	U32 value;

	if ( USB2_Attr_Get( target->Interface.IFC_ID, USB2Tag_Attr_ActiveAlternate, &value, sizeof( value ) ) == sizeof( value ) )
	{
		*previous = value;
	}
	else if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, target->Interface.IFC_Num, previous, 1 ) != 1 )
	{
		return ( FALSE );
	}

	return ( ( *previous == target->Alternate ) || ( USB2_Ifc_SetAlt( reg,
		(struct USB2_Interface *) &target->Interface, target->Alternate ) ) );
}

// --

static S32
Send( struct USB2_EPResource *resource, const char *path, S32 framed, S32 spanning, S32 extended )
{
	FILE *file;

	U8 *data;
	U32 length;
	U32 offset;
	U32 capacity;
	S32 valid;
	S32 legacy;
	S32 actual;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	legacy = ( ! spanning ) && ( ! extended );
	capacity = spanning ? ( framed ? MCTP_FILE_LIMIT : MCTP_MAX_FRAME ) : MCTP_USB_PACKET;
	offset = framed ? 0 : MCTP_USB_HEADER;

	data = malloc( capacity + 1 );

	if ( ! data )
	{
		fclose( file );

		return ( FALSE );
	}

	length = fread( data + offset, 1, capacity + 1 - offset, file );

	valid = ! ferror( file );

	fclose( file );

	if ( ( ! valid ) || ( length + offset > capacity ) )
	{
		goto bailout;
	}

	if ( ! framed )
	{
		if ( ( length < MCTP_PACKET_MIN ) || ( ( legacy ) && ( length + offset > 255 ) ) ||
			( ( data[offset] & 15 ) != 1 ) )
		{
			goto bailout;
		}

		length += offset;
		data[offset] &= 15;

		Legacy_MCTPFrameHeader( data, length );
	}
	else
	{
		if ( ! ValidFrames( data, length, legacy ) )
		{
			goto bailout;
		}

		for ( offset = 0; offset < length; offset += Legacy_MCTPFrameLength( data + offset, legacy ) )
		{
			data[offset + 2] &= legacy ? 0 : 31;
			data[offset + 4] &= 15;
		}
	}

	actual = Legacy_MCTPWrite( resource, data, length, LEGACY_TIMEOUT, spanning );

	if ( resource->IORequests[0]->io_Error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	free( data );

	return ( actual == (S32) length );

bailout:

	free( data );

	return ( FALSE );
}

// --

static S32
Receive( struct USB2_EPResource *resource, const char *path, S32 spanning )
{
	FILE *file;

	U8 *data;
	S32 actual;
	S32 legacy;
	U64 now;
	U32 written;

	now = Legacy_MCTPNow();

	if ( ! now )
	{
		return ( FALSE );
	}

	actual = Legacy_MCTPRead( resource, &data, now + LEGACY_TIMEOUT, spanning );

	if ( resource->IORequests[0]->io_Error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	if ( ( actual <= 0 ) || ( ! Legacy_MCTPValidFrames( data, actual, spanning, &legacy ) ) )
	{
		free( data );

		return ( FALSE );
	}

	file = fopen( path, "wb" );

	if ( ! file )
	{
		free( data );

		return ( FALSE );
	}

	written = fwrite( data, 1, actual, file );

	free( data );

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
		if ( ( target->MCTPSpanning ) ||
			( ( in->EndPointMax == MCTP_USB_PACKET ) && ( out->EndPointMax == MCTP_USB_PACKET ) ) )
		{
			result = Legacy_MCTPControl( in, out, owner, endpoint, mode, selector, target->MCTPSpanning );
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

static S32
RunMCTP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	struct USB2_EPResource *resource;
	enum MCTPControlMode mode;

	U8 endpoint;
	U32 owner;
	U32 target_eid;
	U32 selector;
	S32 read;
	S32 framed;
	S32 extended;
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
	else if ( ! strcmp( argv[0], "recovery-actions" ) )
	{
		mode = MCTP_CONTROL_RECOVERY_ACTIONS;
	}
	else if ( ! strcmp( argv[0], "recover-transport" ) )
	{
		mode = MCTP_CONTROL_RECOVER;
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
	framed = ( ! strcmp( argv[0], "send-frames" ) ) || ( ! strcmp( argv[0], "send-frames-13" ) );
	extended = ( ! strcmp( argv[0], "send-13" ) ) || ( ! strcmp( argv[0], "send-frames-13" ) );

	if ( ( argc != 2 ) || ( ( ! read ) && ( ! framed ) && ( ! extended ) && ( strcmp( argv[0], "send" ) ) ) )
	{
		return ( FALSE );
	}

	endpoint = read ? target->Inputs[0] : target->Outputs[0];

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, endpoint );

	if ( ! resource )
	{
		return ( FALSE );
	}

	result = ( ( target->MCTPSpanning ) || ( resource->EndPointMax == MCTP_USB_PACKET ) ) &&
		( ( read ) ? Receive( resource, argv[1], target->MCTPSpanning ) :
			Send( resource, argv[1], framed, target->MCTPSpanning, extended ) );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
Legacy_MCTP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U8 previous;
	S32 result;

	if ( ! Legacy_MCTPSelect( reg, target, &previous ) )
	{
		return ( FALSE );
	}

	result = ( argc == 1 ) && ( ! strcmp( argv[0], "endpoint" ) ) ?
		Legacy_MCTPEndpoint( reg, target ) : RunMCTP( reg, target, argc, argv );

	if ( ( previous != target->Alternate ) && ( ! USB2_Ifc_SetAlt( reg,
		(struct USB2_Interface *) &target->Interface, previous ) ) )
	{
		result = FALSE;
	}

	return ( result );
}

// --
