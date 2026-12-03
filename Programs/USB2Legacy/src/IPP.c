
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "IPP.h"

#include <ctype.h>
#include <time.h>

// --

const char *const IPP_OrientationNames[IPP_ORIENTATION_COUNT] =
{
	"portrait", "landscape", "reverse-landscape", "reverse-portrait"
};

static const char *const PrinterAttributes[] =
{
	"printer-name",
	"printer-make-and-model",
	"printer-state",
	"printer-state-reasons",
	"printer-is-accepting-jobs",
	"document-format-supported",
	"ipp-versions-supported",
	"operations-supported",
	"job-hold-until-supported",
	"page-ranges-supported",
	"copies-supported",
	"copies-default",
	"job-priority-default",
	"job-priority-supported",
	"sides-supported",
	"sides-default",
	"media-supported",
	"media-ready",
	"media-col-ready",
	"media-default",
	"print-quality-supported",
	"print-quality-default",
	"print-color-mode-supported",
	"print-color-mode-default",
	"number-up-supported",
	"number-up-default",
	"orientation-requested-supported",
	"orientation-requested-default",
	"printer-resolution-supported",
	"printer-resolution-default",
	"output-bin-supported",
	"output-bin-default",
	"finishings-default",
	"finishings-supported"
};

// --

static U8 *
Attribute( U8 *data, U8 format, const char *name, const void *value, U32 size )
{
	U32 length;

	*data++ = format;

	length = strlen( name );

	*data++ = length >> 8;
	*data++ = length;

	memcpy( data, name, length );

	data += length;

	*data++ = size >> 8;
	*data++ = size;

	memcpy( data, value, size );

	return ( data + size );
}

// --

static U8 *
TextAttribute( U8 *data, U8 format, const char *name, const char *value )
{
	return ( Attribute( data, format, name, value, strlen( value ) ) );
}

// --

S32
IPP_JobOptions( const struct IPPRequest *request )
{
	return ( ( request->Sides ) || ( request->Media ) || ( request->Quality ) ||
		( request->ResolutionUnit ) || ( request->ColorMode ) || ( request->NumberUp ) ||
		( request->Orientation ) || ( request->OutputBin ) || ( request->FinishingsCount ) || ( request->Priority ) || ( request->PageRangeCount ) );
}

// --

static U8 *
EncodeOutputBin( U8 *data, const struct IPPRequest *request )
{
	U8 value[4 + IPP_LANGUAGE_MAX + IPP_OUTPUT_BIN_MAX];
	U32 language;
	U32 length;
	U32 idx;

	if ( ! request->OutputBinLanguage )
	{
		return ( TextAttribute( data, request->OutputBinTag, "output-bin", request->OutputBin ) );
	}

	language = strlen( request->OutputBinLanguage );

	length = strlen( request->OutputBin );

	value[0] = 0;
	value[1] = language;
	value[2 + language] = 0;
	value[3 + language] = length;

	for ( idx = 0; idx < language; idx++ )
	{
		value[2 + idx] = tolower( (U8) request->OutputBinLanguage[idx] );
	}

	memcpy( value + 4 + language, request->OutputBin, length );

	return ( Attribute( data, IPP_TAG_LOCALIZED_NAME, "output-bin", value, 4 + language + length ) );
}

// --

static U32
EncodeRequest( U8 *body, const struct IPPRequest *request )
{
	U8 *data;
	U8 number[4];
	U8 resolution[9];
	U8 range[8];
	U8 fidelity;
	U32 idx;

	body[0] = 1;
	body[1] = 1;
	body[2] = 0;
	body[3] = request->Operation;
	body[4] = request->RequestID >> 24;
	body[5] = request->RequestID >> 16;
	body[6] = request->RequestID >> 8;
	body[7] = request->RequestID;
	body[8] = 1;

	data = TextAttribute( body + 9, 0x47, "attributes-charset", "utf-8" );

	data = TextAttribute( data, 0x48, "attributes-natural-language", "en" );

	data = TextAttribute( data, 0x45, "printer-uri", "ipp://localhost" IPP_PATH );

	if ( request->JobID )
	{
		number[0] = request->JobID >> 24;
		number[1] = request->JobID >> 16;
		number[2] = request->JobID >> 8;
		number[3] = request->JobID;

		data = Attribute( data, 0x21, "job-id", number, sizeof( number ) );
	}

	if ( request->Operation != IPP_GET_PRINTER_ATTRIBUTES )
	{
		data = TextAttribute( data, 0x42, "requesting-user-name", "anonymous" );
	}

	if ( request->HoldUntil )
	{
		data = TextAttribute( data, IPP_TAG_KEYWORD, "job-hold-until", request->HoldUntil );
	}

	if ( ( request->Operation == IPP_VALIDATE_JOB ) || ( request->Copies ) || ( IPP_JobOptions( request ) ) )
	{
		fidelity = TRUE;

		data = Attribute( data, 0x22, "ipp-attribute-fidelity", &fidelity, 1 );
	}

	if ( ( request->Operation == IPP_PRINT_JOB ) || ( request->Operation == IPP_VALIDATE_JOB ) )
	{
		data = TextAttribute( data, 0x42, "job-name", request->JobName ? request->JobName : "USB2 print job" );

		data = TextAttribute( data, 0x49, "document-format", request->Format );
	}
	else if ( ( request->Operation == IPP_GET_JOB_ATTRIBUTES ) || ( request->Operation == IPP_GET_JOBS ) )
	{
		if ( request->Operation == IPP_GET_JOBS )
		{
			number[0] = 0;
			number[1] = 0;
			number[2] = 0;
			number[3] = IPP_JOB_LIST_MAX;

			data = Attribute( data, 0x21, "limit", number, sizeof( number ) );

			if ( request->CompletedJobs )
			{
				data = TextAttribute( data, 0x44, "which-jobs", "completed" );
			}
		}

		data = TextAttribute( data, 0x44, "requested-attributes", "job-id" );

		data = TextAttribute( data, 0x44, "", "job-name" );

		data = TextAttribute( data, 0x44, "", "job-state" );

		data = TextAttribute( data, 0x44, "", "job-state-reasons" );

		data = TextAttribute( data, 0x44, "", "job-impressions-completed" );

		data = TextAttribute( data, 0x44, "", "job-media-sheets-completed" );

		data = TextAttribute( data, 0x44, "", "job-k-octets-processed" );
	}
	else if ( request->Operation == IPP_GET_PRINTER_ATTRIBUTES )
	{
		if ( request->Supplies )
		{
			data = TextAttribute( data, 0x44, "requested-attributes", "printer-supply" );

			data = TextAttribute( data, 0x44, "", "printer-supply-description" );
		}
		else
		{
			for ( idx = 0; idx < sizeof( PrinterAttributes ) / sizeof( *PrinterAttributes ); idx++ )
			{
				data = TextAttribute( data, 0x44, idx ? "" : "requested-attributes", PrinterAttributes[idx] );
			}
		}
	}

	if ( ( request->Copies ) || ( IPP_JobOptions( request ) ) )
	{
		*data++ = 2; // Job Template attributes
	}

	if ( request->Copies )
	{
		number[0] = request->Copies >> 24;
		number[1] = request->Copies >> 16;
		number[2] = request->Copies >> 8;
		number[3] = request->Copies;

		data = Attribute( data, 0x21, "copies", number, sizeof( number ) );
	}

	if ( request->Priority )
	{
		number[0] = 0;
		number[1] = 0;
		number[2] = 0;
		number[3] = request->Priority;

		data = Attribute( data, 0x21, "job-priority", number, sizeof( number ) );
	}

	if ( request->Sides )
	{
		data = TextAttribute( data, 0x44, "sides", request->Sides );
	}

	if ( request->Media )
	{
		data = TextAttribute( data, 0x44, "media", request->Media );
	}

	if ( request->Quality )
	{
		number[0] = 0;
		number[1] = 0;
		number[2] = 0;
		number[3] = request->Quality;

		data = Attribute( data, 0x23, "print-quality", number, sizeof( number ) );
	}

	if ( request->ColorMode )
	{
		data = TextAttribute( data, 0x44, "print-color-mode", request->ColorMode );
	}

	if ( request->NumberUp )
	{
		number[0] = request->NumberUp >> 24;
		number[1] = request->NumberUp >> 16;
		number[2] = request->NumberUp >> 8;
		number[3] = request->NumberUp;

		data = Attribute( data, 0x21, "number-up", number, sizeof( number ) );
	}

	if ( request->Orientation )
	{
		number[0] = 0;
		number[1] = 0;
		number[2] = 0;
		number[3] = request->Orientation;

		data = Attribute( data, 0x23, "orientation-requested", number, sizeof( number ) );
	}

	if ( request->ResolutionUnit )
	{
		for ( idx = 0; idx < 2; idx++ )
		{
			resolution[ idx * 4 ] = request->Resolution[idx] >> 24;
			resolution[ idx * 4 + 1 ] = request->Resolution[idx] >> 16;
			resolution[ idx * 4 + 2 ] = request->Resolution[idx] >> 8;
			resolution[ idx * 4 + 3 ] = request->Resolution[idx];
		}

		resolution[8] = request->ResolutionUnit;

		data = Attribute( data, 0x32, "printer-resolution", resolution, sizeof( resolution ) );
	}

	for ( idx = 0; idx < request->FinishingsCount; idx++ )
	{
		number[0] = request->Finishings[idx] >> 24;
		number[1] = request->Finishings[idx] >> 16;
		number[2] = request->Finishings[idx] >> 8;
		number[3] = request->Finishings[idx];

		data = Attribute( data, IPP_TAG_ENUM, idx ? "" : "finishings", number, sizeof( number ) );
	}

	for ( idx = 0; idx < request->PageRangeCount; idx++ )
	{
		range[0] = request->PageRanges[idx].First >> 24;
		range[1] = request->PageRanges[idx].First >> 16;
		range[2] = request->PageRanges[idx].First >> 8;
		range[3] = request->PageRanges[idx].First;
		range[4] = request->PageRanges[idx].Last >> 24;
		range[5] = request->PageRanges[idx].Last >> 16;
		range[6] = request->PageRanges[idx].Last >> 8;
		range[7] = request->PageRanges[idx].Last;

		data = Attribute( data, IPP_TAG_RANGE, idx ? "" : "page-ranges", range, sizeof( range ) );
	}

	if ( request->OutputBin )
	{
		data = EncodeOutputBin( data, request );
	}

	*data++ = 3;

	return ( data - body );
}

// --

static void
StartReply( struct IPPReader *reader )
{
	struct USB2_IORequest *io;

	io = reader->Endpoint->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = reader->Data + reader->End;
	io->io_Length = reader->Endpoint->EndPointMax;
	io->io_Actual = 0;
	io->io_TimeOut = IPP_TIMEOUT;
	io->io_AllowShortPackets = TRUE;
	reader->Pending = TRUE;

	SendIO( (PTR) io );
}

// --

static S32
FinishReply( struct IPPReader *reader, S32 cancel )
{
	struct USB2_IORequest *io;

	io = reader->Endpoint->IORequests[0];

	if ( ( cancel ) && ( ! CheckIO( (PTR) io ) ) )
	{
		AbortIO( (PTR) io );
	}

	WaitIO( (PTR) io );

	if ( io->io_Actual <= sizeof( reader->Data ) - reader->End )
	{
		reader->End += io->io_Actual;
	}

	io->io_Data = NULL;
	reader->Pending = FALSE;

	return ( ( ! io->io_Error ) || ( io->io_Error == USB2Err_Host_Timeout ) );
}

// --

static S32
InterimReply( struct IPPReader *reader )
{
	U32 size;

	while ( reader->End >= 12 )
	{
		if ( ( memcmp( reader->Data, "HTTP/1.1 ", 9 ) ) || ( reader->Data[9] != '1' ) ||
			( reader->Data[10] < '0' ) || ( reader->Data[10] > '9' ) ||
			( reader->Data[11] < '0' ) || ( reader->Data[11] > '9' ) ||
			( ( reader->Data[10] == '0' ) && ( reader->Data[11] == '1' ) ) )
		{
			return ( FALSE );
		}

		for ( size = 12; size + 4 <= reader->End; size++ )
		{
			if ( ! memcmp( reader->Data + size, "\r\n\r\n", 4 ) )
			{
				break;
			}
		}

		if ( size + 4 > reader->End )
		{
			break;
		}

		size += 4;
		reader->End -= size;

		memmove( reader->Data, reader->Data + size, reader->End );
	}

	return ( reader->Endpoint->EndPointMax <= sizeof( reader->Data ) - reader->End );
}

// --

static S32
ContinueUpload( struct IPPReader *reader )
{
	if ( ( reader->Pending ) && ( CheckIO( (PTR) reader->Endpoint->IORequests[0] ) ) )
	{
		if ( ( ! FinishReply( reader, FALSE ) ) || ( ! InterimReply( reader ) ) )
		{
			return ( FALSE );
		}

		StartReply( reader );
	}

	return ( TRUE );
}

// --

static S32
SendChunk( struct USB2_EPResource *out, struct IPPReader *reader, U8 *data, U32 size, S32 last )
{
	struct USB2_IORequest *io;

	U32 mask;
	U32 signals;
	S32 result;

	if ( ( reader->Touched ) && ( ! ContinueUpload( reader ) ) )
	{
		return ( FALSE );
	}

	io = out->IORequests[0];
	io->io_Command = CMD_WRITE;
	io->io_Data = data;
	io->io_Length = size;
	io->io_Actual = 0;
	io->io_TimeOut = IPP_TIMEOUT;
	io->io_AllowShortPackets = FALSE;
	io->io_AddZeroPackets = last;
	mask = out->MsgPortBit | reader->Endpoint->MsgPortBit | SIGBREAKF_CTRL_C;
	reader->Touched = TRUE;
	result = TRUE;

	SendIO( (PTR) io );

	while ( ! CheckIO( (PTR) io ) )
	{
		if ( ! ContinueUpload( reader ) )
		{
			// A reply can arrive after the data, before the final OUT terminator retires.
			if ( ( ! last ) || ( reader->End < 12 ) || ( memcmp( reader->Data, "HTTP/1.1 200", 12 ) ) )
			{
				result = FALSE;

				break;
			}
		}

		signals = Wait( mask );

		if ( signals & SIGBREAKF_CTRL_C )
		{
			reader->Interrupted = TRUE;
			result = FALSE;

			break;
		}
	}

	if ( ( ! result ) && ( ! CheckIO( (PTR) io ) ) )
	{
		AbortIO( (PTR) io );
	}
	else if ( ( last ) && ( ! reader->Interrupted ) )
	{
		result = TRUE;
	}

	WaitIO( (PTR) io );

	io->io_Data = NULL;

	return ( ( result ) && ( ! io->io_Error ) && ( io->io_Actual == size ) );
}

// --

static S32
Send( struct USB2_EPResource *out, struct IPPReader *reader, const struct IPPRequest *request )
{
	// The previous 921-byte maximum includes the 14-byte default job name.
	// Allow the added printer capabilities and optional request attributes.
	U8 body[921 - ( sizeof( "USB2 print job" ) - 1 ) + IPP_JOB_NAME_MAX +
		5 + sizeof( "output-bin" ) - 1 + 4 + IPP_LANGUAGE_MAX + IPP_OUTPUT_BIN_MAX +
		sizeof( "finishings" ) - 1 + IPP_FINISHINGS_MAX * ( 5 + 4 ) + 5 + sizeof( "job-priority" ) - 1 + 4 +
		5 + sizeof( "job-hold-until-supported" ) - 1 + 5 + sizeof( "job-hold-until" ) - 1 + IPP_KEYWORD_MAX +
		255 + 5 + sizeof( "page-ranges-supported" ) - 1 + sizeof( "page-ranges" ) - 1 + IPP_PAGE_RANGES_MAX * ( 5 + 8 )];
	U8 header[ sizeof( body ) + 104 ];
	U8 *chunk;
	U32 file_size;
	U32 ipp_size;
	U32 amount;
	S32 header_size;
	S32 result;

	file_size = request->FileSize;

	ipp_size = EncodeRequest( body, request );

	header_size = snprintf( (char *) header, sizeof( header ),
		"POST " IPP_PATH " HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/ipp\r\n"
		"Content-Length: %lu\r\n\r\n", (unsigned long) file_size + ipp_size );

	if ( ( header_size < 0 ) || ( (U32) header_size + ipp_size > sizeof( header ) ) )
	{
		return ( FALSE );
	}

	memcpy( header + header_size, body, ipp_size );

	header_size += ipp_size;

	chunk = file_size ? malloc( 16384 ) : NULL;

	if ( ( file_size ) && ( ! chunk ) )
	{
		return ( FALSE );
	}

	if ( ( reader->Endpoint->EndPointMax ) && ( reader->Endpoint->EndPointMax <= sizeof( reader->Data ) ) )
	{
		StartReply( reader );
	}

	result = SendChunk( out, reader, header, header_size, ! file_size );

	while ( ( result ) && ( file_size ) )
	{
		amount = file_size < 16384 ? file_size : 16384;

		result = ( fread( chunk, 1, amount, request->File ) == amount ) &&
			( SendChunk( out, reader, chunk, amount, amount == file_size ) );

		file_size -= amount;
	}

	if ( reader->Pending )
	{
		FinishReply( reader, ! result );
	}

	if ( reader->Interrupted )
	{
		SetSignal( SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C );
	}

	free( chunk );

	return ( result );
}

// --

static S32
Exchange( struct USB2_EPResource *in, struct USB2_EPResource *out, const struct IPPRequest *request, S32 *clean )
{
	struct IPPReader reader;
	enum IPPReply result;

	const char *action;
	U8 *reply;
	S32 size;
	S32 sent;

	memset( &reader, 0, sizeof( reader ) );

	reader.Endpoint = in;
	*clean = TRUE;

	reply = malloc( IPP_RESPONSE_MAX );

	if ( ! reply )
	{
		return ( FALSE );
	}

	result = IPP_REPLY_INVALID;

	sent = Send( out, &reader, request );

	if ( ( ! reader.Interrupted ) && ( ( sent ) || ( reader.End ) ) )
	{
		size = IPP_ReadResponse( &reader, reply, IPP_RESPONSE_MAX, request->RequestID );

		if ( ( size > 0 ) && ( ( sent ) || ( reply[2] == 4 ) || ( reply[2] == 5 ) ) )
		{
			result = IPP_Describe( reply, size, request );
		}
	}

	*clean = ( ! reader.Touched ) || ( ( sent ) && ( reader.Framed ) );

	action = IPP_JobAction( request->Operation );

	if ( ( request->File ) && ( result == IPP_REPLY_INVALID ) )
	{
		fputs( "Print job acceptance was not confirmed. Check the printer queue before retrying.\n", stderr );
	}
	else if ( ( action ) && ( result == IPP_REPLY_INVALID ) )
	{
		fprintf( stderr, "%s for job %u could not be confirmed. Check its state and reasons with status before retrying.\n",
			action, (unsigned) request->JobID );
	}
	else if ( ( request->Operation == IPP_IDENTIFY_PRINTER ) && ( result == IPP_REPLY_INVALID ) )
	{
		fputs( "Printer identification could not be confirmed. Check the printer before retrying.\n", stderr );
	}

	free( reply );

	return ( result == IPP_REPLY_OK );
}

// --

static void
RecoverIPP( struct USB2_Register *reg, U32 number, struct USB2_EPResource *in, struct USB2_EPResource *out )
{
	S32 reset;
	S32 input;
	S32 output;

	// Recover the interface stream without repeating the submitted IPP operation.
	reset = Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		2, 0, number, NULL, 0 );

	input = USB2_EPRes_Destall( in );

	output = USB2_EPRes_Destall( out );

	if ( ( reset != 0 ) || ( ! input ) || ( ! output ) )
	{
		fputs( "Could not recover the printer's USB stream. Reconnect it before retrying.\n", stderr );
	}
}

// --

static S32
RunIPP( struct USB2_Register *reg, struct LegacyTarget *target, struct IPPRequest *request )
{
	struct timespec time;
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U32 number;
	U8 previous;
	S32 result;
	S32 clean;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		fputs( "Could not generate an IPP request ID.\n", stderr );

		return ( FALSE );
	}

	request->RequestID = ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 ) % IPP_JOB_ID_MAX + 1;
	number = target->Interface.IFC_Num;

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, number, &previous, 1 ) != 1 )
	{
		return ( FALSE );
	}

	if ( ( previous != target->Alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, target->Alternate ) ) )
	{
		return ( FALSE );
	}

	result = FALSE;

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( in )
	{
		out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

		if ( out )
		{
			result = Exchange( in, out, request, &clean );

			if ( ! clean )
			{
				RecoverIPP( reg, number, in, out );
			}

			USB2_EPRes_Release( out );
		}

		USB2_EPRes_Release( in );
	}

	if ( ( previous != target->Alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, previous ) ) )
	{
		fputs( "Could not restore the printer's previous USB alternate setting.\n", stderr );
	}

	return ( result );
}

// --

static S32
ValidMediaType( const char *format )
{
	static const char tokens[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'+-.^`_|~";

	U32 length;

	if ( strlen( format ) > 255 )
	{
		return ( FALSE );
	}

	length = strspn( format, tokens );

	if ( ( ! length ) || ( format[length] != '/' ) )
	{
		return ( FALSE );
	}

	format += length + 1;
	length = strspn( format, tokens );

	if ( ! length )
	{
		return ( FALSE );
	}

	format += length;
	format += strspn( format, " \t" );

	// The printer validates any media-type parameters.
	return ( ( ! *format ) || ( *format == ';' ) );
}

// --

const char *
IPP_JobAction( enum IPPOperation operation )
{
	switch ( operation )
	{
		case IPP_CANCEL_JOB:
			return ( "Cancellation" );

		case IPP_HOLD_JOB:
			return ( "Hold request" );

		case IPP_RELEASE_JOB:
			return ( "Release request" );

		default:
			return ( NULL );
	}
}

// --

static enum IPPOperation
JobOperation( const char *name )
{
	if ( ! strcmp( name, "status" ) )
	{
		return ( IPP_GET_JOB_ATTRIBUTES );
	}

	if ( ! strcmp( name, "cancel" ) )
	{
		return ( IPP_CANCEL_JOB );
	}

	if ( ! strcmp( name, "hold" ) )
	{
		return ( IPP_HOLD_JOB );
	}

	if ( ! strcmp( name, "release" ) )
	{
		return ( IPP_RELEASE_JOB );
	}

	return ( 0 );
}

// --

static S32
DecodeOutputBinName( const char *input, char *name )
{
	const char *hex;
	const char *high;
	const char *low;

	U32 length;
	U8 byte;

	hex = "0123456789ABCDEF";
	length = 0;

	while ( ( *input ) && ( length < IPP_OUTPUT_BIN_MAX ) )
	{
		byte = *input++;

		if ( byte == '\\' )
		{
			if ( ( input[0] != 'x' ) || ( ! input[1] ) || ( ! input[2] ) )
			{
				return ( FALSE );
			}

			high = strchr( hex, toupper( (U8) input[1] ) );

			low = strchr( hex, toupper( (U8) input[2] ) );

			if ( ( ! high ) || ( ! low ) )
			{
				return ( FALSE );
			}

			byte = ( high - hex ) * 16 + ( low - hex );

			if ( ! byte )
			{
				return ( FALSE );
			}

			input += 3;
		}

		name[length++] = byte;
	}

	name[length] = 0;

	return ( ( ! *input ) && ( length ) && ( IPP_ValidJobName( (const U8 *) name, length ) ) );
}

// --

static U32
ReadPageNumber( const char **text )
{
	const char *cursor;
	U32 value;
	U32 digit;

	cursor = *text;
	value = 0;

	while( ( *cursor >= '0' ) && ( *cursor <= '9' ) )
	{
		digit = *cursor++ - '0';

		if ( value > ( IPP_JOB_ID_MAX - digit ) / 10 )
		{
			return ( 0 );
		}

		value = value * 10 + digit;
	}

	*text = cursor;

	return ( value );
}

// --

static S32
ReadPageRanges( struct IPPRequest *request, const char *text )
{
	struct IPPPageRange *range;

	U32 first;
	U32 last;
	U32 previous;

	previous = 0;

	if ( request->PageRangeCount )
	{
		return ( FALSE );
	}

	while( request->PageRangeCount < IPP_PAGE_RANGES_MAX )
	{
		first = ReadPageNumber( &text );
		last = first;

		if ( *text == '-' )
		{
			text++;

			last = ReadPageNumber( &text );
		}

		if ( ( first <= previous ) || ( last < first ) || ( ( *text ) && ( *text != ',' ) ) )
		{
			return ( FALSE );
		}

		range = &request->PageRanges[request->PageRangeCount++];
		range->First = first;
		range->Last = last;
		previous = last;

		if ( ! *text )
		{
			return ( TRUE );
		}

		text++;
	}

	return ( FALSE );
}

// --

static S32
ReadJobOptions( struct IPPRequest *request, int argc, char **argv )
{
	const char *option;
	const char *value;

	while ( argc )
	{
		option = argv[0];

		if ( ! strcmp( option, "--resolution" ) )
		{
			if ( ( argc < 4 ) || ( request->ResolutionUnit ) ||
				( ! Legacy_Number( argv[1], 0x7fffffffU, &request->Resolution[0] ) ) ||
				( ! Legacy_Number( argv[2], 0x7fffffffU, &request->Resolution[1] ) ) ||
				( ! request->Resolution[0] ) || ( ! request->Resolution[1] ) ||
				( ( strcmp( argv[3], "dpi" ) ) && ( strcmp( argv[3], "dpcm" ) ) ) )
			{
				fputs( "Specify --resolution once with two positive integers and dpi or dpcm.\n", stderr );

				return ( FALSE );
			}

			request->ResolutionUnit = ! strcmp( argv[3], "dpi" ) ? 3 : 4;
			argv += 4;
			argc -= 4;

			continue;
		}

		if ( argc < 2 )
		{
			fputs( "Missing value for IPP job option.\n", stderr );

			return ( FALSE );
		}

		value = argv[1];

		if ( ! strcmp( option, "--job-name" ) )
		{
			if ( ( request->JobName ) || ( ! IPP_ValidJobName( (const U8 *) value, strlen( value ) ) ) )
			{
				fputs( "Specify --job-name once with UTF-8 text up to 255 bytes.\n", stderr );

				return ( 0 );
			}

			request->JobName = value;
		}
		else if ( ( ! strcmp( option, "--output-bin" ) ) || ( ! strcmp( option, "--output-bin-name" ) ) )
		{
			S32 keyword;

			keyword = ! strcmp( option, "--output-bin" );

			if ( ( request->OutputBin ) || ( keyword ? ! IPP_Keyword( (const U8 *) value, strlen( value ) ) :
				 ! DecodeOutputBinName( value, request->OutputBinName ) ) )
			{
				fputs( "Choose one output bin with --output-bin KEYWORD or --output-bin-name NAME.\n", stderr );

				return ( FALSE );
			}

			request->OutputBin = keyword ? value : request->OutputBinName;
			request->OutputBinTag = keyword ? IPP_TAG_KEYWORD : IPP_TAG_NAME;
		}
		else if ( ! strcmp( option, "--output-bin-language" ) )
		{
			if ( ( request->OutputBinLanguage ) || ( ! IPP_Language( (const U8 *) value, strlen( value ) ) ) )
			{
				fputs( "Specify --output-bin-language once with an IPP natural-language tag.\n", stderr );

				return ( FALSE );
			}

			request->OutputBinLanguage = value;
		}
		else if ( ! strcmp( option, "--copies" ) )
		{
			if ( ( request->Copies ) || ( ! Legacy_Number( value, IPP_COPIES_MAX, &request->Copies ) ) || ( ! request->Copies ) )
			{
				fputs( "Specify --copies once with an integer from 1 to 2147483647.\n", stderr );

				return ( 0 );
			}
		}
		else if ( ! strcmp( option, "--page-ranges" ) )
		{
			if ( ! ReadPageRanges( request, value ) )
			{
				fputs( "Specify --page-ranges once with up to 16 ascending, nonoverlapping ranges such as 1-3,5,7-10.\n", stderr );

				return ( FALSE );
			}
		}
		else if ( ! strcmp( option, "--priority" ) )
		{
			if ( ( request->Priority ) || ( value[strspn( value, "0123456789" )] ) ||
				( ! Legacy_Number( value, IPP_PRIORITY_MAX, &request->Priority ) ) || ( ! request->Priority ) )
			{
				fputs( "Specify --priority once with a decimal integer from 1 to 100.\n", stderr );

				return ( FALSE );
			}
		}
		else if ( ! strcmp( option, "--sides" ) )
		{
			if ( ( request->Sides ) || ( ( strcmp( value, "one-sided" ) ) &&
				( strcmp( value, "two-sided-long-edge" ) ) && ( strcmp( value, "two-sided-short-edge" ) ) ) )
			{
				fputs( "Specify --sides once with one-sided, two-sided-long-edge, or two-sided-short-edge.\n", stderr );

				return ( 0 );
			}

			request->Sides = value;
		}
		else if ( ! strcmp( option, "--media" ) )
		{
			if ( ( request->Media ) || ( ! IPP_Keyword( (const U8 *) value, strlen( value ) ) ) )
			{
				fputs( "Specify --media once with a valid IPP media keyword (up to 255 bytes).\n", stderr );

				return ( 0 );
			}

			request->Media = value;
		}
		else if ( ! strcmp( option, "--quality" ) )
		{
			if ( request->Quality )
			{
				fputs( "Specify --quality once.\n", stderr );

				return ( 0 );
			}

			if ( ! strcmp( value, "draft" ) )
			{
				request->Quality = 3;
			}
			else if ( ! strcmp( value, "normal" ) )
			{
				request->Quality = 4;
			}
			else if ( ! strcmp( value, "high" ) )
			{
				request->Quality = 5;
			}
			else
			{
				fputs( "Specify draft, normal, or high for --quality.\n", stderr );

				return ( 0 );
			}
		}
		else if ( ! strcmp( option, "--color-mode" ) )
		{
			if ( ( request->ColorMode ) || ( ( strcmp( value, "monochrome" ) ) && ( strcmp( value, "color" ) ) ) )
			{
				fputs( "Specify --color-mode once with monochrome or color.\n", stderr );

				return ( 0 );
			}

			request->ColorMode = value;
		}
		else if ( ! strcmp( option, "--number-up" ) )
		{
			if ( ( request->NumberUp ) || ( value[strspn( value, "0123456789" )] ) ||
				( ! Legacy_Number( value, IPP_NUMBER_UP_MAX, &request->NumberUp ) ) || ( ! request->NumberUp ) )
			{
				fputs( "Specify --number-up once with a decimal integer from 1 to 2147483647.\n", stderr );

				return ( 0 );
			}
		}
		else if ( ! strcmp( option, "--finishings" ) )
		{
			U32 index;
			U32 finishing;

			if ( ( request->FinishingsCount == IPP_FINISHINGS_MAX ) || ( value[strspn( value, "0123456789" )] ) ||
				( ! Legacy_Number( value, 0x7fffffffU, &finishing ) ) || ( ! finishing ) )
			{
				fprintf( stderr, "Specify up to %u positive decimal --finishings values.\n", IPP_FINISHINGS_MAX );

				return ( FALSE );
			}

			for ( index = 0; index < request->FinishingsCount; index++ )
			{
				if ( request->Finishings[index] == finishing )
				{
					fputs( "Choose each --finishings value once.\n", stderr );

					return ( FALSE );
				}

				if ( ( finishing == IPP_FINISHINGS_NONE ) || ( request->Finishings[index] == IPP_FINISHINGS_NONE ) )
				{
					fputs( "The finishings value 3 (none) must be used alone.\n", stderr );

					return ( FALSE );
				}
			}

			request->Finishings[request->FinishingsCount++] = finishing;
		}
		else if ( ! strcmp( option, "--orientation" ) )
		{
			U32 index;

			for ( index = 0; index < IPP_ORIENTATION_COUNT; index++ )
			{
				if ( ! strcmp( value, IPP_OrientationNames[index] ) )
				{
					break;
				}
			}

			if ( ( request->Orientation ) || ( index == IPP_ORIENTATION_COUNT ) )
			{
				fputs( "Specify --orientation once with portrait, landscape, reverse-landscape, or reverse-portrait.\n", stderr );

				return ( 0 );
			}

			request->Orientation = IPP_ORIENTATION_FIRST + index;
		}
		else
		{
			fputs( "Unknown IPP job option.\n", stderr );

			return ( FALSE );
		}

		argv += 2;
		argc -= 2;
	}

	if ( ( request->OutputBinLanguage ) && ( request->OutputBinTag != IPP_TAG_NAME ) )
	{
		fputs( "--output-bin-language requires --output-bin-name.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
Legacy_IPP( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct IPPRequest request;

	FILE *file;

	const char *format;
	long size;
	S32 first_option;
	S32 result;

	memset( &request, 0, sizeof( request ) );

	if ( ( ! argc ) || ( ( argc == 1 ) && ( ! strcmp( argv[0], "info" ) ) ) )
	{
		request.Operation = IPP_GET_PRINTER_ATTRIBUTES;

		return ( RunIPP( reg, target, &request ) );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "identify" ) ) )
	{
		request.Operation = IPP_IDENTIFY_PRINTER;

		return ( RunIPP( reg, target, &request ) );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "supplies" ) ) )
	{
		request.Operation = IPP_GET_PRINTER_ATTRIBUTES;
		request.Supplies = TRUE;

		return ( RunIPP( reg, target, &request ) );
	}

	if ( ( ( argc == 1 ) || ( ( argc == 2 ) && ( ! strcmp( argv[1], "completed" ) ) ) ) &&
		( ! strcmp( argv[0], "jobs" ) ) )
	{
		request.Operation = IPP_GET_JOBS;
		request.CompletedJobs = argc == 2;

		return ( RunIPP( reg, target, &request ) );
	}

	request.Operation = argc == 2 ? JobOperation( argv[0] ) : 0;

	if ( ( argc == 3 ) && ( ! strcmp( argv[0], "hold" ) ) )
	{
		if ( ! IPP_Keyword( (const U8 *) argv[2], strlen( argv[2] ) ) )
		{
			fputs( "IPP hold period must be a valid IPP keyword.\n", stderr );

			return ( FALSE );
		}

		request.Operation = IPP_HOLD_JOB;
		request.HoldUntil = argv[2];
	}

	if ( request.Operation )
	{
		if ( ( ! Legacy_Number( argv[1], IPP_JOB_ID_MAX, &request.JobID ) ) || ( ! request.JobID ) )
		{
			fputs( "IPP job ID must be an integer from 1 to 2147483647.\n", stderr );

			return ( FALSE );
		}

		return ( RunIPP( reg, target, &request ) );
	}

	if ( ( argc >= 2 ) && ( ! strcmp( argv[0], "validate" ) ) )
	{
		format = argv[1];

		if ( ! ValidMediaType( format ) )
		{
			fputs( "Validate requires a MIME type such as application/pdf (up to 255 bytes).\n", stderr );

			return ( FALSE );
		}

		if ( ! ReadJobOptions( &request, argc - 2, argv + 2 ) )
		{
			return ( FALSE );
		}

		request.Operation = IPP_VALIDATE_JOB;
		request.Format = format;

		return ( RunIPP( reg, target, &request ) );
	}

	if ( ( argc < 2 ) || ( strcmp( argv[0], "print" ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! strcmp( argv[1], "--job-name" ) ) || ( ! strcmp( argv[1], "--copies" ) ) || ( ! strcmp( argv[1], "--sides" ) ) ||
		( ! strcmp( argv[1], "--media" ) ) || ( ! strcmp( argv[1], "--quality" ) ) ||
		( ! strcmp( argv[1], "--resolution" ) ) || ( ! strcmp( argv[1], "--color-mode" ) ) ||
		( ! strcmp( argv[1], "--number-up" ) ) || ( ! strcmp( argv[1], "--orientation" ) ) ||
		( ! strcmp( argv[1], "--output-bin" ) ) || ( ! strcmp( argv[1], "--output-bin-name" ) ) ||
		( ! strcmp( argv[1], "--output-bin-language" ) ) || ( ! strcmp( argv[1], "--finishings" ) ) ||
		( ! strcmp( argv[1], "--priority" ) ) || ( ! strcmp( argv[1], "--page-ranges" ) ) )
	{
		fputs( "Print requires a file path before the job options.\n", stderr );

		return ( FALSE );
	}

	first_option = 2;
	format = "application/pdf";

	if ( ( argc > 2 ) && ( ( strncmp( argv[2], "--", 2 ) ) || ( ValidMediaType( argv[2] ) ) ) )
	{
		format = argv[2];
		first_option++;
	}

	if ( ( ! ValidMediaType( format ) ) ||
		( ! ReadJobOptions( &request, argc - first_option, argv + first_option ) ) )
	{
		return ( FALSE );
	}

	file = fopen( argv[1], "rb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( ! fseek( file, 0, SEEK_END ) )
	{
		size = ftell( file );

		if ( ( size > 0 ) && ( ! fseek( file, 0, SEEK_SET ) ) )
		{
			request.Operation = IPP_PRINT_JOB;
			request.File = file;
			request.FileSize = size;
			request.Format = format;

			result = RunIPP( reg, target, &request );
		}
	}

	fclose( file );

	return ( result );
}

// --
