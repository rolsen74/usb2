
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include <interfaces/i2c.h>
#include <resources/i2c.h>
#include <strings.h>

#include "TypeC.h"

// --

static const char Version[] __attribute__((used)) = "$VER: USB2TypeC 1.0 (29.11.2026)";
static const char *const CableSpeedUnits[] = { "bit/s", "kbit/s", "Mbit/s", "Gbit/s" };
static const char *const CablePlugTypes[] = { "USB Type-A", "USB Type-B", "USB Type-C", "Other" };

// --

struct Bus
{
	struct I2CIFace *Interface;
	U32 Address;
};

// --

static S32
ReadRegister( void *context, U16 reg, U8 *data, U32 length )
{
	struct Bus *bus;

	bus = context;

	// CCGx uses least-significant register byte first.
	reg = ( reg << 8 ) | ( reg >> 8 );

	return ( bus->Interface->ReadTags( bus->Address, reg, data,
		length, I2CRWT_AddressLength, 2, TAG_END ) == (S32) length );
}

// --

static S32
WriteRegister( void *context, U16 reg, U8 *data, U32 length )
{
	struct Bus *bus;

	bus = context;
	reg = ( reg << 8 ) | ( reg >> 8 );

	return ( bus->Interface->WriteTags( bus->Address, reg, data,
		length, I2CRWT_AddressLength, 2, TAG_END ) == (S32) length );
}

// --

static void
WaitForController( void *context )
{
	(void) context;

	Delay( 1 );
}

// --

static S32
ShowStatus( struct UCSI *ucsi, U32 connector )
{
	U32 rdo;
	U32 status;
	U32 index;
	S32 result;

	result = UCSI_Status( ucsi, connector, &status, &rdo );

	if ( result )
	{
		return ( result );
	}

	if ( status & 8 )
	{
		Printf( "Connector %lu attached, power mode %lu, %s, request object $%08lx\n",
			connector, status & 7, ( status & 16 ) ? "source" : "sink", rdo );
	}
	else
	{
		Printf( "Connector %lu disconnected\n", connector );
	}

	if ( ucsi->Features & 4 )
	{
		for( index = 0; ( index < ucsi->AltModes ) && ( index < 128 ); index++ )
		{
			result = UCSI_GetMode( ucsi, connector, 0, index );

			if ( ( result ) || ( ! ucsi->Length ) )
			{
				break;
			}

			Printf( "CAM %lu SVID $%04lx mode $%08lx\n", index,
				UCSI_ReadLE( ucsi->Response, 2 ), UCSI_ReadLE( ucsi->Response + 2, 4 ) );
		}
	}

	return ( result );
}

// --

static S32
ShowCable( struct UCSI *ucsi, U32 connector )
{
	struct UCSICable cable;

	S32 result;

	result = UCSI_Cable( ucsi, connector, &cable );

	if ( result )
	{
		return ( result );
	}

	Printf( "Connector %lu cable, %s, %s\n", connector,
		CablePlugTypes[cable.Plug], cable.Active ? "active" : "passive" );

	Printf( "  Maximum speed %lu %s, current capability %lu mA\n",
		cable.Speed, CableSpeedUnits[cable.SpeedUnit], cable.CurrentMa );

	Printf( "  End-to-end VBUS %s, lane direction %s, latency code %lu\n",
		cable.VBUS ? "yes" : "no", cable.ConfigurableDirection ? "configurable" : "fixed",
		(U32) cable.Latency );

	if ( cable.Active )
	{
		Printf( "  Alternate mode support %s\n", cable.AltModes ? "yes" : "no" );
	}

	return ( UCSI_OK );
}

// --

static S32
Run( LONG *args )
{
	struct Library *resource;
	struct I2CResourceIFace *i2c;
	struct Bus bus;
	struct UCSI ucsi;

	const char *role;
	S32 source;
	S32 result;
	S32 address;
	S32 connector;
	S32 index;
	S32 pins;

	address = *( const S32 * ) args[1];
	connector = *( const S32 * ) args[2];
	role = ( const char * ) args[4];
	index = args[5] ? *( const S32 * ) args[5] : -1;
	pins = args[6] ? *( const S32 * ) args[6] : 0;
	source = 0;

	if ( role )
	{
		source = ! strcasecmp( role, "SOURCE" );

		if ( ( ! source ) && ( strcasecmp( role, "SINK" ) ) )
		{
			return ( UCSI_UNAVAILABLE );
		}
	}

	if ( ( address < 8 ) || ( address > 119 ) || ( connector < 1 ) || ( connector > 127 ) ||
		( *( const S32 * ) args[0] < 0 ) || ( ( args[5] ) && ( ( index < 0 ) || ( index > 127 ) ) ) ||
		( ( role ) && ( index >= 0 ) ) || ( ( args[5] != 0 ) != ( args[6] != 0 ) ) ||
		( ( args[7] ) && ( ( role ) || ( args[5] ) || ( args[6] ) ) ) ||
		( ( pins != 0 ) && ( pins != 4 ) && ( pins != 8 ) && ( pins != 16 ) ) )
	{
		return ( UCSI_UNAVAILABLE );
	}

	resource = OpenResource( I2C_NAME );

	if ( ! resource )
	{
		return ( UCSI_IO );
	}

	i2c = ( struct I2CResourceIFace * ) GetInterface( resource, "main", 1, NULL );

	if ( ! i2c )
	{
		return ( UCSI_IO );
	}

	bus.Interface = i2c->GetBusByNumber( *( const S32 * ) args[0] );
	bus.Address = address;
	result = UCSI_IO;

	if ( bus.Interface )
	{
		ucsi = ( struct UCSI ){ .Context = &bus, .Read = ReadRegister,
			.Write = WriteRegister, .Delay = WaitForController };

		( bus.Interface->Lock )();

		result = args[3] ? CCG_Start( &ucsi ) : UCSI_OK;

		if ( ! result )
		{
			result = UCSI_Start( &ucsi, args[3] != 0 );
		}

		if ( ( ! result ) && ( role ) )
		{
			result = UCSI_Role( &ucsi, connector, source );
		}

		if ( ( ! result ) && ( index >= 0 ) )
		{
			result = UCSI_DisplayPort( &ucsi, connector, index, pins );
		}

		if ( ! result )
		{
			result = args[7] ? ShowCable( &ucsi, connector ) : ShowStatus( &ucsi, connector );
		}

		( bus.Interface->Unlock )();

		bus.Interface->Release();
	}

	DropInterface( ( struct Interface * ) i2c );

	return ( result );
}

// --

int
main( void )
{
	struct RDArgs *arguments;

	static const char *const errors[] =
	{
		"", "I2C access failed or i2c.resource is unavailable", "controller did not complete the command",
		"controller or option unsupported", "controller rejected the command", "invalid controller response",
		"invalid arguments or requested operation unavailable"
	};

	LONG args[8] = { 0 };
	S32 result;

	arguments = ReadArgs( "BUS/N/A,ADDRESS/N/A,CONNECTOR/N/A,INIT/S,ROLE/K,CAM/N/K,PINS/N/K,CABLE/S", args, NULL );

	if ( ! arguments )
	{
		PrintFault( IoErr(), "USB2TypeC" );

		return ( RETURN_ERROR );
	}

	result = Run( args );

	if ( result )
	{
		Printf( "USB2TypeC: %s\n", errors[result] );
	}

	FreeArgs( arguments );

	return ( result ? RETURN_ERROR : RETURN_OK );
}

// --
