
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"

// --

#define RNDIS_INIT 2
#define RNDIS_HALT 3
#define RNDIS_QUERY 4
#define RNDIS_COMPLETE 0x80000000U
#define RNDIS_CAPACITY 4096

// --

static U32
Read32( const U8 *data )
{
	return ( (U32) data[0] | ( (U32) data[1] << 8 ) | ( (U32) data[2] << 16 ) | ( (U32) data[3] << 24 ) );
}

// --

static void
Write32( U8 *data, U32 value )
{
	data[0] = value;
	data[1] = value >> 8;
	data[2] = value >> 16;
	data[3] = value >> 24;
}

// --

static S32
Send( struct USB2_Register *reg, U16 number, U32 command, U32 id, U8 *data, U16 size )
{
	Write32( data, command );

	Write32( data + 4, size );

	Write32( data + 8, id );

	return ( Legacy_Control( reg, REQTYPE_Class | REQTYPE_Interface, 0, 0, number, data, size ) == size );
}

// --

static U32
WaitReply( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U32 command, U32 id, U8 *data )
{
	U8 notification[8];
	U32 idx;
	U32 length;
	S32 actual;

	for ( idx = 0; idx < 8; idx++ )
	{
		actual = Legacy_InterruptRead( events, notification, sizeof( notification ) );

		if ( actual < 0 )
		{
			return ( 0 );
		}

		if ( ( actual != sizeof( notification ) ) ||
			( ( Read32( notification ) != 1 ) && ( Read32( notification ) != 0x01a1 ) ) )
		{
			continue;
		}

		actual = Legacy_Control( reg, REQTYPE_Read | REQTYPE_Class | REQTYPE_Interface, 1, 0, number,
			data, RNDIS_CAPACITY );

		if ( actual < 0 )
		{
			return ( 0 );
		}

		if ( actual < 16 )
		{
			continue;
		}

		length = Read32( data + 4 );

		if ( ( length < 16 ) || ( length > (U32) actual ) )
		{
			return ( 0 );
		}

		if ( ( Read32( data ) == ( command | RNDIS_COMPLETE ) ) && ( Read32( data + 8 ) == id ) )
		{
			if ( Read32( data + 12 ) )
			{
				fprintf( stderr, "RNDIS command %u returned status 0x%08X.\n",
					(unsigned) command, (unsigned) Read32( data + 12 ) );

				return ( 0 );
			}

			return ( length );
		}
	}

	return ( 0 );
}

// --

static S32
Describe( struct USB2_Register *reg, struct USB2_EPResource *events, U16 number, U8 *reply )
{
	U8 query[28];
	U32 length;
	U32 offset;
	U32 count;
	U32 idx;

	length = WaitReply( reg, events, number, RNDIS_INIT, 1, reply );

	if ( length < 52 )
	{
		return ( FALSE );
	}

	printf( "RNDIS %u.%u, medium %u, maximum transfer %u bytes\n", (unsigned) Read32( reply + 16 ),
		(unsigned) Read32( reply + 20 ), (unsigned) Read32( reply + 28 ), (unsigned) Read32( reply + 36 ) );

	memset( query, 0, sizeof( query ) );

	Write32( query + 12, 0x00010101 );

	if ( ! Send( reg, number, RNDIS_QUERY, 2, query, sizeof( query ) ) )
	{
		return ( FALSE );
	}

	length = WaitReply( reg, events, number, RNDIS_QUERY, 2, reply );

	if ( length < 24 )
	{
		return ( FALSE );
	}

	count = Read32( reply + 16 );

	offset = Read32( reply + 20 );

	if ( ( count % 4 ) || ( offset < 16 ) || ( offset > length - 8 ) || ( count > length - 8 - offset ) )
	{
		return ( FALSE );
	}

	for ( idx = 0; idx < count; idx += 4 )
	{
		printf( "OID 0x%08X\n", (unsigned) Read32( reply + 8 + offset + idx ) );
	}

	return ( TRUE );
}

// --

S32
Legacy_RNDIS( struct USB2_Register *reg, const struct LegacyTarget *target )
{
	struct USB2_EPResource *events;

	U8 init[24];
	U8 halt[12];
	U8 *reply;
	U16 number;
	S32 result;
	S32 stopped;

	events = Legacy_InterruptInput( reg, target );

	if ( ! events )
	{
		return ( FALSE );
	}

	result = FALSE;

	reply = malloc( RNDIS_CAPACITY );

	if ( reply )
	{
		number = target->Interface.IFC_Num;

		memset( init, 0, sizeof( init ) );

		Write32( init + 12, 1 );

		Write32( init + 20, RNDIS_CAPACITY );

		if ( Send( reg, number, RNDIS_INIT, 1, init, sizeof( init ) ) )
		{
			result = Describe( reg, events, number, reply );

			stopped = Send( reg, number, RNDIS_HALT, 3, halt, sizeof( halt ) );

			result = result && stopped;
		}

		free( reply );
	}

	USB2_EPRes_Release( events );

	return ( result );
}

// --
