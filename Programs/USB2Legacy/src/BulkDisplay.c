
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "BulkDisplay.h"
#include <proto/dos.h>

// --

#define BDP_INTERFACE_DESC 0x21
#define BDP_MAP_HEADER 8U
#define BDP_MAX_SINKS 14U
#define BDP_HEADER 4U
#define BDP_IMMEDIATE 1U
#define BDP_WATCH_MAX 256U

// --

static S32
ReadMap( const U8 *interface, const U8 *end, struct BDPMap *routes )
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

		if ( desc[1] == BDP_INTERFACE_DESC )
		{
			if ( ( map ) || ( desc[0] < BDP_MAP_HEADER ) || ( ! desc[4] ) || ( desc[4] > BDP_MAX_SINKS ) ||
				( desc[0] != BDP_MAP_HEADER + 2 * ( desc[4] + 1U ) ) )
			{
				return ( FALSE );
			}

			map = desc;
		}
		else if ( desc[1] == DSCTYPE_EndPoint )
		{
			if ( ( desc[0] < 7 ) || ( ! ( desc[2] & 15 ) ) || ( desc[2] & 0x70 ) )
			{
				return ( FALSE );
			}

			endpoints++;
			bit = 1U << ( desc[2] & 15 );

			if ( desc[2] & EPADR_Dir_In )
			{
				if ( ( routes->Notification ) || ( desc[0] != 7 ) || ( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Interrupt ) ||
					( desc[4] != BDP_PACKET_SIZE ) || ( desc[5] ) || ( desc[6] != 1 ) )
				{
					return ( FALSE );
				}

				routes->Notification = desc[2];
			}
			else
			{
				if ( ( bulk & bit ) || ( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Bulk ) )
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

static S32
FindMap( const struct LegacyTarget *target, U8 alternate, struct BDPMap *routes )
{
	const U8 *desc;
	const U8 *end;
	const U8 *setting;
	U8 *config;

	U32 size;
	U32 total;
	S32 valid;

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
			valid = ReadMap( setting, end, routes );
		}
	}

	free( config );

	return ( valid );
}

// --

S32
BDP_ReadNotice( struct USB2_EPResource *endpoint, const struct BDPMap *map, struct BDPNotice *notice )
{
	U8 data[BDP_NOTIFICATION_MAX];
	S32 actual;
	S32 tail;

	actual = Legacy_InterruptRead( endpoint, data, BDP_PACKET_SIZE );

	if ( ( actual == BDP_PACKET_SIZE ) && ( data[0] == BDP_EVENT ) && ( data[1] > BDP_PACKET_SIZE ) )
	{
		tail = Legacy_InterruptRead( endpoint, data + BDP_PACKET_SIZE, data[1] - BDP_PACKET_SIZE );

		actual = tail < 0 ? tail : actual + tail;
	}

	if ( actual < 0 )
	{
		if ( endpoint->IORequests[0]->io_Error == USB2Err_Device_Detached )
		{
			fputs( "Bulk Display device disconnected.\n", stderr );

			return ( BDP_DETACHED );
		}

		fputs( "Bulk Display notification read failed or timed out.\n", stderr );

		return ( FALSE );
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
Watch( struct USB2_Register *reg, const struct LegacyTarget *target, const struct BDPMap *map, U32 count )
{
	struct USB2_EPResource *endpoint;
	struct BDPNotice notice;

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
			status = BDP_ReadNotice( endpoint, map, &notice );

			if ( status <= 0 )
			{
				break;
			}

			BDP_ShowNotice( &notice );

			seen++;
		}
	}
	else
	{
		fputs( "Invalid Bulk Display notification endpoint packet size.\n", stderr );
	}

	USB2_EPRes_Release( endpoint );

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
		fputs( "Choose the announced deferred response size from 61 to 4096 bytes.\n", stderr );

		return ( FALSE );
	}

	if ( ! FindMap( target, alternate, &map ) )
	{
		fputs( "No valid Bulk Display notification endpoint and stream map in this alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( ( needs_sink ) && ( ! map.Primary[sink] ) )
	{
		fputs( "Choose a Bulk Display sink present in this alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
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
		result = Watch( reg, target, &map, count );
	}
	else if ( response )
	{
		result = BDP_GetResponse( reg, ( sink << 8 ) | target->Interface.IFC_Num, length );
	}
	else
	{
		result = BDP_Transfer( reg, target, &map, sink, argc, argv );
	}

	if ( ( result != BDP_DETACHED ) && ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, previous ) ) )
	{
		fputs( "Could not restore the previous Bulk Display alternate setting.\n", stderr );

		result = FALSE;
	}

	return ( result > 0 );
}

// --
