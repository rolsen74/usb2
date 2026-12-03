
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Healthcare.h"

// --

static const U8 preamble_signature[16] = "PhdcQoSSignature";

// --

S32
PHDC_ValidQoS( const struct PHDCEndpoint *pipe, U32 qos )
{
	return ( ( qos ) && ( ! ( qos & ( qos - 1 ) ) ) && ( ! ( qos & ~PHDC_BULK_QOS ) ) &&
		( ( pipe->QoSVersion != PHDC_QOS_VERSION ) || ( pipe->QoS & qos ) ) );
}

// --

S32
PHDC_LoadFile( const char *path, U8 *data, U32 limit )
{
	FILE *file;

	U32 size;
	S32 failed;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( -1 );
	}

	size = fread( data, 1, limit + 1, file );

	failed = ferror( file );

	fclose( file );

	return ( ( ( ! failed ) && ( size <= limit ) ) ? (S32) size : -1 );
}

// --

S32
PHDC_SaveFile( const char *path, const U8 *data, U32 length )
{
	FILE *file;

	U32 written;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, length, file );

	return ( ( fclose( file ) == 0 ) && ( written == length ) );
}

// --

static S32
ClearHalt( struct USB2_EPResource *resource )
{
	if ( ! USB2_EPRes_Destall( resource ) )
	{
		fputs( "PHDC: could not clear the bulk endpoint halt.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
PHDC_ResetGroup( struct USB2_Register *reg, const struct PHDCEndpoint *pipe,
	struct USB2_EPResource *resource, U8 *data )
{
	struct USB2_IORequest *io;

	S32 halted;
	S32 read;
	U32 size;

	io = resource->IORequests[0];

	if ( ( io->io_Error == USB2Err_Device_Detached ) || ( io->io_Error == USB2Err_Stack_EndPointNotFound ) )
	{
		return ( FALSE );
	}

	if ( io->io_Error != USB2Err_Host_Stall )
	{
		halted = Legacy_Control( reg, REQTYPE_Write | REQTYPE_Standard | REQTYPE_EndPoint,
			REQCODE_Set_Feature, USBFEATURE_EndPoint_Halt, pipe->Address, NULL, 0 );

		if ( halted )
		{
			fputs( "PHDC: could not halt the bulk endpoint.\n", stderr );

			return ( FALSE );
		}

		// Let xHCI observe the STALL before clearing the endpoint halt.
		read = ( pipe->Address & EPADR_Dir_In ) != 0;
		size = read ? resource->EndPointMax : 0;
		io->io_AddZeroPackets = FALSE;

		Legacy_BulkTransferIO( resource, read ? data : NULL, size, read, LEGACY_TIMEOUT );

		if ( io->io_Error != USB2Err_Host_Stall )
		{
			fputs( "PHDC: bulk endpoint did not report the expected stall.\n", stderr );

			ClearHalt( resource );

			return ( FALSE );
		}
	}

	return ( ClearHalt( resource ) );
}

// --

S32
PHDC_ValidPreamble( const struct PHDCEndpoint *pipe, const U8 *data, S32 actual, U32 packet )
{
	return ( ( actual >= PHDC_PREAMBLE_HEADER ) && ( (U32) actual < packet ) &&
		( ! memcmp( data, preamble_signature, sizeof( preamble_signature ) ) ) &&
		( data[16] ) && ( data[17] == PHDC_QOS_VERSION ) && ( PHDC_ValidQoS( pipe, data[18] ) ) &&
		( actual == PHDC_PREAMBLE_HEADER + data[19] ) );
}

// --

void
PHDC_BuildPreamble( U8 *data, U8 count, U8 qos, U8 opaque )
{
	memcpy( data, preamble_signature, sizeof( preamble_signature ) );

	data[16] = count;
	data[17] = PHDC_QOS_VERSION;
	data[18] = qos;
	data[19] = opaque;
}

// --

S32
PHDC_SendGroup( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, int argc, char **argv )
{
	struct USB2_EPResource *resource;

	U8 *data;
	U32 qos;
	U32 packet;
	U32 opaque_limit;
	U32 count;
	U32 index;
	S32 opaque;
	S32 size;
	S32 result;

	count = argc - 2;

	if ( ( ! count ) || ( count > PHDC_MAX_GROUP ) ||
		( ! Legacy_Number( argv[0], PHDC_BULK_QOS, &qos ) ) || ( ! PHDC_ValidQoS( pipe, qos ) ) )
	{
		return ( FALSE );
	}

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, pipe->Address );

	if ( ! resource )
	{
		return ( FALSE );
	}

	packet = resource->EndPointMax;
	data = NULL;
	result = FALSE;

	if ( packet <= PHDC_PREAMBLE_HEADER )
	{
		goto bailout;
	}

	data = malloc( LEGACY_LIMIT + 1 );

	if ( ! data )
	{
		goto bailout;
	}

	// Catch inaccessible or oversized input files before announcing a group.
	for ( index = 0; index < count; index++ )
	{
		if ( PHDC_LoadFile( argv[index + 2], data, LEGACY_LIMIT ) <= 0 )
		{
			goto bailout;
		}
	}

	opaque_limit = packet - PHDC_PREAMBLE_HEADER - 1;

	if ( opaque_limit > 255 )
	{
		opaque_limit = 255;
	}

	opaque = strcmp( argv[1], "-" ) ? PHDC_LoadFile( argv[1], data + PHDC_PREAMBLE_HEADER, opaque_limit ) : 0;

	if ( opaque < 0 )
	{
		goto bailout;
	}

	PHDC_BuildPreamble( data, count, qos, opaque );

	size = PHDC_PREAMBLE_HEADER + opaque;

	if ( Legacy_BulkTransferIO( resource, data, size, FALSE, LEGACY_TIMEOUT ) != size )
	{
		PHDC_ResetGroup( reg, pipe, resource, data );

		goto bailout;
	}

	resource->IORequests[0]->io_AddZeroPackets = TRUE;

	for ( index = 0; index < count; index++ )
	{
		size = PHDC_LoadFile( argv[index + 2], data, LEGACY_LIMIT );

		if ( ( size <= 0 ) || ( Legacy_BulkTransferIO( resource, data, size, FALSE, LEGACY_TIMEOUT ) != size ) )
		{
			PHDC_ResetGroup( reg, pipe, resource, data );

			goto bailout;
		}
	}

	result = TRUE;

bailout:
	free( data );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
PHDC_ReceiveGroup( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *prefix, int argc, char **argv )
{
	struct USB2_EPResource *resource;
	struct USB2_IORequest *io;

	U8 *data;
	char *path;
	size_t path_size;
	U16 lengths[PHDC_MAX_GROUP];
	U32 request_size;
	U32 packet;
	U32 count;
	U32 index;
	S32 actual;
	S32 result;
	S32 zlp;

	zlp = ( argc > 0 ) && ( ! strcmp( argv[0], "zlp" ) );

	if ( zlp )
	{
		argc--;
		argv++;

		if ( ! argc )
		{
			return ( FALSE );
		}
	}

	if ( argc > PHDC_MAX_GROUP )
	{
		return ( FALSE );
	}

	for ( index = 0; index < (U32) argc; index++ )
	{
		if ( ( ! Legacy_Number( argv[index], limit, &request_size ) ) || ( ! request_size ) )
		{
			return ( FALSE );
		}

		lengths[index] = request_size;
	}

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, pipe->Address );

	if ( ! resource )
	{
		return ( FALSE );
	}

	packet = resource->EndPointMax;
	data = NULL;
	path = NULL;
	result = FALSE;

	if ( packet <= PHDC_PREAMBLE_HEADER )
	{
		goto bailout;
	}

	// Leave room for a short packet or ZLP after an exact-limit transfer.
	data = malloc( limit + packet );

	path_size = strlen( prefix ) + sizeof( ".metadata" );

	path = malloc( path_size );

	if ( ( ! data ) || ( ! path ) )
	{
		goto bailout;
	}

	io = resource->IORequests[0];

	actual = Legacy_BulkTransferIO( resource, data, packet, TRUE, LEGACY_TIMEOUT );

	if ( actual < 0 )
	{
		if ( ( io->io_Error != USB2Err_Host_Timeout ) || ( io->io_Actual ) )
		{
			PHDC_ResetGroup( reg, pipe, resource, data );
		}

		goto bailout;
	}

	if ( ! PHDC_ValidPreamble( pipe, data, actual, packet ) )
	{
		fputs( "PHDC: invalid metadata preamble.\n", stderr );

		PHDC_ResetGroup( reg, pipe, resource, data );

		goto bailout;
	}

	count = data[16];

	if ( ( argc ) && ( (U32) argc != count ) )
	{
		fputs( "PHDC: preamble transfer count does not match the supplied lengths.\n", stderr );

		PHDC_ResetGroup( reg, pipe, resource, data );

		goto bailout;
	}

	printf( "PHDC QoS 0x%02X, %u transfers\n", (unsigned) data[18], (unsigned) count );

	snprintf( path, path_size, "%s.metadata", prefix );

	if ( ! PHDC_SaveFile( path, data + PHDC_PREAMBLE_HEADER, data[19] ) )
	{
		PHDC_ResetGroup( reg, pipe, resource, data );

		goto bailout;
	}

	for ( index = 1; index <= count; index++ )
	{
		request_size = argc ? lengths[index - 1] + ( zlp ? packet : 0 ) : limit + packet;

		actual = Legacy_BulkTransferIO( resource, data, request_size, TRUE, LEGACY_TIMEOUT );

		if ( ( actual < 0 ) || ( (U32) actual > limit ) || ( ( argc ) && ( (U32) actual != lengths[index - 1] ) ) )
		{
			PHDC_ResetGroup( reg, pipe, resource, data );

			goto bailout;
		}

		snprintf( path, path_size, "%s.%03u", prefix, (unsigned) index );

		if ( ! PHDC_SaveFile( path, data, actual ) )
		{
			if ( index < count )
			{
				PHDC_ResetGroup( reg, pipe, resource, data );
			}

			goto bailout;
		}
	}

	result = TRUE;

bailout:
	free( path );

	free( data );

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
PHDC_RawBulk( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *path, S32 read )
{
	struct USB2_EPResource *resource;

	U8 *data;
	U32 request_size;
	S32 actual;
	S32 result;

	resource = Legacy_BulkEndpoint( reg, target->Interface.IFC_Num, pipe->Address );

	if ( ! resource )
	{
		return ( FALSE );
	}

	request_size = limit + ( ! read );
	result = FALSE;

	data = malloc( request_size );

	if ( data )
	{
		if ( read )
		{
			actual = Legacy_BulkTransferIO( resource, data, request_size, TRUE, LEGACY_TIMEOUT );

			if ( ( actual >= 0 ) && ( (U32) actual <= limit ) )
			{
				result = PHDC_SaveFile( path, data, actual );
			}
		}
		else
		{
			actual = PHDC_LoadFile( path, data, limit );

			if ( actual > 0 )
			{
				result = Legacy_BulkTransferIO( resource, data, actual, FALSE, LEGACY_TIMEOUT ) == actual;
			}
		}

		if ( resource->IORequests[0]->io_Error == USB2Err_Host_Stall )
		{
			ClearHalt( resource );
		}

		free( data );
	}

	USB2_EPRes_Release( resource );

	return ( result );
}

// --

S32
PHDC_ReadInterrupt( struct USB2_Register *reg, const struct LegacyTarget *target,
	const struct PHDCEndpoint *pipe, U32 limit, const char *path )
{
	struct USB2_EPResource *resource;

	U8 *data;
	U32 packet;
	S32 actual;
	S32 result;

	resource = USB2_EPRes_ObtainTags( reg, USB2Tag_EPRes_InterfaceNr, target->Interface.IFC_Num,
		USB2Tag_EPRes_EndPointNr, pipe->Address, USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, TAG_END );

	if ( ! resource )
	{
		return ( FALSE );
	}

	packet = resource->EndPointMax;
	result = FALSE;

	data = packet ? malloc( packet ) : NULL;

	if ( data )
	{
		actual = Legacy_InterruptRead( resource, data, packet );

		if ( ( actual >= 0 ) && ( (U32) actual <= limit ) )
		{
			result = PHDC_SaveFile( path, data, actual );
		}

		free( data );
	}

	USB2_EPRes_Release( resource );

	return ( result );
}

// --
