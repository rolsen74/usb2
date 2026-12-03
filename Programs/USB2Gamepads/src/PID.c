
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

#include <errno.h>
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

static S32
ShowPool( struct USB2IFace *usb2, const struct USB2_PIDReport *report )
{
	struct USB2_PIDPool *pools;
	struct USB2_PIDPool *pool;
	struct USB2_PIDTransfer *transfer;

	static const char *const labels[] =
	{
		"RAM pool size", "Simultaneous effects maximum", "Device-managed pool", "Shared parameter blocks"
	};
	U32 size;
	U32 count;
	U32 index;
	U32 slot;
	U32 bit;
	U32 start;
	U32 width;
	U32 value;
	U32 values[USB2_PID_POOL_FIELD_COUNT];
	S32 valid;

	if ( ( report->ReportType != USB2_PID_FEATURE ) || ( ! report->Length ) )
	{
		return ( FALSE );
	}

	size = usb2->USB2_Attr_Get( report->InterfaceID, USB2Tag_Attr_PIDPools, NULL, 0 );

	if ( ( ! size ) || ( size % sizeof( *pools ) ) || ( size > 256 * sizeof( *pools ) ) )
	{
		return ( FALSE );
	}

	pools = AllocVecTags( size, TAG_END );

	if ( ! pools )
	{
		return ( FALSE );
	}

	count = usb2->USB2_Attr_Get( report->InterfaceID, USB2Tag_Attr_PIDPools, pools, size );
	transfer = NULL;
	valid = FALSE;

	if ( ( count > size ) || ( count % sizeof( *pools ) ) )
	{
		goto bailout;
	}

	count /= sizeof( *pools );

	for ( index = 0; index < count; index++ )
	{
		if ( pools[index].ReportID == report->ReportID )
		{
			break;
		}
	}

	if ( index == count )
	{
		goto bailout;
	}

	pool = &pools[index];

	if ( pool->Length != report->Length )
	{
		goto bailout;
	}

	for ( slot = 0; slot < USB2_PID_POOL_FIELD_COUNT; slot++ )
	{
		width = pool->BitSize[slot];
		start = pool->BitOffset[slot];

		if ( ( width ) && ( ( width > 32 ) || ( start < ( report->ReportID ? 8U : 0U ) ) ||
			( start >= report->Length * 8U ) || ( width > report->Length * 8U - start ) ) )
		{
			goto bailout;
		}
	}

	size = sizeof( *transfer ) + report->Length;

	transfer = AllocVecTags( size, AVT_ClearWithValue, 0, TAG_END );

	if ( ! transfer )
	{
		goto bailout;
	}

	transfer->ReportID = report->ReportID;
	transfer->ReportType = USB2_PID_FEATURE;
	transfer->Read = TRUE;

	if ( usb2->USB2_Attr_Set( report->InterfaceID, USB2Tag_Attr_PIDTransfer, transfer, size ) != size )
	{
		goto bailout;
	}

	for ( slot = 0; slot < USB2_PID_POOL_FIELD_COUNT; slot++ )
	{
		value = 0;
		start = pool->BitOffset[slot];
		width = pool->BitSize[slot];

		for ( bit = 0; bit < width; bit++ )
		{
			value |= (U32) ( ( transfer->Data[( start + bit ) / 8] >> ( ( start + bit ) % 8 ) ) & 1U ) << bit;
		}

		if ( ( slot >= USB2_PID_POOL_DEVICE_MANAGED ) && ( value > 1 ) )
		{
			goto bailout;
		}

		values[slot] = value;
	}

	for ( slot = 0; slot < USB2_PID_POOL_FIELD_COUNT; slot++ )
	{
		if ( pool->BitSize[slot] )
		{
			Printf( "%s %lu\n", labels[slot], values[slot] );
		}
	}

	valid = TRUE;

bailout:
	FreeVec( transfer );

	FreeVec( pools );

	return ( valid );
}

// --

static S32
ReportGain( struct USB2IFace *usb2, const struct USB2_PIDReport *report, const char *text )
{
	struct USB2_PIDGain gain;

	char *end;
	unsigned long value;

	if ( ( report->ReportType != USB2_PID_FEATURE ) && ( ! text ) )
	{
		return ( FALSE );
	}

	memset( &gain, 0, sizeof( gain ) );

	gain.ReportID = report->ReportID;

	if ( text )
	{
		errno = 0;

		value = strtoul( text, &end, 10 );

		if ( ( text[0] < '0' ) || ( text[0] > '9' ) || ( *end ) || ( errno == ERANGE ) || ( (U32) value != value ) )
		{
			return ( FALSE );
		}

		gain.Value = value;
		gain.Write = report->ReportType == USB2_PID_OUTPUT ? USB2_PID_GAIN_WRITE_OUTPUT : USB2_PID_GAIN_VERIFY_FEATURE;
	}

	if ( usb2->USB2_Attr_Set( report->InterfaceID, USB2Tag_Attr_PIDGain, &gain, sizeof( gain ) ) != sizeof( gain ) )
	{
		if ( gain.Write )
		{
			FPrintf( ErrorOutput(), gain.Write == USB2_PID_GAIN_WRITE_OUTPUT ?
				"Could not send the requested PID gain.\n" : "Could not confirm the requested PID gain.\n" );
		}

		return ( FALSE );
	}

	Printf( "PID device gain %lu, logical range %lu-%lu%s\n", gain.Value, gain.Minimum, gain.Maximum,
		gain.Write == USB2_PID_GAIN_WRITE_OUTPUT ? " (sent without readback)" : "" );

	return ( TRUE );
}

// --

static BOOL
MatchReport( const struct USB2_PIDReport *report, const char *selector )
{
	char *end;

	USB2_ID id;
	U32 type;
	unsigned long number;

	if ( ( strspn( selector, "0123456789abcdefABCDEF" ) != 16 ) || ( selector[16] != ':' ) )
	{
		return ( FALSE );
	}

	id = strtoull( selector, &end, 16 );

	if ( ! strncmp( end, ":feature:", 9 ) )
	{
		type = USB2_PID_FEATURE;
		end += 9;
	}
	else if ( ! strncmp( end, ":output:", 8 ) )
	{
		type = USB2_PID_OUTPUT;
		end += 8;
	}
	else
	{
		return ( FALSE );
	}

	if ( ( end[0] < '0' ) || ( end[0] > '9' ) )
	{
		return ( FALSE );
	}

	number = strtoul( end, &end, 10 );

	return ( ( ! *end ) && ( number <= 255 ) && ( id == report->InterfaceID ) &&
		( type == report->ReportType ) && ( number == report->ReportID ) );
}

// --

static BOOL
ParseInterface( const char *text, USB2_ID *id )
{
	if ( ( strlen( text ) != 16 ) || ( strspn( text, "0123456789abcdefABCDEF" ) != 16 ) )
	{
		return ( FALSE );
	}

	*id = strtoull( text, NULL, 16 );

	return ( *id != 0 );
}

// --

static S32
SaveDescriptor( struct USB2IFace *usb2, const char *interface, const char *path )
{
	FILE *file;

	USB2_ID id;
	U8 *descriptor;
	U32 size;
	U32 bytes;
	S32 result;

	ParseInterface( interface, &id );

	size = usb2->USB2_Attr_Get( id, USB2Tag_Attr_HIDReportDescriptor, NULL, 0 );

	if ( ( ! size ) || ( size > 65535 ) )
	{
		return ( RETURN_FAIL );
	}

	descriptor = AllocVecTags( size, TAG_END );

	if ( ! descriptor )
	{
		return ( RETURN_FAIL );
	}

	result = RETURN_FAIL;

	if ( usb2->USB2_Attr_Get( id, USB2Tag_Attr_HIDReportDescriptor, descriptor, size ) == size )
	{
		file = fopen( path, "wb" );

		if ( file )
		{
			bytes = fwrite( descriptor, 1, size, file );

			if ( ( fclose( file ) == 0 ) && ( bytes == size ) )
			{
				result = RETURN_OK;
			}
		}
	}

	FreeVec( descriptor );

	return ( result );
}

// --

static S32
ShowStates( struct USB2IFace *usb2, const char *interface )
{
	struct USB2_PIDState *states;
	const struct USB2_PIDState *state;

	static const char *const labels[] =
	{
		"playing", "paused", "actuators enabled", "safety switch", "actuator override", "actuator power"
	};
	USB2_ID id;
	U32 size;
	U32 available;
	U32 index;
	U32 field;

	id = 0;

	if ( interface )
	{
		ParseInterface( interface, &id );
	}

	size = usb2->USB2_Attr_Get( id, USB2Tag_Attr_PIDStates, NULL, 0 );

	if ( ! size )
	{
		PutStr( "No PID State reports found.\n" );

		return ( id ? RETURN_WARN : RETURN_OK );
	}

	states = AllocVecTags( size, TAG_END );

	if ( ! states )
	{
		return ( RETURN_FAIL );
	}

	available = usb2->USB2_Attr_Get( id, USB2Tag_Attr_PIDStates, states, size );

	if ( ! available )
	{
		FreeVec( states );

		PutStr( "No PID State reports found.\n" );

		return ( id ? RETURN_WARN : RETURN_OK );
	}

	for ( index = 0; index < ( available < size ? available : size ) / sizeof( *states ); index++ )
	{
		state = &states[index];

		Printf( "%08lx%08lx:input:%lu  ", (U32) ( state->InterfaceID >> 32 ), (U32) state->InterfaceID,
			(U32) state->ReportID );

		if ( ! state->Valid )
		{
			PutStr( "waiting for a current sample\n" );

			continue;
		}

		Printf( "sample %lu at uptime %lu.%06lu s\n", state->Sequence, state->Seconds, state->Microseconds );

		if ( state->Fields & ( 1U << USB2_PID_STATE_EFFECT ) )
		{
			Printf( "  effect %lu\n", state->Effect );
		}

		for ( field = 0; field < USB2_PID_STATE_EFFECT; field++ )
		{
			if ( state->Fields & ( 1U << field ) )
			{
				Printf( "  %s %s\n", labels[field], ( state->Flags & ( 1U << field ) ) ? "yes" : "no" );
			}
		}
	}

	FreeVec( states );

	return ( RETURN_OK );
}

// --

BOOL
USB2Gamepads_PIDArgs( int argc, char **argv )
{
	USB2_ID id;

	if ( ! strcmp( argv[1], "PID" ) )
	{
		if ( ( argc == 2 ) || ( ( argc == 3 ) &&
			( ( ! strcmp( argv[2], "STATE" ) ) || ( ! strcmp( argv[2], "INFO" ) ) ) ) )
		{
			return ( TRUE );
		}

		if ( ( argc == 4 ) && ( ( ! strcmp( argv[2], "POOL" ) ) || ( ! strcmp( argv[2], "GAIN" ) ) ||
			( ( ! strcmp( argv[2], "STATE" ) ) && ( ParseInterface( argv[3], &id ) ) ) ) )
		{
			return ( TRUE );
		}

		if ( ( argc == 5 ) && ( ( ! strcmp( argv[2], "GET" ) ) || ( ! strcmp( argv[2], "SET" ) ) ||
			( ! strcmp( argv[2], "GAIN" ) ) ||
			( ( ! strcmp( argv[2], "DESCRIPTOR" ) ) && ( ParseInterface( argv[3], &id ) ) ) ) )
		{
			return ( TRUE );
		}
	}

	PutStr( "USB2Gamepads [PID [GET|SET SELECTOR FILE | POOL SELECTOR | GAIN SELECTOR [VALUE] | INFO | STATE [INTERFACE] | DESCRIPTOR INTERFACE FILE]]\n" );

	return ( FALSE );
}

// --

static S32
ShowReportInfo( struct USB2IFace *usb2 )
{
	struct USB2_PIDReportInfo *reports;
	const struct USB2_PIDReportInfo *report;

	U32 size;
	U32 count;
	U32 index;
	const char *type;

	size = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_PIDReportInfo, NULL, 0 );

	if ( ! size )
	{
		PutStr( "No PID report information found.\n" );

		return ( RETURN_OK );
	}

	reports = AllocVecTags( size, TAG_END );

	if ( ! reports )
	{
		return ( RETURN_FAIL );
	}

	count = usb2->USB2_Attr_Get( 0, USB2Tag_Attr_PIDReportInfo, reports, size );

	for ( index = 0; index < ( size < count ? size : count ) / sizeof( *reports ); index++ )
	{
		report = &reports[index];
		type = report->ReportType == USB2_PID_FEATURE ? "feature" :
			( report->ReportType == USB2_PID_OUTPUT ? "output" : "input" );

		Printf( "%08lx%08lx:%s:%lu  %lu bytes", (U32) ( report->InterfaceID >> 32 ), (U32) report->InterfaceID,
			type, (U32) report->ReportID, (U32) report->Length );

		if ( report->Usage )
		{
			Printf( "  usage $%08lx", report->Usage );
		}

		PutStr( "\n" );
	}

	FreeVec( reports );

	return ( RETURN_OK );
}

// --

S32
USB2Gamepads_PID( struct USB2IFace *usb2, int argc, char **argv )
{
	struct USB2_PIDReport *reports;
	const struct USB2_PIDReport *report;

	unsigned long index;
	U32 size;
	U32 available;
	U32 count;
	S32 result;

	if ( ( argc == 3 ) && ( ! strcmp( argv[2], "INFO" ) ) )
	{
		return ( ShowReportInfo( usb2 ) );
	}

	if ( ( argc >= 3 ) && ( ! strcmp( argv[2], "STATE" ) ) )
	{
		return ( ShowStates( usb2, argc == 4 ? argv[3] : NULL ) );
	}

	if ( ( argc == 5 ) && ( ! strcmp( argv[2], "DESCRIPTOR" ) ) )
	{
		result = SaveDescriptor( usb2, argv[3], argv[4] );

		if ( result )
		{
			FPrintf( ErrorOutput(), "USB2Gamepads: could not save the HID report descriptor.\n" );
		}

		return ( result );
	}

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

			Printf( "%08lx%08lx:%s:%lu  %lu bytes\n",
				(U32) ( report->InterfaceID >> 32 ), (U32) report->InterfaceID,
				report->ReportType == USB2_PID_FEATURE ? "feature" : "output",
				(U32) report->ReportID, (U32) report->Length );
		}

		result = RETURN_OK;
	}
	else
	{
		for ( index = 0; index < count; index++ )
		{
			if ( ! MatchReport( &reports[index], argv[3] ) )
			{
				continue;
			}
			if ( ! strcmp( argv[2], "GAIN" ) )
			{
				result = ReportGain( usb2, &reports[index], argc == 5 ? argv[4] : NULL ) ? RETURN_OK : RETURN_FAIL;
			}
			else if ( argc == 4 )
			{
				result = ShowPool( usb2, &reports[index] ) ? RETURN_OK : RETURN_FAIL;
			}
			else
			{
				result = ReportFile( usb2, &reports[index], ! strcmp( argv[2], "GET" ), argv[4] ) ? RETURN_OK : RETURN_FAIL;
			}

			break;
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
