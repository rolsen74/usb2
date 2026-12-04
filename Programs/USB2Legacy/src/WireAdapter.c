
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "WireAdapter.h"

// --

S32
WAMP_PipeControl( struct USB2_Register *reg, U16 index, U8 request, U16 value )
{
	return ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | WAMP_RPIPE_RECIPIENT,
		request, value, index, NULL, 0 ) == 0 );
}

// --

S32
WAMP_PipeStatus( struct USB2_Register *reg, U16 index, U8 *status )
{
	return ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | WAMP_RPIPE_RECIPIENT,
		REQCODE_Get_Status, 0, index, status, 1 ) == 1 );
}

// --

S32
WAMP_PipeDescriptor( struct USB2_Register *reg, U16 index, U8 *desc )
{
	S32 size;

	size = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | WAMP_RPIPE_RECIPIENT,
		REQCODE_Get_Descriptor, WAMP_RPIPE_DESCRIPTOR << 8, index, desc, WAMP_RPIPE_DESCRIPTOR_SIZE );

	return ( ( size == WAMP_RPIPE_DESCRIPTOR_SIZE ) && ( desc[0] == WAMP_RPIPE_DESCRIPTOR_SIZE ) &&
		( desc[1] == WAMP_RPIPE_DESCRIPTOR ) && ( WAMP_Word( desc + 2 ) == index ) );
}

// --

static S32
SetAdapterFeature( struct USB2_Register *reg, const struct LegacyTarget *target, const char *action )
{
	U8 request;
	U16 feature;

	request = ! strcmp( action, "disable" ) ? REQCODE_Clear_Feature : REQCODE_Set_Feature;
	feature = ! strcmp( action, "reset" ) ? 2 : 1;

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | REQTYPE_Interface,
		request, feature, target->Interface.IFC_Num, NULL, 0 ) != 0 )
	{
		fprintf( stderr, "Wire Adapter rejected %s.\n", action );

		return ( FALSE );
	}

	printf( "Wire Adapter accepted %s.\n", action );

	return ( TRUE );
}

// --

static S32
ConfigurePipe( struct USB2_Register *reg, const struct LegacyTarget *target, U16 index, const char *path )
{
	FILE *file;

	U8 desc[WAMP_RPIPE_DESCRIPTOR_SIZE];
	U8 original[WAMP_RPIPE_DESCRIPTOR_SIZE];
	U8 status;
	U8 type;
	U32 blocks;
	S32 valid;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		perror( path );

		return ( FALSE );
	}

	valid = ( fread( desc, 1, sizeof( desc ), file ) == sizeof( desc ) ) &&
		( fgetc( file ) == EOF ) && ( ! ferror( file ) );

	fclose( file );

	if ( ( ! valid ) || ( desc[0] != sizeof( desc ) ) ||
		( desc[1] != WAMP_RPIPE_DESCRIPTOR ) || ( WAMP_Word( desc + 2 ) != index ) )
	{
		fputs( "Expected a 28-byte RPipe descriptor for the selected index.\n", stderr );

		return ( FALSE );
	}

	if ( ( ! WAMP_PipeStatus( reg, index, &status ) ) ||
		( ( status & WAMP_RPIPE_CONFIGURED ) && ( ! ( status & WAMP_RPIPE_IDLE ) ) ) ||
		( ! WAMP_PipeDescriptor( reg, index, original ) ) )
	{
		fputs( "The remote pipe must be idle or unconfigured.\n", stderr );

		return ( FALSE );
	}

	type = desc[23] & 3;
	blocks = WAMP_Word( desc + 6 );

	if ( ( ( ! ( original[24] & ( 1U << type ) ) ) ) || ( desc[24] != original[24] ) ||
		( memcmp( desc + 4, original + 4, 2 ) ) ||
		( ! blocks ) || ( blocks > WAMP_Word( target->Adapter + 8 ) ) ||
		( ( WAMP_Word( original + 6 ) ) && ( blocks != WAMP_Word( original + 6 ) ) ) ||
		( ! WAMP_Word( desc + 8 ) ) || ( desc[14] & 0x70 ) )
	{
		fputs( "The requested RPipe configuration exceeds adapter capabilities or changes read-only fields.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | WAMP_RPIPE_RECIPIENT,
		REQCODE_Set_Descriptor, WAMP_RPIPE_DESCRIPTOR << 8, index, desc, sizeof( desc ) ) != sizeof( desc ) )
	{
		fputs( "The Wire Adapter rejected the RPipe descriptor.\n", stderr );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
PipeCommand( struct USB2_Register *reg, U16 index, const char *action )
{
	U8 status;
	U8 request;
	U16 value;

	value = 0;

	if ( ! strcmp( action, "pipe-reset" ) )
	{
		if ( ( ! WAMP_PipeStatus( reg, index, &status ) ) || ( ! ( status & WAMP_RPIPE_IDLE ) ) )
		{
			fputs( "The remote pipe must be idle before reset.\n", stderr );

			return ( FALSE );
		}

		request = WAMP_RPIPE_RESET;
	}
	else if ( ! strcmp( action, "abort" ) )
	{
		request = WAMP_RPIPE_ABORT;
	}
	else
	{
		request = ! strcmp( action, "pause" ) ? REQCODE_Set_Feature : REQCODE_Clear_Feature;
		value = 1;
	}

	if ( ! WAMP_PipeControl( reg, index, request, value ) )
	{
		fprintf( stderr, "Remote pipe %u rejected %s.\n", (unsigned) index, action );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

static S32
PortStatus( struct USB2_Register *reg, U32 port )
{
	U8 reply[4];

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | 0x04, REQCODE_Get_Status,
		0, port, reply, sizeof( reply ) ) != sizeof( reply ) )
	{
		fputs( "Could not read the Device Wire Adapter port status.\n", stderr );

		return ( FALSE );
	}

	printf( "Port %u status $%04X, changes $%04X\n", (unsigned) port,
		(unsigned) WAMP_Word( reply ), (unsigned) WAMP_Word( reply + 2 ) );

	return ( TRUE );
}

// --

static S32
PortCommand( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	U32 port;
	U32 feature;
	U8 request;

	if ( ( target->Protocol != 2 ) || ( ! Legacy_Number( argv[1], target->Adapter[4], &port ) ) || ( ! port ) )
	{
		fputs( "Port commands require an existing downstream Device Wire Adapter port.\n", stderr );

		return ( FALSE );
	}

	if ( argc == 2 )
	{
		return ( PortStatus( reg, port ) );
	}

	if ( ( argc == 3 ) && ( ! strcmp( argv[2], "reset" ) ) )
	{
		feature = 4;
		request = REQCODE_Set_Feature;
	}
	else if ( ( argc == 4 ) && ( ! strcmp( argv[2], "ack" ) ) &&
		( Legacy_Number( argv[3], 20, &feature ) ) && ( feature >= 16 ) )
	{
		request = REQCODE_Clear_Feature;
	}
	else
	{
		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Write | REQTYPE_Class | 0x04, request, feature, port, NULL, 0 ) != 0 )
	{
		fputs( "The Device Wire Adapter rejected the port request.\n", stderr );

		return ( FALSE );
	}

	return ( PortStatus( reg, port ) );
}

// --

static S32
PortEvent( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct USB2_EPResource *resource;

	U8 events[1024];
	U32 offset;
	U32 size;
	U32 port;
	S32 length;
	S32 changed;

	if ( ( target->Protocol != 2 ) || ( ! target->InterruptIn ) )
	{
		return ( FALSE );
	}

	resource = Legacy_InterruptInput( reg, target );

	if ( ! resource )
	{
		return ( FALSE );
	}

	length = -1;

	if ( ( resource->EndPointMax >= 3 ) && ( resource->EndPointMax <= sizeof( events ) ) )
	{
		length = Legacy_InterruptRead( resource, events, resource->EndPointMax );
	}

	USB2_EPRes_Release( resource );

	if ( length <= 0 )
	{
		fputs( "No Device Wire Adapter notification received.\n", stderr );

		return ( FALSE );
	}

	changed = FALSE;

	for ( offset = 0; offset < (U32) length; offset += size )
	{
		size = events[offset];

		if ( ( size < 2 ) || ( size > (U32) length - offset ) )
		{
			return ( FALSE );
		}

		if ( events[offset + 1] == 0x92 )
		{
			if ( size != 3 )
			{
				return ( FALSE );
			}

			port = events[offset + 2];

			if ( ( ! port ) || ( port > target->Adapter[4] ) || ( ! PortStatus( reg, port ) ) )
			{
				return ( FALSE );
			}

			changed = TRUE;
		}
	}

	if ( ! changed )
	{
		fputs( "No downstream port change in the notification.\n", stderr );
	}

	return ( changed );
}

// --

S32
Legacy_WAMP( struct USB2_Register *reg, const struct LegacyTarget *target, int argc, char **argv )
{
	const U8 *desc;
	FILE *file;

	U8 reply[WAMP_RPIPE_DESCRIPTOR_SIZE];
	U32 pipes;
	U32 index;
	U32 flags;
	S32 status;
	S32 written;

	desc = target->Adapter;
	pipes = WAMP_Word( desc + 6 );

	if ( ! argc )
	{
		printf( "%s Wire Adapter %X.%02X, %u %s, %u remote pipes, %u shared blocks, block-size code %u\n",
			target->Protocol == 1 ? "Host" : "Device",
			(unsigned) desc[3], (unsigned) desc[2], (unsigned) desc[4],
			target->Protocol == 1 ? "simultaneous devices" : "ports", (unsigned) pipes,
			(unsigned) WAMP_Word( desc + 8 ), (unsigned) desc[10] );

		return ( TRUE );
	}

	if ( ( argc == 1 ) && ( ( ! strcmp( argv[0], "enable" ) ) ||
		( ! strcmp( argv[0], "disable" ) ) || ( ! strcmp( argv[0], "reset" ) ) ) )
	{
		return ( SetAdapterFeature( reg, target, argv[0] ) );
	}

	status = ! strcmp( argv[0], "status" );

	if ( ( status ) && ( argc == 1 ) )
	{
		if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface,
			REQCODE_Get_Status, 0, target->Interface.IFC_Num, reply, 4 ) != 4 )
		{
			fputs( "Could not read Wire Adapter status.\n", stderr );

			return ( FALSE );
		}

		flags = WAMP_Word( reply ) | ( WAMP_Word( reply + 2 ) << 16 );

		printf( "Wire Adapter status $%08lX, %s%s\n", (unsigned long) flags,
			flags & 1 ? "enabled" : "disabled", flags & 2 ? ", resetting" : "" );

		return ( TRUE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( argv[0], "port-event" ) ) )
	{
		return ( PortEvent( reg, target ) );
	}

	if ( ( argc >= 2 ) && ( ! strcmp( argv[0], "port" ) ) )
	{
		return ( PortCommand( reg, target, argc, argv ) );
	}

	if ( ( ! pipes ) ||
		( ! Legacy_Number( argv[( argc > 1 ) ? 1 : 0], MIN( pipes - 1, WAMP_RPIPE_MAX_INDEX ), &index ) ) )
	{
		return ( FALSE );
	}

	if ( argc > 1 )
	{
		if ( ( argc == 3 ) && ( ! strcmp( argv[0], "configure" ) ) )
		{
			return ( ConfigurePipe( reg, target, index, argv[2] ) );
		}

		if ( ( argc == 3 ) && ( ! strcmp( argv[0], "descriptor" ) ) )
		{
			if ( ! WAMP_PipeDescriptor( reg, index, reply ) )
			{
				return ( FALSE );
			}

			file = fopen( argv[2], "wb" );

			if ( ! file )
			{
				perror( argv[2] );

				return ( FALSE );
			}

			written = fwrite( reply, 1, sizeof( reply ), file ) == sizeof( reply );

			return ( ( fclose( file ) == 0 ) && ( written ) );
		}

		if ( ( argc == 2 ) && ( ( ! strcmp( argv[0], "abort" ) ) || ( ! strcmp( argv[0], "pipe-reset" ) ) ||
			( ! strcmp( argv[0], "pause" ) ) || ( ! strcmp( argv[0], "resume" ) ) ) )
		{
			return ( PipeCommand( reg, index, argv[0] ) );
		}

		if ( ( ! status ) && ( ( argc >= 3 ) || ( ! strcmp( argv[0], "probe" ) ) ) )
		{
			return ( WAMP_Transfer( reg, target, index, argc, argv ) );
		}

		if ( ( ! status ) || ( argc != 2 ) )
		{
			return ( FALSE );
		}

		if ( ! WAMP_PipeStatus( reg, index, reply ) )
		{
			fputs( "Could not read remote-pipe status.\n", stderr );

			return ( FALSE );
		}

		flags = reply[0];

		printf( "Remote pipe %u status $%02X, %s, %s%s\n", (unsigned) index, (unsigned) flags,
			flags & WAMP_RPIPE_CONFIGURED ? "configured" : "unconfigured",
			flags & WAMP_RPIPE_IDLE ? "idle" : "active", flags & WAMP_RPIPE_PAUSED ? ", paused" : "" );

		return ( TRUE );
	}

	if ( ! WAMP_PipeDescriptor( reg, index, reply ) )
	{
		return ( FALSE );
	}

	printf( "Remote pipe %u, %u requests, %u blocks, max packet %u, endpoint %02X, characteristics %02X\n",
		(unsigned) index, (unsigned) WAMP_Word( reply + 4 ), (unsigned) WAMP_Word( reply + 6 ),
		(unsigned) WAMP_Word( reply + 8 ), (unsigned) reply[14], (unsigned) reply[24] );

	return ( TRUE );
}

// --
