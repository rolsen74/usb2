
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "I3C.h"
#include <devices/usb2env.h>
#include <proto/dos.h>

// --

S32
Legacy_I3CPrepare( struct USB2_Register *reg, struct LegacyTarget *target, S32 reset )
{
	char name[80];
	char state[4];
	LONG actual;

	if ( ! Legacy_I3CName( target->Interface.IFC_ID, "session", name, sizeof( name ) ) )
	{
		return ( FALSE );
	}

	actual = GetVar( name, state, sizeof( state ), GVF_GLOBAL_ONLY );

	if ( ( ! reset ) && ( actual == 1 ) && ( state[0] == '1' ) )
	{
		return ( TRUE );
	}

	if ( ( ! reset ) && ( ( ! USB2_EnvMissing( IDOS, actual ) ) || ( Legacy_I3CBlocked( target->Interface.IFC_ID ) ) ) )
	{
		return ( FALSE );
	}

	if ( ! USB2_Ifc_SetAlt( reg, &target->Interface, USB2_IFC_ALT_FORCE ) )
	{
		fputs( "Could not initialize the USB I3C interface.\n", stderr );

		return ( FALSE );
	}

	if ( ( reset ) && ( ( ! Legacy_I3CForget( target->Interface.IFC_ID ) ) ||
		( ! Legacy_I3CClearEvents( target->Interface.IFC_ID ) ) ) )
	{
		return ( FALSE );
	}

	return ( USB2_SetEnv( IDOS, name, "1", 1, GVF_GLOBAL_ONLY ) );
}

// --

static U8 *
LoadTargetTable( const char *path, U16 *length )
{
	FILE *file;

	U8 *data;
	U8 *entry;
	U8 seen[128];
	U32 size;
	U32 offset;
	U8 address;
	U8 type;
	S32 failed;

	file = fopen( path, "rb" );

	if ( ! file )
	{
		return ( NULL );
	}

	data = malloc( LEGACY_LIMIT + 1 );

	if ( ! data )
	{
		fclose( file );

		return ( NULL );
	}

	size = fread( data, 1, LEGACY_LIMIT + 1, file );
	failed = ferror( file );

	fclose( file );

	if ( ( failed ) || ( size < 4 ) || ( size > LEGACY_LIMIT ) ||
		( size != Legacy_I3CWord( data ) ) || ( ( size - 4 ) % I3C_TARGET_ENTRY_SIZE ) || ( data[2] || data[3] ) )
	{
		free( data );

		return ( NULL );
	}

	memset( seen, 0, sizeof( seen ) );

	for ( offset = 4; offset < size; offset += I3C_TARGET_ENTRY_SIZE )
	{
		entry = data + offset;
		address = entry[0];
		type = entry[2] >> 4;

		if ( ( ( type > 1 ) || ( type == 1 ? ( address < 8 || address > 0x77 ) : ! Legacy_I3CTargetAddress( address ) ) ) ||
			( seen[address] ) ||
			( entry[1] & 0x80 ) || ( entry[2] & 15 ) || ( entry[3] & 0xfc ) ||
			( ( type == 1 ) && ( Legacy_I3CDWord( entry ) & 0x03007f00U ) ) ||
			( ( type == 0 ) && ( entry[1] & 0x20 ) && ( ! ( entry[3] & 2 ) ) ) ||
			( ( ! ( entry[3] & 2 ) ) && ( Legacy_I3CWord( entry + 10 ) || Legacy_I3CDWord( entry + 12 ) ) ) )
		{
			free( data );

			return ( NULL );
		}

		seen[address] = TRUE;
	}

	*length = size;

	return ( data );
}

// --

static S32
ControllerRole( struct USB2_Register *reg, U16 number, struct I3CCapabilities *caps )
{
	return ( ( Legacy_I3CReadCapabilities( reg, number, caps ) ) &&
		( caps->Usable ) && ( ( caps->Basic ) || ( caps->Role == I3C_CONTROLLER ) ) );
}

// --

static S32
ActiveController( struct USB2_Register *reg, U16 number )
{
	U8 header[4];
	U32 size;

	if ( Legacy_Control( reg, I3C_CLASS_IN, I3C_GET_TARGETS, 0, number, header, sizeof( header ) ) != sizeof( header ) )
	{
		return ( FALSE );
	}

	size = Legacy_I3CWord( header );

	return ( ( size >= 4 ) && ( ! header[2] ) && ( ! header[3] ) &&
		( ! ( ( size - 4 ) % I3C_TARGET_ENTRY_SIZE ) ) );
}

// --

static S32
Initialize( struct USB2_Register *reg, const struct LegacyTarget *target, const char *path, U16 mode, S32 retry )
{
	struct I3CCapabilities caps;
	struct USB2_EPResource *interrupt;

	U8 *table;
	U16 length;
	U16 number;
	U16 status;
	S32 needs_table;
	S32 automatic;
	S32 result;

	table = NULL;
	length = 0;
	number = target->Interface.IFC_Num;

	if ( ! ControllerRole( reg, number, &caps ) )
	{
		return ( FALSE );
	}

	needs_table = ( caps.Basic ) || ( caps.DataType == 2 );
	automatic = ( ! retry ) && ( caps.ControllerFlags & I3C_CAP_AUTO_INIT );

	if ( ( ! retry ) && ( needs_table != ( path != NULL ) ) )
	{
		fputs( needs_table ? "This bridge requires a host target table. Use init-table.\n" :
			"This bridge already knows its targets. Use init.\n", stderr );

		return ( FALSE );
	}

	if ( path )
	{
		table = LoadTargetTable( path, &length );

		if ( ! table )
		{
			fputs( "Invalid I3C initialization target table.\n", stderr );

			return ( FALSE );
		}
	}

	if ( automatic && Legacy_I3CListTargets( reg, number, TRUE ) )
	{
		free( table );

		return ( TRUE );
	}

	interrupt = Legacy_InterruptInput( reg, target );
	result = FALSE;

	if ( ! interrupt )
	{
		goto done;
	}

	if ( retry )
	{
		if ( ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_CLEAR_FEATURE, 1, number, NULL, 0 ) != 0 ) ||
			( ! ControllerRole( reg, number, &caps ) ) )
		{
			goto done;
		}

		needs_table = ( caps.Basic ) || ( caps.DataType == 2 );

		if ( needs_table != ( table != NULL ) )
		{
			fputs( needs_table ? "The bridge now needs a target table. Use init-table.\n" :
				"The bridge still knows its targets. Use init.\n", stderr );

			goto done;
		}
	}

	if ( ( ( automatic ) || ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_INITIALIZE_BUS, mode, number, table, length ) == length ) ) &&
		( Legacy_I3CWaitEvent( reg, target, interrupt, I3C_BUS_INITIALIZATION_STATUS, &status ) ) && ( ! status ) )
	{
		result = Legacy_I3CListTargets( reg, number, TRUE );
	}

done:

	if ( interrupt )
	{
		USB2_EPRes_Release( interrupt );
	}

	free( table );

	return ( result );
}

// --

static S32
FindTarget( const U8 *table, U32 size, U8 address, const U8 **entry )
{
	U32 offset;

	*entry = NULL;

	if ( ( table[2] ) || ( table[3] ) || ( ( size - 4 ) % I3C_TARGET_ENTRY_SIZE ) )
	{
		return ( FALSE );
	}

	for ( offset = 4; offset < size; offset += I3C_TARGET_ENTRY_SIZE )
	{
		if ( table[offset] == address )
		{
			if ( *entry )
			{
				return ( FALSE );
			}

			*entry = table + offset;
		}
	}

	return ( TRUE );
}

// --

static S32
ChangeAddress( struct USB2_Register *reg, const struct LegacyTarget *target, U8 old, U8 address )
{
	struct USB2_EPResource *interrupt;

	const U8 *entry;
	const U8 *used;
	U8 *table;
	U8 request[12];
	U8 answer[8];
	U32 size;
	U16 status;
	U16 number;
	S32 result;

	number = target->Interface.IFC_Num;

	table = Legacy_I3CReadTable( reg, number, I3C_GET_TARGETS, &size );

	if ( ! table )
	{
		return ( FALSE );
	}

	result = FALSE;
	memset( request, 0, sizeof( request ) );

	if ( ( FindTarget( table, size, old, &entry ) ) && ( entry ) && ( ! ( entry[2] & 0xf0 ) ) &&
		( FindTarget( table, size, address, &used ) ) && ( ! used ) )
	{
		request[0] = 1;
		request[1] = 1;
		request[4] = old;
		request[5] = address;

		if ( entry[3] & 2 )
		{
			memcpy( request + 6, entry + 10, 6 );
		}

		result = TRUE;
	}

	free( table );

	if ( ! result )
	{
		return ( FALSE );
	}

	interrupt = Legacy_InterruptInput( reg, target );

	if ( ! interrupt )
	{
		return ( FALSE );
	}

	result = ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_CHANGE_ADDRESS, 0, number, request, sizeof( request ) ) == sizeof( request ) ) &&
		( Legacy_I3CWaitEvent( reg, target, interrupt, I3C_ADDRESS_CHANGE_STATUS, &status ) ) && ( status <= 1 ) &&
		( Legacy_Control( reg, I3C_CLASS_IN, I3C_GET_ADDRESS_RESULT, 0, number, answer, sizeof( answer ) ) == sizeof( answer ) ) &&
		( answer[0] == sizeof( answer ) ) && ( answer[1] == 1 ) && ( ! answer[2] ) && ( ! answer[3] ) &&
		( answer[4] == old ) && ( answer[5] == address ) && ( answer[6] == status ) && ( ! answer[7] );

	USB2_EPRes_Release( interrupt );

	if ( ! result )
	{
		fputs( "I3C address change result could not be confirmed.\n", stderr );

		return ( FALSE );
	}

	printf( "I3C address %02X -> %02X %s\n", old, address, status ? "failed" : "confirmed" );

	return ( ( Legacy_I3CListTargets( reg, number, TRUE ) ) && ( ! status ) );
}

// --

static S32
ConfigureTarget( struct USB2_Register *reg, U16 number, U8 address, U8 flags, U32 limit, S32 clear )
{
	const U8 *entry;
	U8 *table;
	U8 request[12];
	U32 size;
	S32 found;

	table = Legacy_I3CReadTable( reg, number, I3C_GET_TARGETS, &size );

	if ( ! table )
	{
		return ( FALSE );
	}

	found = ( FindTarget( table, size, address, &entry ) ) && ( entry ) && ( ! ( entry[2] & 0xf0 ) );

	free( table );

	if ( ! found )
	{
		return ( FALSE );
	}

	memset( request, 0, sizeof( request ) );

	request[0] = clear ? 2 : 1;
	request[1] = 1;
	request[4] = address;
	request[5] = flags;

	Legacy_I3CPutDWord( request + 8, limit );

	return ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_SET_TARGET_CONFIG, 0, number, request, sizeof( request ) ) == sizeof( request ) );
}

// --

S32
Legacy_I3CControlCommand( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct I3CCapabilities caps;
	struct USB2_EPResource *interrupt;

	const char *verb;
	U32 address;
	U32 value;
	U32 limit;
	U16 status;
	U16 number;
	U16 selector;
	S32 retry;
	S32 result;

	if ( ! argc )
	{
		return ( FALSE );
	}

	verb = argv[0];
	number = target->Interface.IFC_Num;
	retry = ( ! strcmp( verb, "retry-init" ) ) || ( ! strcmp( verb, "retry-init-table" ) );

	if ( ( argc == 1 ) && ( ( ! strcmp( verb, "abort" ) ) || ( ! strcmp( verb, "cancel" ) ) ||
		( ! strcmp( verb, "resume" ) ) || ( ! strcmp( verb, "drain" ) ) || ( ! strcmp( verb, "raw-finish" ) ) ) )
	{
		return ( Legacy_I3CRecovery( reg, target, verb ) );
	}

	if ( Legacy_I3CBlocked( target->Interface.IFC_ID ) )
	{
		return ( FALSE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( verb, "watch" ) ) )
	{
		return ( Legacy_I3CWatch( reg, target, TRUE ) );
	}

	if ( ( argc == 1 ) && ( ( ! strcmp( verb, "init" ) ) || ( ! strcmp( verb, "retry-init" ) ) ) )
	{
		return ( Initialize( reg, target, NULL, 0, retry ) );
	}

	if ( ( argc >= 2 ) && ( argc <= 3 ) &&
		( ( ! strcmp( verb, "init-table" ) ) || ( ! strcmp( verb, "retry-init-table" ) ) ) )
	{
		value = 0;

		if ( ( argc == 3 ) && ( ! Legacy_Number( argv[2], 2, &value ) ) )
		{
			return ( FALSE );
		}

		return ( Initialize( reg, target, argv[1], value, retry ) );
	}

	if ( ( ! ControllerRole( reg, number, &caps ) ) || ( ! ActiveController( reg, number ) ) )
	{
		fputs( "No active I3C controller confirmed.\n", stderr );

		return ( FALSE );
	}

	if ( ( argc == 1 ) && ( ! strcmp( verb, "discover" ) ) && ( target->I3CVersion >= 0x0110 ) )
	{
		interrupt = Legacy_InterruptInput( reg, target );

		if ( ! interrupt )
		{
			return ( FALSE );
		}

		result = ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_DISCOVER, 0, number, NULL, 0 ) == 0 ) &&
			( Legacy_I3CWaitEvent( reg, target, interrupt, I3C_DISCOVERY_STATUS, &status ) ) && ( ! status );

		USB2_EPRes_Release( interrupt );

		return ( ( result ) && ( Legacy_I3CListTargets( reg, number, TRUE ) ) );
	}

	if ( ( argc >= 2 ) && ( Legacy_Number( argv[1], 127, &address ) ) && ( Legacy_I3CTargetAddress( address ) ) )
	{
		if ( ( argc == 3 ) && ( ! strcmp( verb, "address" ) ) &&
			( Legacy_Number( argv[2], 127, &value ) ) && ( Legacy_I3CTargetAddress( value ) ) )
		{
			return ( ChangeAddress( reg, target, address, value ) );
		}

		if ( ( argc == 4 ) && ( ! strcmp( verb, "target-config" ) ) &&
			( Legacy_Number( argv[2], 15, &value ) ) && ( Legacy_Number( argv[3], 0xffffffffU, &limit ) ) )
		{
			return ( ConfigureTarget( reg, number, address, value, limit, FALSE ) );
		}

		if ( ( argc == 2 ) && ( ! strcmp( verb, "target-config-clear" ) ) )
		{
			return ( ConfigureTarget( reg, number, address, 0, 0, TRUE ) );
		}

		if ( ( argc == 2 ) && ( ! strcmp( verb, "credits-drain" ) ) )
		{
			return ( Legacy_I3CCredits( reg, target, address, 0, FALSE ) );
		}

		if ( ( argc == 4 ) && ( ! strcmp( verb, "credits" ) ) &&
			( ( ! strcmp( argv[2], "add" ) ) || ( ! strcmp( argv[2], "subtract" ) ) ) &&
			( Legacy_Number( argv[3], 65535, &value ) ) && ( value ) )
		{
			return ( Legacy_I3CCredits( reg, target, address, value, ! strcmp( argv[2], "add" ) ) );
		}
	}

	if ( ( argc == 3 ) && ( ! strcmp( verb, "handoff" ) ) && ( caps.ControllerFlags & I3C_CAP_HANDOFF ) )
	{
		char *command[] = { "bus", "sdr", "auto", "ccc-read", argv[1], "0x91", "-", "1", argv[2] };

		return ( Legacy_I3CPrivate( reg, target, sizeof( command ) / sizeof( *command ), command ) );
	}

	if ( ( argc != 3 ) || ( strcmp( verb, "feature" ) ) ||
		( ( strcmp( argv[2], "on" ) ) && ( strcmp( argv[2], "off" ) ) ) )
	{
		return ( FALSE );
	}

	selector = 0;

	if ( ( ! strcmp( argv[1], "ibi" ) ) && ( caps.ControllerFlags & I3C_CAP_IBI ) )
	{
		selector = 3;
	}
	else if ( ( ! strcmp( argv[1], "hot-join" ) ) && ( caps.ControllerFlags & I3C_CAP_HOT_JOIN ) )
	{
		selector = 4;
	}
	else if ( ( ! strcmp( argv[1], "handoff" ) ) && ( caps.ControllerFlags & I3C_CAP_HANDOFF ) )
	{
		selector = 2;
	}
	else if ( ( ! strcmp( argv[1], "ibi-wake" ) ) && ( caps.ControllerFlags & I3C_CAP_IBI ) )
	{
		selector = 6;
	}
	else if ( ( ! strcmp( argv[1], "hot-join-wake" ) ) && ( caps.ControllerFlags & I3C_CAP_HOT_JOIN ) )
	{
		selector = 7;
	}
	else if ( ( ! strcmp( argv[1], "role-wake" ) ) && ( caps.ControllerFlags & I3C_CAP_HANDOFF ) )
	{
		selector = 8;
	}

	if ( ! selector )
	{
		return ( FALSE );
	}

	return ( Legacy_Control( reg, I3C_CLASS_OUT, ! strcmp( argv[2], "on" ) ? I3C_SET_FEATURE : I3C_CLEAR_FEATURE,
		selector, number, NULL, 0 ) == 0 );
}

// --
