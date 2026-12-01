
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
#define VPD_SERIAL 0x80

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
ReadInquiry( struct IOStdReq *request, U16 *buffer, U8 page, U32 allocation, U32 *actual )
{
	struct SCSICmd scsi;

	U8 command[6];
	U8 sense[32];
	S32 error;

	memset( command, 0, sizeof( command ) );

	command[0] = 0x12;
	command[1] = 1;
	command[2] = page;
	command[3] = allocation >> 8;
	command[4] = allocation;

	memset( &scsi, 0, sizeof( scsi ) );

	scsi.scsi_Data = buffer;
	scsi.scsi_Length = allocation;
	scsi.scsi_Command = command;
	scsi.scsi_CmdLength = sizeof( command );
	scsi.scsi_Flags = SCSIF_READ | SCSIF_AUTOSENSE;
	scsi.scsi_SenseData = sense;
	scsi.scsi_SenseLength = sizeof( sense );

	request->io_Command = HD_SCSICMD;
	request->io_Data = &scsi;
	request->io_Length = sizeof( scsi );

	error = DoIO( (PTR) request );

	if ( ( allocation == VPD_INITIAL ) && ( error == HFERR_BadStatus ) && ( UnsupportedPage( &scsi ) ) )
	{
		return ( VPD_UNAVAILABLE );
	}

	if ( ( error ) || ( scsi.scsi_Status ) || ( scsi.scsi_CmdActual != sizeof( command ) ) )
	{
		fprintf( stderr, "SCSI VPD page %02X failed (I/O error %ld, SCSI status %02X).\n",
			page, (long) error, scsi.scsi_Status );

		return ( VPD_FAILED );
	}

	*actual = scsi.scsi_Actual;

	return ( VPD_OK );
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

static S32
ShowSerial( struct IOStdReq *request, U32 unit )
{
	enum VPDResult result;

	U16 buffer[( VPD_LIMIT + 1 ) / 2];
	const U8 *serial;
	U32 size;
	U32 idx;
	U8 byte;

	serial = (const U8 *) buffer + VPD_HEADER;

	result = ReadPage( request, buffer, VPD_SUPPORTED, &size );

	if ( result == VPD_OK )
	{
		if ( memchr( serial, VPD_SERIAL, size ) )
		{
			result = ReadPage( request, buffer, VPD_SERIAL, &size );
		}
		else
		{
			result = VPD_UNAVAILABLE;
		}
	}

	if ( ( result == VPD_UNAVAILABLE ) || ( ( result == VPD_OK ) && ( ! size ) ) )
	{
		printf( "Unit %lu SCSI serial unavailable\n", (unsigned long) unit );

		return ( RETURN_WARN );
	}

	if ( result != VPD_OK )
	{
		return ( RETURN_FAIL );
	}

	printf( "Unit %lu SCSI serial \"", (unsigned long) unit );

	for ( idx = 0; idx < size; idx++ )
	{
		byte = serial[idx];

		if ( ( byte < 32 ) || ( byte >= 127 ) || ( byte == '\\' ) || ( byte == '"' ) )
		{
			printf( "\\x%02X", (unsigned) byte );
		}
		else
		{
			putchar( byte );
		}
	}

	puts( "\"" );

	return ( RETURN_OK );
}

// --

S32
Legacy_SCSISerial( const char *unit_text )
{
	struct IOStdReq *request;
	struct MsgPort *port;

	U32 unit;
	S32 result;
	S32 error;

	if ( ! Legacy_Number( unit_text, LEGACY_LIMIT, &unit ) )
	{
		fputs( "USB2Legacy scsi-serial requires a usb2disk.device unit number.\n", stderr );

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
		result = ShowSerial( request, unit );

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
