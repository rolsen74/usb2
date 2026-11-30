
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "IPP.h"

// --

#define IPP_PRINT_JOB 0x02
#define IPP_GET_PRINTER_ATTRIBUTES 0x0b

static const char *const PrinterAttributes[] =
{
	"printer-name",
	"printer-make-and-model",
	"printer-state",
	"printer-state-reasons",
	"printer-is-accepting-jobs",
	"document-format-supported",
	"ipp-versions-supported"
};

// --

static U8 *
Attribute( U8 *data, U8 format, const char *name, const char *value )
{
	U32 length;

	*data++ = format;

	length = strlen( name );

	*data++ = length >> 8;
	*data++ = length;

	memcpy( data, name, length );

	data += length;

	length = strlen( value );

	*data++ = length >> 8;
	*data++ = length;

	memcpy( data, value, length );

	return ( data + length );
}

// --

static U32
EncodeRequest( U8 *body, const char *format )
{
	U8 *data;
	U32 idx;

	body[0] = 1;
	body[1] = 1;
	body[2] = 0;
	body[3] = format ? IPP_PRINT_JOB : IPP_GET_PRINTER_ATTRIBUTES;
	body[4] = 0;
	body[5] = 0;
	body[6] = 0;
	body[7] = IPP_REQUEST_ID;
	body[8] = 1;

	data = Attribute( body + 9, 0x47, "attributes-charset", "utf-8" );

	data = Attribute( data, 0x48, "attributes-natural-language", "en" );

	data = Attribute( data, 0x45, "printer-uri", "ipp://localhost" IPP_PATH );

	if ( format )
	{
		data = Attribute( data, 0x42, "job-name", "USB2 print job" );

		data = Attribute( data, 0x49, "document-format", format );
	}
	else
	{
		for ( idx = 0; idx < sizeof( PrinterAttributes ) / sizeof( *PrinterAttributes ); idx++ )
		{
			data = Attribute( data, 0x44, idx ? "" : "requested-attributes", PrinterAttributes[idx] );
		}
	}

	*data++ = 3;

	return ( data - body );
}

// --

static S32
Send( struct USB2_EPResource *out, FILE *file, U32 file_size, const char *format )
{
	U8 body[512];
	U8 header[768];
	U8 *chunk;
	U32 ipp_size;
	U32 amount;
	S32 header_size;
	S32 result;

	ipp_size = EncodeRequest( body, format );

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

	out->IORequests[0]->io_AddZeroPackets = ! file_size;

	result = Legacy_BulkTransferTimeout( out, header, header_size, FALSE, IPP_TIMEOUT ) == header_size;

	while ( ( result ) && ( file_size ) )
	{
		amount = file_size < 16384 ? file_size : 16384;
		out->IORequests[0]->io_AddZeroPackets = amount == file_size;

		result = ( fread( chunk, 1, amount, file ) == amount ) &&
			( Legacy_BulkTransferTimeout( out, chunk, amount, FALSE, IPP_TIMEOUT ) == (S32) amount );

		file_size -= amount;
	}

	free( chunk );

	return ( result );
}

// --

static void
PrintText( const U8 *text, U32 length )
{
	U32 idx;

	for ( idx = 0; idx < length; idx++ )
	{
		putchar( ( text[idx] >= 32 ) && ( text[idx] != 127 ) ? text[idx] : '?' );
	}
}

// --

static S32
Describe( const U8 *data, U32 size, S32 print )
{
	const U8 *limit;
	const U8 *name;

	U32 name_length;
	U32 length;
	U32 status;
	U8 group;
	U8 type;

	if ( ( size < 9 ) || ( ( data[0] != 1 ) && ( data[0] != 2 ) ) ||
		( data[4] ) || ( data[5] ) || ( data[6] ) || ( data[7] != IPP_REQUEST_ID ) )
	{
		return ( FALSE );
	}

	status = ( (U32) data[2] << 8 ) | data[3];

	if ( status >= 0x100 )
	{
		fprintf( stderr, "Printer returned IPP status 0x%04X.\n", (unsigned) status );

		return ( FALSE );
	}

	limit = data + size;
	data += 8;
	group = 0;
	name = NULL;
	name_length = 0;

	while ( data < limit )
	{
		type = *data++;

		if ( type == 3 )
		{
			if ( ( data != limit ) || ( ! group ) )
			{
				return ( FALSE );
			}

			if ( print )
			{
				printf( "Print job accepted (IPP status 0x%04X).\n", (unsigned) status );
			}

			return ( TRUE );
		}

		if ( type < 0x10 )
		{
			group = type;
			name = NULL;

			continue;
		}

		if ( ( ! group ) || ( limit - data < 4 ) )
		{
			return ( FALSE );
		}

		length = ( (U32) data[0] << 8 ) | data[1];
		data += 2;

		if ( length > (U32) ( limit - data - 2 ) )
		{
			return ( FALSE );
		}

		if ( length )
		{
			name = data;
			name_length = length;
			data += length;
		}

		length = ( (U32) data[0] << 8 ) | data[1];
		data += 2;

		if ( ( ! name ) || ( length > (U32) ( limit - data ) ) )
		{
			return ( FALSE );
		}

		if ( ( group == 4 ) || ( group == 2 ) )
		{
			if ( ( ( type == 0x21 ) || ( type == 0x23 ) ) && ( length == 4 ) )
			{
				PrintText( name, name_length );

				printf( " %u\n", (unsigned) ( ( (U32) data[0] << 24 ) | ( (U32) data[1] << 16 ) |
					( (U32) data[2] << 8 ) | data[3] ) );
			}
			else if ( ( type == 0x22 ) && ( length == 1 ) )
			{
				PrintText( name, name_length );

				puts( data[0] ? " yes" : " no" );
			}
			else if ( ( type >= 0x41 ) && ( type <= 0x49 ) )
			{
				PrintText( name, name_length );

				putchar( ' ' );

				PrintText( data, length );

				putchar( '\n' );
			}
		}

		data += length;
	}

	return ( FALSE );
}

// --

static S32
Exchange( struct USB2_EPResource *in, struct USB2_EPResource *out, FILE *file, U32 file_size, const char *format )
{
	U8 *reply;
	S32 size;
	S32 result;

	reply = malloc( IPP_RESPONSE_MAX );

	if ( ! reply )
	{
		return ( FALSE );
	}

	result = FALSE;

	if ( Send( out, file, file_size, format ) )
	{
		size = IPP_ReadResponse( in, reply, IPP_RESPONSE_MAX );

		result = ( size > 0 ) && ( Describe( reply, size, file != NULL ) );
	}

	if ( ( file ) && ( ! result ) )
	{
		fputs( "Print job acceptance was not confirmed. Check the printer queue before retrying.\n", stderr );
	}

	free( reply );

	return ( result );
}

// --

static S32
RunIPP( struct USB2_Register *reg, struct LegacyTarget *target, FILE *file, U32 file_size, const char *format )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;

	U32 number;
	U8 previous;
	S32 result;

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
			result = Exchange( in, out, file, file_size, format );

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

S32
Legacy_IPP( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	FILE *file;

	const char *format;
	long size;
	S32 result;

	if ( ( ! argc ) || ( ( argc == 1 ) && ( ! strcmp( argv[0], "info" ) ) ) )
	{
		return ( RunIPP( reg, target, NULL, 0, NULL ) );
	}

	if ( ( argc < 2 ) || ( argc > 3 ) || ( strcmp( argv[0], "print" ) ) )
	{
		return ( FALSE );
	}

	format = argc == 3 ? argv[2] : "application/pdf";

	if ( ( ! strchr( format, '/' ) ) || ( strlen( format ) > 127 ) )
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
			result = RunIPP( reg, target, file, size, format );
		}
	}

	fclose( file );

	return ( result );
}

// --
