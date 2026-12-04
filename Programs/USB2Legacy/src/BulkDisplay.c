
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "BulkDisplay.h"
#include "../../../inc_Private/USB2BulkDisplay.h"
#include <proto/dos.h>

#include <time.h>

// --

#define BDP_MAP_HEADER 8U
#define BDP_MAX_SINKS 14U
#define BDP_HEADER 4U
#define BDP_IMMEDIATE 1U
#define BDP_WATCH_MAX 256U

// --

static S32
ReadMap( const U8 *interface, const U8 *end, struct BDPMap *routes, U32 speed )
{
	const U8 *desc;
	const U8 *map;

	U32 endpoints;
	U32 bulk;
	U32 used;
	U32 index;
	U32 value;
	U32 sink;
	U32 bit;

	desc = interface + interface[0];
	map = NULL;
	endpoints = 0;
	bulk = 0;
	memset( routes, 0, sizeof( *routes ) );

	while ( desc < end )
	{
		if ( ( end - desc < 2 ) || ( desc[0] < 2 ) || ( desc[0] > end - desc ) )
		{
			return ( FALSE );
		}

		if ( ( desc[1] == DSCTYPE_Interface ) || ( desc[1] == DSCTYPE_Interface_Association ) )
		{
			break;
		}

		if ( desc[1] == USB2_BDP_DESC )
		{
			if ( ( map ) || ( desc != interface + interface[0] ) || ( desc[0] < BDP_MAP_HEADER ) ||
				( ! USB2_BDPVersion( desc ) ) || ( ! desc[4] ) || ( desc[4] > BDP_MAX_SINKS ) ||
				( desc[0] != BDP_MAP_HEADER + 2 * ( desc[4] + 1U ) ) )
			{
				return ( FALSE );
			}

			map = desc;
		}
		else if ( desc[1] == DSCTYPE_EndPoint )
		{
			if ( ! USB2_BDPEndpoint( desc, end - desc, speed ) )
			{
				return ( FALSE );
			}

			endpoints++;
			bit = 1U << ( desc[2] & 15 );

			if ( desc[2] & EPADR_Dir_In )
			{
				if ( routes->Notification )
				{
					return ( FALSE );
				}

				routes->Notification = desc[2];
			}
			else
			{
				if ( bulk & bit )
				{
					return ( FALSE );
				}

				bulk |= bit;
			}
		}

		desc += desc[0];
	}

	if ( ( ! map ) || ( ! routes->Notification ) || ( endpoints != interface[4] ) )
	{
		return ( FALSE );
	}

	used = 0;
	desc = map + BDP_MAP_HEADER;

	for ( index = 0; index <= map[4]; index++, desc += 2 )
	{
		value = desc[0] | ( (U32) desc[1] << 8 );
		bit = 1U << ( value & 15 );
		sink = ( value >> 5 ) & 15;

		if ( ( ! ( bulk & bit ) ) || ( used & bit ) )
		{
			return ( FALSE );
		}

		used |= bit;

		if ( value & 0x10 )
		{
			if ( ( sink ) || ( routes->Secondary ) )
			{
				return ( FALSE );
			}

			routes->Secondary = value & 15;
		}
		else
		{
			if ( routes->Primary[sink] )
			{
				return ( FALSE );
			}

			routes->Primary[sink] = value & 15;
		}
	}

	return ( ( routes->Secondary ) && ( used == bulk ) );
}

// --

static U32
ControlLimit( USB2_ID function )
{
	U32 controller;

	if ( USB2_Attr_Get( function, USB2Tag_Attr_HCDType, &controller, sizeof( controller ) ) != sizeof( controller ) )
	{
		return ( 4096 );
	}

	switch ( controller )
	{
		case HCDTYPE_XHCI:
			return ( BDP_CONTROL_LIMIT );

		case HCDTYPE_EHCI:
		case HCDTYPE_P5020:
		case HCDTYPE_P5040:
		case HCDTYPE_TABOR:
			return ( 5 * 4096 );

		default:
			return ( 4096 );
	}
}

// --

static S32
FindMap( const struct LegacyTarget *target, U8 alternate, struct BDPMap *routes )
{
	const U8 *desc;
	const U8 *end;
	const U8 *setting;
	U8 *config;

	U32 size;
	U32 total;
	U32 speed;
	S32 valid;

	if ( ( USB2_Attr_Get( target->Interface.FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) ) ||
		( speed < USBSPEED_High ) )
	{
		return ( FALSE );
	}

	config = Legacy_Config( &target->Interface.FKT_ID, &size );

	if ( ! config )
	{
		return ( FALSE );
	}

	total = config[2] | ( (U32) config[3] << 8 );
	setting = NULL;
	valid = FALSE;

	if ( ( config[0] >= 9 ) && ( config[1] == DSCTYPE_Configuration ) &&
		( total >= config[0] ) && ( total <= size ) )
	{
		end = config + total;

		for ( desc = config + config[0]; desc < end; desc += desc[0] )
		{
			if ( ( end - desc < 2 ) || ( desc[0] < 2 ) || ( desc[0] > end - desc ) ||
				( desc[1] == DSCTYPE_Configuration ) || ( desc[1] == DSCTYPE_Other_Speed_Configuration ) ||
				( ( desc[1] == DSCTYPE_Interface ) && ( desc[0] < 9 ) ) )
			{
				setting = NULL;
				break;
			}

			if ( ( desc[1] == DSCTYPE_Interface ) && ( desc[2] == target->Interface.IFC_Num ) && ( desc[3] == alternate ) )
			{
				if ( ( setting ) || ( desc[5] != USBCLASS_Bulk_Display ) || ( desc[6] ) || ( desc[7] ) )
				{
					setting = NULL;
					break;
				}

				setting = desc;
			}
		}

		if ( setting )
		{
			valid = ReadMap( setting, end, routes, speed );

			if ( valid )
			{
				routes->ControlLimit = ControlLimit( target->Interface.FKT_ID );
			}
		}
	}

	free( config );

	return ( valid );
}

// --

U64
BDP_Now( void )
{
	struct timespec time;

	if ( clock_gettime( CLOCK_MONOTONIC, &time ) )
	{
		return ( 0 );
	}

	return ( (U64) time.tv_sec * 1000000 + time.tv_nsec / 1000 );
}

// --

static S32
ReadInterrupt( struct USB2_EPResource *endpoint, U8 *data, U32 size, U64 deadline )
{
	struct USB2_IORequest *io;

	U64 now;
	S32 error;

	now = BDP_Now();

	if ( ! now )
	{
		return ( FALSE );
	}

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		return ( BDP_CANCELLED );
	}

	if ( now >= deadline )
	{
		return ( BDP_IDLE );
	}

	io = endpoint->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = data;
	io->io_Length = size;
	io->io_AllowShortPackets = TRUE;
	io->io_TimeOut = deadline - now;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Device_Detached )
	{
		return ( BDP_DETACHED );
	}

	if ( ( error == USB2Err_Host_Timeout ) && ( ! io->io_Actual ) )
	{
		return ( BDP_IDLE );
	}

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( endpoint );
	}

	return ( ( ( ! error ) && ( io->io_Actual <= size ) ) ? (S32) io->io_Actual : 0 );
}

// --

S32
BDP_ReadNotice( struct USB2_EPResource *endpoint, const struct BDPMap *map, struct BDPNotice *notice, U64 deadline, U32 idle )
{
	U8 data[BDP_NOTIFICATION_MAX];
	U64 first;
	S32 actual;
	S32 tail;

	first = deadline;

	if ( idle )
	{
		first = BDP_Now() + idle;

		if ( first > deadline )
		{
			first = deadline;
		}
	}

	actual = ReadInterrupt( endpoint, data, BDP_PACKET_SIZE, first );

	if ( actual < 0 )
	{
		return ( actual );
	}

	if ( ( actual == BDP_PACKET_SIZE ) && ( data[0] == BDP_EVENT ) && ( data[1] > BDP_PACKET_SIZE ) )
	{
		tail = ReadInterrupt( endpoint, data + BDP_PACKET_SIZE, data[1] - BDP_PACKET_SIZE, deadline );

		if ( ( tail == BDP_DETACHED ) || ( tail == BDP_CANCELLED ) )
		{
			return ( tail );
		}

		if ( tail <= 0 )
		{
			goto malformed;
		}

		actual += tail;
	}

	if ( ( actual <= (S32) BDP_HEADER ) || ( actual != data[1] ) )
	{
		goto malformed;
	}

	notice->Type = data[0];
	notice->Sink = data[3];
	notice->PendingLength = 0;
	notice->InlineLength = actual - BDP_HEADER;

	if ( notice->Type == BDP_RESPONSE_READY )
	{
		if ( ( notice->Sink >= BDP_SINK_SLOTS ) || ( ! map->Primary[notice->Sink] ) )
		{
			goto malformed;
		}

		if ( ! ( data[2] & BDP_IMMEDIATE ) )
		{
			if ( notice->InlineLength != 2 )
			{
				goto malformed;
			}

			notice->PendingLength = data[4] | ( (U32) data[5] << 8 );
			notice->InlineLength = 0;

			if ( notice->PendingLength <= BDP_IMMEDIATE_MAX )
			{
				goto malformed;
			}
		}
		else if ( notice->InlineLength > BDP_IMMEDIATE_MAX )
		{
			goto malformed;
		}
	}
	else if ( notice->Type != BDP_EVENT )
	{
		goto malformed;
	}

	memcpy( notice->Bytes, data + BDP_HEADER, notice->InlineLength );

	return ( TRUE );

malformed:
	fputs( "Invalid Bulk Display notification.\n", stderr );

	return ( FALSE );
}

// --

void
BDP_ShowNotice( const struct BDPNotice *notice )
{
	U32 idx;

	if ( notice->Type == BDP_EVENT )
	{
		fputs( "Bulk Display event", stdout );
	}
	else if ( notice->PendingLength )
	{
		printf( "Response ready for sink %u, %u bytes to retrieve\n",
			(unsigned) notice->Sink, (unsigned) notice->PendingLength );

		return;
	}
	else
	{
		printf( "Immediate response for sink %u", (unsigned) notice->Sink );
	}

	for ( idx = 0; idx < notice->InlineLength; idx++ )
	{
		printf( " %02X", (unsigned) notice->Bytes[idx] );
	}

	putchar( '\n' );
}

// --

static S32
Watch( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map, U32 count, S32 fetch )
{
	struct USB2_EPResource *endpoint;
	struct BDPNotice notice;

	U64 deadline;
	U32 seen;
	S32 status;

	endpoint = Legacy_InterruptInput( reg, target );

	if ( ! endpoint )
	{
		fputs( "Could not open the Bulk Display notification endpoint.\n", stderr );

		return ( FALSE );
	}

	seen = 0;
	status = FALSE;

	if ( endpoint->EndPointMax == BDP_PACKET_SIZE )
	{
		while ( ( seen < count ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			deadline = BDP_Now() + LEGACY_TIMEOUT;

			status = BDP_ReadNotice( endpoint, map, &notice, deadline, 0 );

			if ( status <= 0 )
			{
				break;
			}

			if ( fetch )
			{
				status = BDP_DispatchNotice( reg, target->Interface.IFC_Num, map, &notice, deadline );

				if ( status <= 0 )
				{
					break;
				}
			}
			else
			{
				BDP_ShowNotice( &notice );
			}

			seen++;
		}
	}
	else
	{
		fputs( "Invalid Bulk Display notification endpoint packet size.\n", stderr );
	}

	USB2_EPRes_Release( endpoint );

	if ( status == BDP_IDLE )
	{
		fputs( "No Bulk Display notification arrived before the deadline.\n", stderr );
	}

	return ( status == BDP_DETACHED ? status : seen == count );
}

// --

S32
Legacy_BulkDisplay( struct USB2_Register *reg, struct LegacyTarget *target, int argc, char **argv )
{
	struct BDPMap map;

	U32 alternate;
	U32 count;
	U32 sink;
	U32 length;
	S32 watch;
	S32 response;
	S32 needs_sink;
	U32 active;
	U8 previous;
	S32 result;

	if ( ( target->Interface.IFC_Num > 255 ) || ( ! Legacy_Number( argv[1], 255, &alternate ) ) )
	{
		fputs( "Choose an alternate setting from 0 to 255.\n", stderr );

		return ( FALSE );
	}

	watch = ! strcmp( argv[0], "watch" );
	response = ! strcmp( argv[0], "response" );
	needs_sink = ( ! strcmp( argv[0], "command" ) ) || ( ! strcmp( argv[0], "primary" ) ) ||
		( response );
	count = 1;
	sink = 0;
	length = 0;

	if ( ( watch ) && ( argc == 3 ) && ( ( ! Legacy_Number( argv[2], BDP_WATCH_MAX, &count ) ) || ( ! count ) ) )
	{
		fputs( "Choose a notification count from 1 to 256.\n", stderr );

		return ( FALSE );
	}

	if ( ( needs_sink ) && ( ! Legacy_Number( argv[2], BDP_SINK_SLOTS - 1, &sink ) ) )
	{
		fputs( "Choose a Bulk Display sink index from 0 to 15.\n", stderr );

		return ( FALSE );
	}

	if ( ( response ) && ( ( ! Legacy_Number( argv[3], BDP_CONTROL_LIMIT, &length ) ) || ( length <= BDP_IMMEDIATE_MAX ) ) )
	{
		fputs( "Choose the announced deferred response size from 61 to 65535 bytes.\n", stderr );

		return ( FALSE );
	}

	if ( ! FindMap( target, alternate, &map ) )
	{
		fputs( "No valid Bulk Display notification endpoint and stream map in this alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( length > map.ControlLimit )
	{
		fprintf( stderr, "This host controller supports at most %lu bytes per Bulk Display control transfer.\n",
			(unsigned long) map.ControlLimit );

		return ( FALSE );
	}

	if ( ( needs_sink ) && ( ! map.Primary[sink] ) )
	{
		fputs( "Choose a Bulk Display sink present in this alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( USB2_Attr_Get( target->Interface.IFC_ID, USB2Tag_Attr_ActiveAlternate, &active,
		sizeof( active ) ) == sizeof( active ) )
	{
		previous = active;
	}
	else if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, target->Interface.IFC_Num, &previous, 1 ) != 1 )
	{
		fputs( "Could not read the previous Bulk Display alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( ( response ) && ( previous != alternate ) )
	{
		fputs( "Retrieve a pending Bulk Display response on the current alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, alternate ) ) )
	{
		fputs( "Could not select the Bulk Display alternate setting.\n", stderr );

		return ( FALSE );
	}

	target->InterruptIn = map.Notification;

	if ( watch )
	{
		result = Watch( reg, target, &map, count, previous != alternate );
	}
	else if ( response )
	{
		result = BDP_GetResponse( reg, ( sink << 8 ) | target->Interface.IFC_Num, length );
	}
	else if ( ! strcmp( argv[0], "session" ) )
	{
		result = BDP_Session( reg, target, &map, argv[2] );
	}
	else
	{
		result = BDP_Transfer( reg, target, &map, NULL, sink, argc, argv );
	}

	if ( ( result != BDP_DETACHED ) && ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, previous ) ) )
	{
		fputs( "Could not restore the previous Bulk Display alternate setting.\n", stderr );

		result = FALSE;
	}

	if ( result == BDP_DETACHED )
	{
		fputs( "Bulk Display device disconnected.\n", stderr );
	}

	return ( result > 0 );
}

// --
