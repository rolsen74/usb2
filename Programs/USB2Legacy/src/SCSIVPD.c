
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <devices/scsidisk.h>

// --

#define VPD_INITIAL 255U
#define VPD_LIMIT 1024U
#define VPD_HEADER 4U
#define VPD_SUPPORTED 0x00
#define VPD_BLOCK_LIMITS_MIN 12U
#define VPD_BLOCK_CHARACTERISTICS_LENGTH 60U
#define SCSI_CACHING_LEGACY_LENGTH 10U
#define SCSI_CACHING_LENGTH 18U

enum VPDResult
{
	VPD_FAILED,
	VPD_OK,
	VPD_UNAVAILABLE
};

// --

static S32
UnsupportedPage( const struct SCSICmd *scsi )
{
	const U8 *sense;

	U8 key;
	U8 asc;
	U8 ascq;

	sense = scsi->scsi_SenseData;

	if ( ( scsi->scsi_Status != 2 ) || ( scsi->scsi_SenseActual < 8 ) ||
		( scsi->scsi_SenseActual > scsi->scsi_SenseLength ) ||
		( ( scsi->scsi_SenseActual < scsi->scsi_SenseLength ) && ( sense[7] > scsi->scsi_SenseActual - 8 ) ) )
	{
		return ( FALSE );
	}

	switch ( sense[0] & 0x7f )
	{
		case 0x70:
			if ( ( scsi->scsi_SenseActual < 14 ) || ( sense[7] < 6 ) )
			{
				return ( FALSE );
			}

			key = sense[2] & 0x0f;
			asc = sense[12];
			ascq = sense[13];
			break;

		case 0x72:
			key = sense[1] & 0x0f;
			asc = sense[2];
			ascq = sense[3];
			break;

		default:
			return ( FALSE );
	}

	return ( ( key == 5 ) && ( ( asc == 0x20 ) || ( asc == 0x24 ) ) && ( ! ascq ) );
}

// --

static enum VPDResult
ReadSCSI( struct IOStdReq *request, U16 *buffer, U8 *command, U16 command_length, U32 allocation,
	U32 *actual, S32 allow_unsupported )
{
	struct SCSICmd scsi;

	U8 sense[32];
	S32 error;

	memset( &scsi, 0, sizeof( scsi ) );

	scsi.scsi_Data = buffer;
	scsi.scsi_Length = allocation;
	scsi.scsi_Command = command;
	scsi.scsi_CmdLength = command_length;
	scsi.scsi_Flags = SCSIF_READ | SCSIF_AUTOSENSE;
	scsi.scsi_SenseData = sense;
	scsi.scsi_SenseLength = sizeof( sense );

	request->io_Command = HD_SCSICMD;
	request->io_Data = &scsi;
	request->io_Length = sizeof( scsi );

	error = DoIO( (PTR) request );

	if ( ( allow_unsupported ) && ( error == HFERR_BadStatus ) && ( UnsupportedPage( &scsi ) ) )
	{
		return ( VPD_UNAVAILABLE );
	}

	if ( ( error ) || ( scsi.scsi_Status ) || ( scsi.scsi_CmdActual != command_length ) || ( scsi.scsi_Actual > allocation ) )
	{
		fprintf( stderr, "SCSI opcode %02X, page %02X failed (I/O error %ld, SCSI status %02X).\n",
			command[0], command[2], (long) error, scsi.scsi_Status );

		return ( VPD_FAILED );
	}

	*actual = scsi.scsi_Actual;

	return ( VPD_OK );
}

// --

static enum VPDResult
ReadInquiry( struct IOStdReq *request, U16 *buffer, U8 page, U32 allocation, U32 *actual )
{
	U8 command[6];

	memset( command, 0, sizeof( command ) );

	command[0] = 0x12;
	command[1] = 1;
	command[2] = page;
	command[3] = allocation >> 8;
	command[4] = allocation;

	return ( ReadSCSI( request, buffer, command, sizeof( command ), allocation, actual, allocation == VPD_INITIAL ) );
}

// --

static enum VPDResult
ReadPage( struct IOStdReq *request, U16 *buffer, U8 page, U32 *size )
{
	enum VPDResult result;

	const U8 *data;
	U32 allocation;
	U32 actual;
	U32 length;

	data = (const U8 *) buffer;
	allocation = VPD_INITIAL;

	for ( ;; )
	{
		result = ReadInquiry( request, buffer, page, allocation, &actual );

		if ( result != VPD_OK )
		{
			return ( result );
		}

		if ( ( actual < VPD_HEADER ) || ( actual > allocation ) || ( data[1] != page ) )
		{
			fprintf( stderr, "Invalid SCSI VPD page %02X reply.\n", page );

			return ( VPD_FAILED );
		}

		length = ( (U32) data[2] << 8 ) | data[3];

		if ( length <= actual - VPD_HEADER )
		{
			*size = length;

			return ( data[0] & 0xe0 ? VPD_UNAVAILABLE : VPD_OK );
		}

		// Try the two-byte allocation length only when the first reply filled its allocation.
		if ( ( allocation != VPD_INITIAL ) || ( actual != allocation ) || ( length + VPD_HEADER > VPD_LIMIT ) )
		{
			fprintf( stderr, "Incomplete SCSI VPD page %02X reply.\n", page );

			return ( VPD_FAILED );
		}

		allocation = length + VPD_HEADER;
	}
}

// --

static void
PrintIdentifier( const U8 *data, U32 size, S32 text )
{
	U32 idx;
	U8 byte;

	for ( idx = 0; idx < size; idx++ )
	{
		byte = data[idx];

		if ( ! text )
		{
			printf( "%02X", (unsigned) byte );
		}
		else if ( ( byte < 32 ) || ( byte >= 127 ) || ( byte == '\\' ) || ( byte == '"' ) )
		{
			printf( "\\x%02X", (unsigned) byte );
		}
		else
		{
			putchar( byte );
		}
	}
}

// --

static S32
ShowDesignators( const U8 *data, U32 size, U32 unit )
{
	static const char *const types[] =
	{
		"vendor-specific", "T10 vendor ID", "EUI-64-based", "NAA", "relative target port",
		"target port group", "logical unit group", "MD5 logical unit ID", "SCSI name string",
		"protocol-specific port ID", "UUID"
	};

	const U8 *descriptor;
	const char *label;
	U32 offset;
	U32 length;
	U8 type;
	U8 code_set;
	S32 shown;

	offset = 0;
	shown = FALSE;

	while ( offset < size )
	{
		descriptor = data + offset;

		if ( ( size - offset < 4 ) || ( descriptor[3] > size - offset - 4 ) )
		{
			fputs( "Truncated SCSI identification descriptor.\n", stderr );

			return ( RETURN_FAIL );
		}

		offset += 4 + descriptor[3];
	}

	for ( offset = 0; offset < size; offset += 4 + length )
	{
		descriptor = data + offset;
		length = descriptor[3];

		if ( ( descriptor[1] & 0x30 ) || ( ! length ) )
		{
			continue;
		}

		type = descriptor[1] & 15;
		code_set = descriptor[0] & 15;
		label = type < sizeof( types ) / sizeof( *types ) ? types[type] : "unrecognized";

		printf( "Unit %lu SCSI designator %s (type %u, code set %u) \"", (unsigned long) unit,
			label, (unsigned) type, (unsigned) code_set );

		PrintIdentifier( descriptor + 4, length, ( code_set == 2 ) || ( code_set == 3 ) );

		puts( "\"" );

		shown = TRUE;
	}

	return ( shown ? RETURN_OK : RETURN_WARN );
}

// --

static U32
ReadBE32( const U8 *data )
{
	return ( ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) | ( (U32) data[2] << 8 ) | data[3] );
}

// --

static S32
ShowBlockLimits( const U8 *data, U32 size, U32 unit )
{
	U32 maximum;
	U32 optimal;
	U16 granularity;

	if ( size < VPD_BLOCK_LIMITS_MIN )
	{
		fputs( "Truncated SCSI Block Limits VPD page.\n", stderr );

		return ( RETURN_FAIL );
	}

	granularity = ( (U16) data[2] << 8 ) | data[3];

	maximum = ReadBE32( data + 4 );

	optimal = ReadBE32( data + 8 );

	printf( "Unit %lu SCSI block limits\n", (unsigned long) unit );

	if ( granularity )
	{
		printf( "  Optimal transfer length granularity %u blocks\n", (unsigned) granularity );
	}
	else
	{
		puts( "  Optimal transfer length granularity not reported" );
	}

	if ( maximum )
	{
		printf( "  Maximum transfer length %lu blocks\n", (unsigned long) maximum );
	}
	else
	{
		puts( "  Maximum transfer length has no reported limit" );
	}

	if ( optimal )
	{
		printf( "  Optimal transfer length %lu blocks\n", (unsigned long) optimal );
	}
	else
	{
		puts( "  Optimal transfer length not reported" );
	}

	return ( RETURN_OK );
}

// --

static S32
ShowBlockCharacteristics( const U8 *data, U32 size, U32 unit )
{
	static const char *const form_factors[] =
	{
		"not reported", "5.25 inch", "3.5 inch", "2.5 inch", "1.8 inch", "less than 1.8 inch"
	};

	U16 rate;
	U8 form;

	if ( size != VPD_BLOCK_CHARACTERISTICS_LENGTH )
	{
		fputs( "Invalid length for SCSI Block Device Characteristics VPD page.\n", stderr );

		return ( RETURN_FAIL );
	}

	rate = ( (U16) data[0] << 8 ) | data[1];
	form = data[3] & 0x0f;

	printf( "Unit %lu SCSI block device characteristics\n", (unsigned long) unit );

	if ( ! rate )
	{
		puts( "  Medium rotation rate not reported" );
	}
	else if ( rate == 1 )
	{
		puts( "  Non-rotating medium" );
	}
	else if ( ( rate < 0x0401 ) || ( rate == 0xffff ) )
	{
		printf( "  Medium rotation rate code 0x%04X (reserved)\n", (unsigned) rate );
	}
	else
	{
		printf( "  Nominal medium rotation rate %u rpm\n", (unsigned) rate );
	}

	if ( form < sizeof( form_factors ) / sizeof( *form_factors ) )
	{
		printf( "  Nominal form factor %s\n", form_factors[form] );
	}
	else
	{
		printf( "  Nominal form factor code 0x%X (reserved)\n", (unsigned) form );
	}

	return ( RETURN_OK );
}

// --

static S32
ShowProvisioning( const U8 *data, U32 size, U32 unit )
{
	static const char * const types[] = { "not reported", "resource provisioned", "thin provisioned" };

	U8 flags;
	U8 type;

	if ( ( size < 4 ) ||
		( ( data[1] & 1 ) && ( ( size < 9 ) || ( data[7] != size - 8 ) ) ) ||
		( ( ! ( data[1] & 1 ) ) && ( size != 4 ) ) )
	{
		fputs( "Invalid length for SCSI Logical Block Provisioning VPD page.\n", stderr );

		return ( RETURN_FAIL );
	}

	flags = data[1];
	type = data[2] & 7;

	printf( "Unit %lu SCSI logical block provisioning\n", (unsigned long) unit );

	if ( type < sizeof( types ) / sizeof( *types ) )
	{
		printf( "  Provisioning type %s\n", types[type] );
	}
	else
	{
		printf( "  Provisioning type 0x%X (reserved)\n", (unsigned) type );
	}

	printf( "  UNMAP %s\n", ( flags & 0x80 ) ? "supported" : "not supported" );

	printf( "  WRITE SAME (16) with UNMAP %s\n", ( flags & 0x40 ) ? "supported" : "not supported" );

	printf( "  WRITE SAME (10) with UNMAP %s\n", ( flags & 0x20 ) ? "supported" : "not supported" );

	return ( RETURN_OK );
}

// --

static S32
ShowVPD( struct IOStdReq *request, U32 unit, enum LegacySCSIVPD page, const char *label )
{
	enum VPDResult result;

	U16 buffer[( VPD_LIMIT + 1 ) / 2];
	const U8 *header;
	const U8 *data;
	U32 size;
	S32 shown;
	S32 block_page;

	header = (const U8 *) buffer;
	data = header + VPD_HEADER;
	block_page = ( page == LEGACY_SCSI_BLOCK_LIMITS ) || ( page == LEGACY_SCSI_BLOCK_CHARACTERISTICS ) ||
		( page == LEGACY_SCSI_PROVISIONING );

	result = ReadPage( request, buffer, VPD_SUPPORTED, &size );

	if ( result == VPD_OK )
	{
		if ( ( ( ! block_page ) || ( ! ( header[0] & 0x1f ) ) ) &&
			( memchr( data, page, size ) ) )
		{
			result = ReadPage( request, buffer, page, &size );
		}
		else
		{
			result = VPD_UNAVAILABLE;
		}
	}

	if ( result == VPD_FAILED )
	{
		return ( RETURN_FAIL );
	}

	if ( ( result == VPD_OK ) && ( block_page ) )
	{
		if ( header[0] & 0x1f )
		{
			fprintf( stderr, "Unexpected peripheral type in SCSI %s VPD reply.\n", label );

			return ( RETURN_FAIL );
		}

		if ( page == LEGACY_SCSI_BLOCK_LIMITS )
		{
			return ( ShowBlockLimits( data, size, unit ) );
		}

		if ( page == LEGACY_SCSI_PROVISIONING )
		{
			return ( ShowProvisioning( data, size, unit ) );
		}

		return ( ShowBlockCharacteristics( data, size, unit ) );
	}

	shown = RETURN_WARN;

	if ( ( result == VPD_OK ) && ( size ) )
	{
		if ( page == LEGACY_SCSI_SERIAL )
		{
			printf( "Unit %lu SCSI serial \"", (unsigned long) unit );

			PrintIdentifier( data, size, TRUE );

			puts( "\"" );

			shown = RETURN_OK;
		}
		else
		{
			shown = ShowDesignators( data, size, unit );
		}
	}

	if ( shown == RETURN_WARN )
	{
		printf( "Unit %lu SCSI %s unavailable\n", (unsigned long) unit, label );
	}

	return ( shown );
}

// --

static S32
ShowCaching( struct IOStdReq *request, U32 unit )
{
	enum VPDResult result;

	U16 buffer[( VPD_INITIAL + 1 ) / 2];
	U8 inquiry[6];
	U8 mode10[10];
	U8 mode6[6];
	const U8 *data;
	U32 actual;
	U32 header;
	U32 block_desc;
	U32 size;

	data = (const U8 *) buffer;
	header = 8;

	memset( inquiry, 0, sizeof( inquiry ) );

	inquiry[0] = 0x12;
	inquiry[4] = 36;

	if ( ReadSCSI( request, buffer, inquiry, sizeof( inquiry ), inquiry[4], &actual, FALSE ) != VPD_OK )
	{
		return ( RETURN_FAIL );
	}

	if ( actual < 5 )
	{
		fputs( "Truncated SCSI standard INQUIRY reply.\n", stderr );

		return ( RETURN_FAIL );
	}

	if ( data[0] )
	{
		goto unavailable;
	}

	memset( mode10, 0, sizeof( mode10 ) );

	mode10[0] = 0x5a;
	mode10[1] = 0x08; // Disable block descriptors.
	mode10[2] = 0x08; // Current values, Caching mode page.
	mode10[8] = VPD_INITIAL;

	result = ReadSCSI( request, buffer, mode10, sizeof( mode10 ), VPD_INITIAL, &actual, TRUE );

	if ( result == VPD_UNAVAILABLE )
	{
		memset( mode6, 0, sizeof( mode6 ) );

		mode6[0] = 0x1a;
		mode6[1] = 0x08;
		mode6[2] = 0x08;
		mode6[4] = VPD_INITIAL;
		header = 4;

		result = ReadSCSI( request, buffer, mode6, sizeof( mode6 ), VPD_INITIAL, &actual, TRUE );
	}

	if ( result == VPD_UNAVAILABLE )
	{
		goto unavailable;
	}

	if ( result != VPD_OK )
	{
		return ( RETURN_FAIL );
	}

	if ( actual < header )
	{
		goto malformed;
	}

	if ( header == 8 )
	{
		size = ( ( (U32) data[0] << 8 ) | data[1] ) + 2;
		block_desc = ( (U32) data[6] << 8 ) | data[7];
	}
	else
	{
		size = (U32) data[0] + 1;
		block_desc = data[3];
	}

	if ( ( size > actual ) || ( size < header ) || ( block_desc > size - header ) )
	{
		goto malformed;
	}

	data += header + block_desc;
	size -= header + block_desc;

	// Accept the legacy caching page and the full modern layout.
	if ( ( size < 3 ) || ( ( data[0] & 0x7f ) != 0x08 ) || ( data[1] > size - 2 ) ||
		( ( data[1] != SCSI_CACHING_LEGACY_LENGTH ) && ( data[1] < SCSI_CACHING_LENGTH ) ) )
	{
		goto malformed;
	}

	printf( "Unit %lu SCSI caching\n", (unsigned long) unit );

	printf( "  Write cache %s\n", ( data[2] & 4 ) ? "enabled" : "disabled" );

	printf( "  Read cache %s\n", ( data[2] & 1 ) ? "disabled" : "enabled" );

	return ( RETURN_OK );

unavailable:
	printf( "Unit %lu SCSI caching unavailable\n", (unsigned long) unit );

	return ( RETURN_WARN );

malformed:
	fputs( "Invalid SCSI Caching mode page reply.\n", stderr );

	return ( RETURN_FAIL );
}

// --

S32
Legacy_SCSIVPD( const char *unit_text, enum LegacySCSIVPD page )
{
	struct IOStdReq *request;
	struct MsgPort *port;

	const char *label;
	U32 unit;
	S32 result;
	S32 error;

	label = page == LEGACY_SCSI_CACHING ? "caching" :
		page == LEGACY_SCSI_BLOCK_LIMITS ? "block-limits" :
		page == LEGACY_SCSI_BLOCK_CHARACTERISTICS ? "block-characteristics" :
		page == LEGACY_SCSI_PROVISIONING ? "provisioning" :
		page == LEGACY_SCSI_DESIGNATORS ? "designators" : "serial";

	if ( ! Legacy_Number( unit_text, LEGACY_LIMIT, &unit ) )
	{
		fprintf( stderr, "USB2Legacy scsi-%s requires a usb2disk.device unit number.\n", label );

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

	error = OpenDevice( "usb2disk.device", unit, (PTR) request, 0 );

	if ( ! error )
	{
		result = page == LEGACY_SCSI_CACHING ? ShowCaching( request, unit ) : ShowVPD( request, unit, page, label );

		CloseDevice( (PTR) request );
	}
	else
	{
		fprintf( stderr, "Could not open usb2disk.device unit %lu (%ld).\n", (unsigned long) unit, (long) error );
	}

	FreeSysObject( ASOT_IOREQUEST, request );

	FreeSysObject( ASOT_PORT, port );

	return ( result );
}

// --
