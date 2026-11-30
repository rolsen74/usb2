
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --

static S32
ReportFile( struct USB2IFace *usb2, const struct USB2_PIDReport *report, S32 read, const char *path )
{
	struct USB2_PIDTransfer *transfer;
	FILE *file;

	U32 size;
	U32 bytes;
	S32 valid;

	if ( ( read ) && ( report->ReportType != USB2_PID_FEATURE ) )
	{
		return ( FALSE );
	}

	size = sizeof( *transfer ) + report->Length;

	transfer = AllocVecTags( size, AVT_ClearWithValue, 0, TAG_END );

	if ( ! transfer )
	{
		return ( FALSE );
	}

	valid = TRUE;

	if ( ! read )
	{
		file = fopen( path, "rb" );

		if ( file )
		{
			bytes = fread( transfer->Data, 1, report->Length, file );

			valid = ( bytes == report->Length ) && ( fgetc( file ) == EOF ) && ( ! ferror( file ) );

			fclose( file );
		}
		else
		{
			valid = FALSE;
		}
	}

	transfer->ReportID = report->ReportID;
	transfer->ReportType = report->ReportType;
	transfer->Read = read;

	if ( valid )
	{
		valid = usb2->USB2_Attr_Set( report->InterfaceID, USB2Tag_Attr_PIDTransfer, transfer, size ) == size;
	}

	if ( ( read ) && ( valid ) )
	{
		file = fopen( path, "wb" );

		if ( file )
		{
			bytes = fwrite( transfer->Data, 1, report->Length, file );

			valid = ( fclose( file ) == 0 ) && ( bytes == report->Length );
		}
		else
		{
			valid = FALSE;
		}
	}

	FreeVec( transfer );

	return ( valid );
}

// --

S32
USB2Gamepads_PID( struct USB2IFace *usb2, int argc, char **argv )
{
	struct USB2_PIDReport *reports;
	const struct USB2_PIDReport *report;

	char *end;
	unsigned long index;
	U32 size;
	U32 available;
	U32 count;
	S32 result;

	size = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_PIDReports, NULL, 0 );

	if ( ! size )
	{
		PutStr( "No PID reports found.\n" );

		return ( ( argc == 2 ) ? RETURN_OK : RETURN_FAIL );
	}

	reports = AllocVecTags( size, TAG_END );

	if ( ! reports )
	{
		return ( RETURN_FAIL );
	}

	available = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_PIDReports, reports, size );
	count = ( ( available < size ) ? available : size ) / sizeof( *reports );
	result = RETURN_FAIL;

	if ( argc == 2 )
	{
		for ( index = 0; index < count; index++ )
		{
			report = &reports[index];

			Printf( "%lu  interface %08lx%08lx  %s report %lu  %lu bytes\n",
				(U32) index, (U32) ( report->InterfaceID >> 32 ), (U32) report->InterfaceID,
				report->ReportType == USB2_PID_FEATURE ? "feature" : "output",
				(U32) report->ReportID, (U32) report->Length );
		}

		result = RETURN_OK;
	}
	else
	{
		index = strtoul( argv[3], &end, 10 );

		if ( ( argv[3][0] >= '0' ) && ( argv[3][0] <= '9' ) && ( ! *end ) && ( index < count ) )
		{
			result = ReportFile( usb2, &reports[index], ! strcmp( argv[2], "GET" ), argv[4] ) ? RETURN_OK : RETURN_FAIL;
		}
	}

	FreeVec( reports );

	if ( result )
	{
		FPrintf( ErrorOutput(), "USB2Gamepads: PID report transfer failed.\n" );
	}

	return ( result );
}

// --
