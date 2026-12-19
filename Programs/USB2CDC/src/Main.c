
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dos.h>
#include <proto/exec.h>
#include <interfaces/usb2cdc.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../inc_Private/usb2_cdc_isdn.h"

// --

#define CDC_LIST_CAPACITY 64

void ShowISDNDescriptor( const U8 *desc );
void ShowISDNEndpoint( const U8 *desc );
S32 StreamISO( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, const struct USB2_CDCCommand *command,
	const char *out_path, const char *in_path );

static const char *const ResultNames[] =
{
	"success",
	"interface has disconnected",
	"invalid command arguments",
	"out of memory",
	"USB transfer failed",
	"operation is unsupported for this subclass or request layout",
	"output buffer is too small",
	"stream cancelled",
	"interface is streaming",
	"the controller could not keep the isochronous schedule continuous"
};

// --

static S32
Number( const char *text, U32 limit, U32 *value )
{
	char *end;
	unsigned long number;

	errno = 0;
	number = strtoul( text, &end, ( text[0] == '0' && ( text[1] == 'x' || text[1] == 'X' ) ) ? 16 : 10 );

	if ( ( errno ) || ( text == end ) || ( *end ) || ( number > limit ) || ( *text == '-' ) )
	{
		return ( FALSE );
	}

	*value = number;

	return ( TRUE );
}

// --

static S32
Selector( const char *text, USB2_ID *function, U32 *interface )
{
	char *end;
	unsigned long long id;

	if ( ( text[0] < '0' ) || ( text[0] > '9' ) )
	{
		return ( FALSE );
	}

	errno = 0;

	id = strtoull( text, &end, 10 );

	if ( ( errno ) || ( ! id ) || ( *end != ':' ) || ( end[1] < '0' ) || ( end[1] > '9' ) ||
		( ! Number( end + 1, 255, interface ) ) )
	{
		return ( FALSE );
	}

	*function = id;

	return ( TRUE );
}

// --

static void
Usage( void )
{
	puts( "USB2CDC list\n"
		"USB2CDC descriptors DEVICE FILE\n"
		"USB2CDC members DEVICE\n"
		"USB2CDC read DEVICE REQUEST VALUE LENGTH FILE\n"
		"USB2CDC write DEVICE REQUEST VALUE [FILE]\n"
		"USB2CDC notify DEVICE FILE [ENDPOINT]\n"
		"USB2CDC send DEVICE INTERFACE ALTERNATE FILE\n"
		"USB2CDC send-wrapper DEVICE INTERFACE ALTERNATE FILE\n"
		"USB2CDC receive-wrapper DEVICE INTERFACE ALTERNATE LIMIT FILE\n"
		"USB2CDC receive DEVICE INTERFACE ALTERNATE LENGTH FILE\n"
		"USB2CDC iso-info DEVICE INTERFACE ALTERNATE in|out\n"
		"USB2CDC receive-iso DEVICE INTERFACE ALTERNATE PACKETS FILE\n"
		"USB2CDC send-iso DEVICE INTERFACE ALTERNATE PACKETS FILE\n"
		"USB2CDC duplex-iso DEVICE INTERFACE ALTERNATE PACKETS BATCHES SEND_FILE RECEIVE_FILE\n"
		"USB2CDC stream-iso DEVICE INTERFACE ALTERNATE PACKETS SEND_FILE RECEIVE_FILE\n"
		"USB2CDC stream-iso-in DEVICE INTERFACE ALTERNATE PACKETS RECEIVE_FILE\n"
		"USB2CDC stream-iso-out DEVICE INTERFACE ALTERNATE PACKETS SEND_FILE\n"
		"USB2CDC stream-iso-split DEVICE IN_INTERFACE IN_ALT OUT_INTERFACE OUT_ALT PACKETS SEND_FILE RECEIVE_FILE\n"
		"USB2CDC stream-atm DEVICE INTERFACE ALTERNATE PACKETS RECEIVE_FILE\n"
		"USB2CDC activate DEVICE INTERFACE ALTERNATE\n"
		"USB2CDC idle DEVICE\n"
		"DEVICE is the FUNCTION:INTERFACE selector from USB2CDC list." );
}

// --

static S32
Save( const char *path, const U8 *data, U32 length )
{
	FILE *file;

	S32 written;

	file = fopen( path, "wb" );

	if ( ! file )
	{
		return ( FALSE );
	}

	written = fwrite( data, 1, length, file ) == length;

	return ( ( fclose( file ) == 0 ) && ( written ) );
}

// --

static U8 *
Load( const char *path, U32 limit, U32 *size )
{
	FILE *file;

	U8 *bytes;
	long length;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( NULL );
	}

	bytes = NULL;

	if ( ! fseek( file, 0, SEEK_END ) )
	{
		length = ftell( file );

		if ( ( length >= 0 ) && ( (unsigned long) length <= limit ) &&
			( ! fseek( file, 0, SEEK_SET ) ) )
		{
			bytes = malloc( length ? length : 1 );

			if ( bytes )
			{
				if ( fread( bytes, 1, length, file ) == (size_t) length )
				{
					*size = length;
				}
				else
				{
					free( bytes );

					bytes = NULL;
				}
			}
		}
	}

	fclose( file );

	return ( bytes );
}

// --

static S32
Report( S32 result )
{
	if ( result )
	{
		fprintf( stderr, "USB2CDC: %s.\n",
			(unsigned) result < sizeof( ResultNames ) / sizeof( ResultNames[0] ) ? ResultNames[result] : "unknown error" );
	}

	return ( result );
}

// --

static S32
Transfer( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, struct USB2_CDCCommand *command,
	const char *path, U32 length )
{
	U8 *data;
	U32 actual;
	S32 write;
	S32 result;

	write = ( command->Operation == USB2_CDC_WRITE ) || ( command->Operation == USB2_CDC_SEND ) ||
		( command->Operation == USB2_CDC_ISO_SEND ) || ( command->Operation == USB2_CDC_WRAPPER_SEND );
	data = NULL;

	if ( ( write ) && ( path ) )
	{
		data = Load( path, ( ( target->SubClass == 0x05 ) && ( command->Operation == USB2_CDC_SEND ) ) ?
			USB2_CDC_MAX_CAPI_TRANSFER : USB2_CDC_MAX_TRANSFER, &length );

		if ( ! data )
		{
			perror( path );

			return ( USB2_CDC_IO_ERROR );
		}
	}
	else if ( length )
	{
		data = malloc( length );

		if ( ! data )
		{
			return ( Report( USB2_CDC_NO_MEMORY ) );
		}
	}

	result = cdc->Control( target, command, data, length, &actual );

	if ( ( result == USB2_CDC_SHORT_BUFFER ) &&
		( ( target->SubClass == 0x05 ) || ( target->SubClass == 0x07 ) ) &&
		( command->Operation == USB2_CDC_RECEIVE ) )
	{
		fprintf( stderr, "USB2CDC: %s needs %u bytes.\n",
			target->SubClass == 0x05 ? "CAPI message" : "ATM data", (unsigned) actual );
	}

	if ( ( result == USB2_CDC_SHORT_BUFFER ) && ( command->Operation == USB2_CDC_WRAPPER_RECEIVE ) )
	{
		fprintf( stderr, "USB2CDC: the wrapper needs %u bytes.\n", (unsigned) actual );
	}

	if ( ( ! result ) && ( ! write ) && ( path ) && ( ! Save( path, data, actual ) ) )
	{
		perror( path );

		result = USB2_CDC_IO_ERROR;
	}

	free( data );

	return ( Report( result ) );
}

// --

static S32
ISOInfo( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, struct USB2_CDCCommand *command,
	S32 read, U32 *stride, U32 *capacity )
{
	U8 info[USB2_CDC_ISO_INFO_SIZE];
	U32 actual;
	S32 result;

	command->Operation = USB2_CDC_ISO_INFO;
	command->Request = read ? EPADR_Dir_In : EPADR_Dir_Out;

	result = cdc->Control( target, command, info, sizeof( info ), &actual );

	if ( result )
	{
		return ( result );
	}

	if ( actual != sizeof( info ) )
	{
		return ( USB2_CDC_IO_ERROR );
	}

	*stride = info[0] | ( (U32) info[1] << 8 );
	*capacity = info[2] | ( (U32) info[3] << 8 );

	return ( ( *stride && *capacity ) ? USB2_CDC_OK : USB2_CDC_IO_ERROR );
}

// --

static S32
TransferISO( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, int argc, char **argv )
{
	struct USB2_CDCCommand command;

	U32 interface;
	U32 alternate;
	U32 count;
	U32 stride;
	U32 capacity;
	S32 query;
	S32 read;
	S32 result;

	query = ! strcmp( argv[1], "iso-info" );
	read = ! strcmp( argv[1], "receive-iso" );
	count = 0;

	if ( ( argc != ( query ? 6 : 7 ) ) ||
		( ! Number( argv[3], 255, &interface ) ) || ( ! Number( argv[4], 255, &alternate ) ) )
	{
		Usage();

		return ( USB2_CDC_BAD_ARGUMENT );
	}

	if ( query )
	{
		read = ! strcmp( argv[5], "in" );

		if ( ( ! read ) && ( strcmp( argv[5], "out" ) ) )
		{
			Usage();

			return ( USB2_CDC_BAD_ARGUMENT );
		}
	}
	else if ( ( ! Number( argv[5], USB2_CDC_MAX_ISO_PACKETS, &count ) ) || ( ! count ) )
	{
		return ( Report( USB2_CDC_BAD_ARGUMENT ) );
	}

	command = (struct USB2_CDCCommand) { .DataInterface = interface, .Alternate = alternate };

	result = ISOInfo( cdc, target, &command, read, &stride, &capacity );

	if ( result )
	{
		return ( Report( result ) );
	}

	if ( query )
	{
		printf( "Isochronous %s stride %u bytes, payload capacity %u bytes per interval.\n",
			read ? "IN" : "OUT", (unsigned) stride, (unsigned) capacity );

		return ( USB2_CDC_OK );
	}

	if ( count > USB2_CDC_MAX_TRANSFER / ( 2 + stride ) )
	{
		return ( Report( USB2_CDC_BAD_ARGUMENT ) );
	}

	command.Operation = read ? USB2_CDC_ISO_RECEIVE : USB2_CDC_ISO_SEND;
	command.Request = 0;
	command.Value = count;

	return ( Transfer( cdc, target, &command, argv[6], count * ( 2 + stride ) ) );
}

// --

static S32
TransferDuplex( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, int argc, char **argv )
{
	struct USB2_CDCCommand command;

	U8 *outgoing;
	U8 *data;
	U32 interface;
	U32 alternate;
	U32 count;
	U32 batches;
	U32 in_stride;
	U32 out_stride;
	U32 capacity;
	U32 intervals;
	U32 out_size;
	U32 length;
	U32 actual;
	S32 result;

	if ( ( argc != 9 ) || ( ! Number( argv[3], 255, &interface ) ) || ( ! Number( argv[4], 255, &alternate ) ) ||
		( ! Number( argv[5], USB2_CDC_MAX_ISO_PACKETS, &count ) ) || ( ! count ) ||
		( ! Number( argv[6], 255, &batches ) ) || ( ! batches ) )
	{
		Usage();

		return ( USB2_CDC_BAD_ARGUMENT );
	}

	command = (struct USB2_CDCCommand) { .DataInterface = interface, .Alternate = alternate };

	result = ISOInfo( cdc, target, &command, TRUE, &in_stride, &capacity );

	if ( result )
	{
		return ( Report( result ) );
	}

	result = ISOInfo( cdc, target, &command, FALSE, &out_stride, &capacity );

	if ( result )
	{
		return ( Report( result ) );
	}

	intervals = count * batches;

	if ( intervals > USB2_CDC_MAX_ISO_DUPLEX / ( 4 + in_stride + out_stride ) )
	{
		return ( Report( USB2_CDC_BAD_ARGUMENT ) );
	}

	out_size = intervals * ( 2 + out_stride );
	length = intervals * ( 4 + in_stride + out_stride );
	actual = 0;
	errno = 0;

	outgoing = Load( argv[7], out_size, &actual );

	if ( ( ! outgoing ) || ( actual != out_size ) )
	{
		if ( errno )
		{
			perror( argv[7] );
		}
		else
		{
			fprintf( stderr, "USB2CDC: send file must contain %u bytes.\n", (unsigned) out_size );
		}

		free( outgoing );

		return ( USB2_CDC_BAD_ARGUMENT );
	}

	data = realloc( outgoing, length );

	if ( ! data )
	{
		free( outgoing );

		return ( Report( USB2_CDC_NO_MEMORY ) );
	}

	command.Operation = USB2_CDC_ISO_DUPLEX;
	command.Request = batches;
	command.Value = count;

	result = cdc->Control( target, &command, data, length, &actual );

	if ( ! result )
	{
		if ( actual != length )
		{
			result = USB2_CDC_IO_ERROR;
		}
		else if ( ! Save( argv[8], data + out_size, length - out_size ) )
		{
			perror( argv[8] );

			result = USB2_CDC_IO_ERROR;
		}
	}

	free( data );

	return ( Report( result ) );
}

// --

static void
PrintGUID( const U8 *guid )
{
	U32 index;

	for ( index = 0; index < 16; index++ )
	{
		if ( ( index == 4 ) || ( index == 6 ) || ( index == 8 ) || ( index == 10 ) )
		{
			putchar( '-' );
		}

		printf( "%02X", (unsigned) guid[index] );
	}
}

// --

static S32
ShowMembers( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target )
{
	struct CDCISDNTopology topology;
	struct USB2_CDCCommand command;

	const U8 *desc;
	U8 *data;
	U8 members[256];
	U32 size;
	U32 offset;
	U32 length;
	U32 member;
	U32 byte;
	S32 selected;
	S32 found;
	S32 result;
	S32 model_found;
	S32 isdn;

	isdn = target->SubClass == 0x04;

	data = malloc( USB2_CDC_MAX_TRANSFER );

	if ( ! data )
	{
		return ( Report( USB2_CDC_NO_MEMORY ) );
	}

	command = (struct USB2_CDCCommand) { .Operation = USB2_CDC_DESCRIPTORS };

	result = cdc->Control( target, &command, data, USB2_CDC_MAX_TRANSFER, &size );

	if ( result )
	{
		free( data );

		return ( Report( result ) );
	}

	if ( size > USB2_CDC_MAX_TRANSFER )
	{
		free( data );

		return ( Report( USB2_CDC_IO_ERROR ) );
	}

	memset( members, 0, sizeof( members ) );

	if ( isdn )
	{
		if ( ! CDC_ISDNTopology( data, size, target->InterfaceNumber, &topology ) )
		{
			fputs( "Invalid ISDN configuration descriptors.\n", stderr );

			free( data );

			return ( USB2_CDC_IO_ERROR );
		}

		memcpy( members, topology.Members, sizeof( members ) );
	}

	selected = FALSE;
	found = FALSE;
	model_found = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( desc[2] == target->InterfaceNumber ) && ( ! desc[3] );
			model_found = FALSE;
		}
		else if ( ( selected ) && ( target->SubClass == 0x0a ) && ( desc[1] == 0x24 ) && ( length < 3 ) )
		{
			break;
		}
		else if ( ( selected ) && ( desc[1] == 0x24 ) && ( length >= 3 ) )
		{
			if ( isdn )
			{
				ShowISDNDescriptor( desc );
			}
			else if ( ( target->SubClass == 0x0a ) && ( desc[2] == 0x12 ) )
			{
				if ( ( length != 21 ) || ( model_found ) )
				{
					break;
				}

				fputs( "MDLM model ", stdout );

				PrintGUID( desc + 5 );

				putchar( '\n' );

				model_found = TRUE;
			}
			else if ( ( target->SubClass == 0x0a ) && ( desc[2] == 0x13 ) )
			{
				if ( ( length < 4 ) || ( ! model_found ) )
				{
					break;
				}

				printf( "MDLM detail type 0x%02X", (unsigned) desc[3] );

				for ( byte = 4; byte < length; byte++ )
				{
					printf( " %02X", (unsigned) desc[byte] );
				}

				putchar( '\n' );
			}
			else if ( ( target->SubClass == 0x01 ) && ( desc[2] == 0x03 ) && ( length >= 4 ) )
			{
				printf( "Direct Line capabilities 0x%02X%s%s%s\n", (unsigned) desc[3],
					( desc[3] & 0x01 ) ? ", pulse dialing" : "",
					( desc[3] & 0x02 ) ? ", auxiliary jack" : "",
					( desc[3] & 0x04 ) ? ", extra pulse release required" : "" );
			}
			else if ( ( desc[2] == 0x06 ) && ( length >= 5 ) && ( desc[3] == target->InterfaceNumber ) )
			{
				for ( member = 4; member < length; member++ )
				{
					members[desc[member]] = TRUE;
				}
			}
			else if ( ( target->SubClass == 0x08 ) && ( desc[2] == 0x11 ) && ( length >= 5 ) )
			{
				printf( "Handset specification %X.%02X\n", (unsigned) desc[4], (unsigned) desc[3] );
			}
			else if ( ( target->SubClass == 0x05 ) && ( desc[2] == 0x0e ) && ( length == 4 ) )
			{
				printf( "CAPI model %s\n", ( desc[3] & 1 ) ? "intelligent" : "simple" );
			}
			else if ( ( target->SubClass == 0x03 ) && ( desc[2] == 0x18 ) && ( length == 7 ) )
			{
				printf( "Telephone encapsulated command limit %u bytes\n", (unsigned) ( desc[5] | ( desc[6] << 8 ) ) );
			}
			else if ( ( target->SubClass == 0x09 ) && ( desc[2] == 0x14 ) && ( length == 7 ) )
			{
				printf( "Device Management encapsulated command limit %u bytes\n",
					(unsigned) ( desc[5] | ( desc[6] << 8 ) ) );
			}
			else if ( ( ( target->SubClass == 0x03 ) || ( target->SubClass == 0x09 ) ) && ( target->Protocol == 0xfe ) &&
				( desc[2] == 0x16 ) && ( length == 22 ) )
			{
				fputs( "External command set ", stdout );

				PrintGUID( desc + 6 );

				putchar( '\n' );
			}
			else if ( ( target->SubClass == 0x0b ) && ( desc[2] == 0x19 ) &&
				( length == 22 ) && ( ! ( desc[3] & 0xfe ) ) )
			{
				printf( "OBEX %s, service version 0x%04X, UUID ",
					( desc[3] & 1 ) ? "client" : "server", (unsigned) ( desc[20] | ( desc[21] << 8 ) ) );

				PrintGUID( desc + 4 );

				putchar( '\n' );
			}
			else if ( ( target->SubClass == 0x07 ) && ( desc[2] == 0x10 ) && ( length == 12 ) )
			{
				printf( "ATM format bits 0x%02X, statistics bits 0x%02X, ESI string index %u\n",
					(unsigned) desc[4], (unsigned) desc[5], (unsigned) desc[3] );
				printf( "ATM segment limits Type 2 %u bytes, Type 3 %u bytes, maximum VCs %u\n",
					(unsigned) ( desc[6] | ( desc[7] << 8 ) ), (unsigned) ( desc[8] | ( desc[9] << 8 ) ),
					(unsigned) ( desc[10] | ( desc[11] << 8 ) ) );
			}
		}
	}

	if ( ( target->SubClass == 0x0a ) && ( offset != size ) )
	{
		free( data );

		return ( Report( USB2_CDC_IO_ERROR ) );
	}

	command.Operation = USB2_CDC_DATA_MEMBERS;

	result = cdc->Control( target, &command, members, sizeof( members ), NULL );

	if ( ( result ) && ( result != USB2_CDC_UNSUPPORTED ) )
	{
		free( data );

		return ( Report( result ) );
	}

	selected = FALSE;

	for ( offset = 0; offset + 2 <= size; offset += length )
	{
		desc = data + offset;
		length = desc[0];

		if ( ( length < 2 ) || ( length > size - offset ) )
		{
			break;
		}

		if ( desc[1] == DSCTYPE_Interface )
		{
			selected = ( length >= 9 ) && ( members[desc[2]] ) && ( desc[2] != target->InterfaceNumber );

			if ( selected )
			{
				printf( "Interface %u, alternate %u, class %02X %02X %02X, endpoints %u\n",
					(unsigned) desc[2], (unsigned) desc[3], (unsigned) desc[5],
					(unsigned) desc[6], (unsigned) desc[7], (unsigned) desc[4] );

				found = TRUE;
			}
		}
		else if ( ( ( isdn ) || ( target->SubClass == 0x07 ) ) && ( selected ) && ( desc[1] == DSCTYPE_EndPoint ) && ( length >= 7 ) )
		{
			ShowISDNEndpoint( desc );
		}
	}

	free( data );

	if ( ! found )
	{
		puts( "No subordinate interfaces listed in the CDC Union descriptor." );
	}

	return ( USB2_CDC_OK );
}

// --

static S32
SelectInterface( struct USB2CDCIFace *cdc, int argc, char **argv, struct USB2_CDCInfo *target )
{
	struct USB2_CDCInfo local[CDC_LIST_CAPACITY];
	struct USB2_CDCInfo *interfaces;
	struct USB2_CDCInfo *entry;

	USB2_ID function;
	U32 number;
	U32 capacity;
	U32 count;
	U32 index;
	S32 list;
	S32 truncated;
	S32 result;

	list = ( argc == 1 ) || ( ( argc == 2 ) && ( ! strcmp( argv[1], "list" ) ) );
	function = 0;
	number = 0;
	capacity = CDC_LIST_CAPACITY;
	interfaces = local;

	if ( ( ! list ) && ( ( argc < 3 ) || ( ! Selector( argv[2], &function, &number ) ) ) )
	{
		fputs( "USB2CDC: select a FUNCTION:INTERFACE value from USB2CDC list.\n", stderr );

		return ( RETURN_FAIL );
	}

	count = cdc->GetInterfaces( interfaces, capacity );

	if ( ( count > capacity ) && ( count <= SIZE_MAX / sizeof( *interfaces ) ) )
	{
		interfaces = malloc( count * sizeof( *interfaces ) );

		if ( interfaces )
		{
			capacity = count;

			count = cdc->GetInterfaces( interfaces, capacity );
		}
		else
		{
			interfaces = local;
		}
	}

	truncated = count > capacity;

	if ( truncated )
	{
		fprintf( stderr, "USB2CDC: interface list truncated to %u of %u entries.\n",
			(unsigned) capacity, (unsigned) count );

		count = capacity;
	}

	result = RETURN_FAIL;

	if ( list )
	{
		for ( index = 0; index < count; index++ )
		{
			entry = &interfaces[index];

			printf( "%llu:%u  %04X:%04X  02 %02X %02X  interface %u\n",
				(unsigned long long) entry->FunctionID, (unsigned) entry->InterfaceNumber,
				(unsigned) entry->VendorID, (unsigned) entry->ProductID,
				(unsigned) entry->SubClass, (unsigned) entry->Protocol,
				(unsigned) entry->InterfaceNumber );
		}

		if ( ! count )
		{
			puts( "No bound CDC control interfaces found." );
		}

		result = ( ( count ) && ( ! truncated ) ) ? RETURN_OK : RETURN_WARN;
	}
	else
	{
		for ( index = 0; index < count; index++ )
		{
			entry = &interfaces[index];

			if ( ( entry->FunctionID == function ) && ( entry->InterfaceNumber == number ) )
			{
				*target = *entry;
				result = RETURN_OK;

				break;
			}
		}

		if ( result )
		{
			fputs( "USB2CDC: selected interface was not found. Run USB2CDC list again.\n", stderr );
		}
	}

	if ( interfaces != local )
	{
		free( interfaces );
	}

	return ( result );
}

// --

static S32
RunStream( struct USB2CDCIFace *cdc, const struct USB2_CDCInfo *target, int argc, char **argv )
{
	struct USB2_CDCCommand command;

	const char *out_path;
	const char *in_path;
	U32 interface;
	U32 alternate;
	U32 out_interface;
	U32 out_alternate;
	U32 packets;
	U32 mode;
	U32 arg;

	mode = USB2_CDC_STREAM_DUPLEX;

	if ( ! strcmp( argv[1], "stream-iso-in" ) )
	{
		mode = USB2_CDC_STREAM_IN;
	}
	else if ( ! strcmp( argv[1], "stream-iso-out" ) )
	{
		mode = USB2_CDC_STREAM_OUT;
	}
	else if ( ! strcmp( argv[1], "stream-iso-split" ) )
	{
		mode = USB2_CDC_STREAM_SPLIT;
	}
	else if ( ! strcmp( argv[1], "stream-atm" ) )
	{
		mode = USB2_CDC_STREAM_ATM_FRAMED_IN;
	}
	else if ( strcmp( argv[1], "stream-iso" ) )
	{
		Usage();

		return ( RETURN_FAIL );
	}

	arg = mode == USB2_CDC_STREAM_SPLIT ? 7 : 5;
	out_path = NULL;
	in_path = NULL;
	out_interface = 0;
	out_alternate = 0;

	if ( ( argc != (S32) arg + ( ( mode == USB2_CDC_STREAM_SPLIT || mode == USB2_CDC_STREAM_DUPLEX ) ? 3 : 2 ) ) ||
		( ! Number( argv[3], 255, &interface ) ) || ( ! Number( argv[4], 255, &alternate ) ) ||
		( ! Number( argv[arg], USB2_CDC_MAX_ISO_PACKETS, &packets ) ) || ( ! packets ) ||
		( ( mode == USB2_CDC_STREAM_SPLIT ) &&
		  ( ( ! Number( argv[5], 255, &out_interface ) ) || ( ! Number( argv[6], 255, &out_alternate ) ) ) ) )
	{
		Usage();

		return ( RETURN_FAIL );
	}

	if ( ( mode != USB2_CDC_STREAM_IN ) && ( mode != USB2_CDC_STREAM_ATM_FRAMED_IN ) )
	{
		out_path = argv[++arg];
	}

	if ( mode != USB2_CDC_STREAM_OUT )
	{
		in_path = argv[++arg];
	}

	command = (struct USB2_CDCCommand) { .Operation = USB2_CDC_ISO_STREAM, .Request = mode,
		.Value = packets, .DataInterface = interface, .Alternate = alternate,
		.Reserved = out_interface | ( out_alternate << 8 ) };

	return ( Report( StreamISO( cdc, target, &command, out_path, in_path ) ) ? RETURN_FAIL : RETURN_OK );
}

// --

static S32
Run( struct USB2CDCIFace *cdc, int argc, char **argv )
{
	struct USB2_CDCInfo target;
	struct USB2_CDCCommand command;

	U32 request;
	U32 value;
	U32 length;
	U32 limit;
	S32 read;
	S32 wrapper;
	S32 result;

	result = SelectInterface( cdc, argc, argv, &target );

	if ( ( result ) || ( argc < 3 ) )
	{
		return ( result );
	}

	command = (struct USB2_CDCCommand) { 0 };

	if ( ( argc == 4 ) && ( ! strcmp( argv[1], "descriptors" ) ) )
	{
		command.Operation = USB2_CDC_DESCRIPTORS;

		result = Transfer( cdc, &target, &command, argv[3], USB2_CDC_MAX_TRANSFER );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[1], "members" ) ) )
	{
		result = ShowMembers( cdc, &target );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ( argc == 4 ) || ( argc == 5 ) ) && ( ! strcmp( argv[1], "notify" ) ) )
	{
		command.Operation = USB2_CDC_NOTIFY;

		if ( argc == 5 )
		{
			if ( ( ( target.SubClass != 0x01 ) && ( target.SubClass != 0x03 ) &&
				( target.SubClass != 0x04 ) && ( target.SubClass != 0x07 ) ) ||
				( ! Number( argv[4], 0x8f, &value ) ) || ( value < 0x81 ) )
			{
				Report( USB2_CDC_BAD_ARGUMENT );

				return ( RETURN_FAIL );
			}

			command.Operation = USB2_CDC_NOTIFY_ENDPOINT;
			command.Value = value;
		}

		result = Transfer( cdc, &target, &command, argv[3],
			target.SubClass == 0x0a ? USB2_CDC_MAX_MDLM_NOTICE :
			target.SubClass == 0x03 ? USB2_CDC_MAX_TRANSFER : 256 );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[1], "idle" ) ) )
	{
		command.Operation = USB2_CDC_IDLE;

		result = Transfer( cdc, &target, &command, NULL, 0 );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( argc == 5 ) && ( ! strcmp( argv[1], "activate" ) ) &&
		( Number( argv[3], 255, &request ) ) && ( Number( argv[4], 255, &value ) ) )
	{
		command.Operation = USB2_CDC_ACTIVATE;
		command.DataInterface = request;
		command.Alternate = value;

		result = Transfer( cdc, &target, &command, NULL, 0 );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ( ! strcmp( argv[1], "iso-info" ) ) || ( ! strcmp( argv[1], "receive-iso" ) ) || ( ! strcmp( argv[1], "send-iso" ) ) )
	{
		result = TransferISO( cdc, &target, argc, argv );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strcmp( argv[1], "duplex-iso" ) )
	{
		result = TransferDuplex( cdc, &target, argc, argv );

		return ( result ? RETURN_FAIL : RETURN_OK );
	}

	if ( ! strncmp( argv[1], "stream-", 7 ) )
	{
		return ( RunStream( cdc, &target, argc, argv ) );
	}

	read = ( ! strcmp( argv[1], "receive" ) ) || ( ! strcmp( argv[1], "receive-wrapper" ) );
	wrapper = ( ! strcmp( argv[1], "receive-wrapper" ) ) || ( ! strcmp( argv[1], "send-wrapper" ) );
	length = 0;

	if ( ( ( read ) && ( argc == 7 ) ) ||
		( ( argc == 6 ) && ( ( ! strcmp( argv[1], "send" ) ) || ( ! strcmp( argv[1], "send-wrapper" ) ) ) ) )
	{
		limit = target.SubClass == 0x05 ? USB2_CDC_MAX_CAPI_TRANSFER : USB2_CDC_MAX_TRANSFER;

		if ( ( Number( argv[3], 255, &request ) ) && ( Number( argv[4], 255, &value ) ) &&
			( ( ! read ) || ( ( Number( argv[5], limit, &length ) ) && ( length ) ) ) )
		{
			command.Operation = wrapper ? ( read ? USB2_CDC_WRAPPER_RECEIVE : USB2_CDC_WRAPPER_SEND ) :
				( read ? USB2_CDC_RECEIVE : USB2_CDC_SEND );
			command.DataInterface = request;
			command.Alternate = value;

			result = Transfer( cdc, &target, &command, argv[argc - 1], length );

			return ( result ? RETURN_FAIL : RETURN_OK );
		}
	}

	read = ! strcmp( argv[1], "read" );
	length = 0;

	if ( ( ( read ) && ( argc == 7 ) ) ||
		( ( ! strcmp( argv[1], "write" ) ) && ( argc >= 5 ) && ( argc <= 6 ) ) )
	{
		if ( ( Number( argv[3], 255, &request ) ) && ( Number( argv[4], 65535, &value ) ) &&
			( ( ! read ) || ( ( Number( argv[5], USB2_CDC_MAX_TRANSFER, &length ) ) && ( length ) ) ) )
		{
			command.Operation = read ? USB2_CDC_READ : USB2_CDC_WRITE;
			command.Request = request;
			command.Value = value;

			result = Transfer( cdc, &target, &command, read ? argv[6] : ( argc == 6 ? argv[5] : NULL ), length );

			return ( result ? RETURN_FAIL : RETURN_OK );
		}
	}

	Usage();

	return ( RETURN_FAIL );
}

// --

int
main( int argc, char **argv )
{
	struct Library *base;
	struct USB2CDCIFace *av;

	S32 result;

	if ( ( argc == 2 ) && ( ! strcmp( argv[1], "--help" ) ) )
	{
		Usage();

		return ( RETURN_OK );
	}

	base = OpenLibrary( USB2_CDC_DRIVER, 1 );

	if ( ! base )
	{
		base = OpenLibrary( "LIBS:USB2/" USB2_CDC_DRIVER, 1 );
	}

	if ( ! base )
	{
		fputs( "Could not open LIBS:USB2/" USB2_CDC_DRIVER ".\n", stderr );

		return ( RETURN_FAIL );
	}

	av = (PTR) GetInterface( base, USB2_CDC_INTERFACE, USB2_CDC_INTERFACE_VERSION, NULL );
	result = RETURN_FAIL;

	if ( ( av ) && ( av->Data.PositiveSize >= sizeof( *av ) ) )
	{
		result = Run( av, argc, argv );
	}
	else
	{
		fputs( "USB2CDC requires an updated CDC Control driver.\n", stderr );
	}

	if ( av )
	{
		DropInterface( (PTR) av );
	}

	CloseLibrary( base );

	return ( result );
}

// --
