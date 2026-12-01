
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include <proto/dos.h>

// --

#define BDP_INTERFACE_DESC 0x21
#define BDP_MAP_HEADER 8U
#define BDP_MAX_SINKS 14U
#define BDP_PACKET_SIZE 64U
#define BDP_NOTIFICATION_MAX 255U
#define BDP_HEADER 4U
#define BDP_RESPONSE_READY 1U
#define BDP_EVENT 2U
#define BDP_IMMEDIATE 1U
#define BDP_IMMEDIATE_MAX 60U
#define BDP_WATCH_MAX 256U

// --

static S32
ReadMap( const U8 *interface, const U8 *end, U8 *notification, U32 *sinks )
{
	const U8 *desc;
	const U8 *map;

	U32 endpoints;
	U32 bulk;
	U32 used;
	U32 secondary;
	U32 index;
	U32 value;
	U32 sink;
	U32 bit;

	desc = interface + interface[0];
	map = NULL;
	endpoints = 0;
	bulk = 0;
	*notification = 0;
	*sinks = 0;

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
				if ( ( *notification ) || ( desc[0] != 7 ) || ( ( desc[3] & EPATT_Type_Mask ) != EPATT_Type_Interrupt ) ||
					( desc[4] != BDP_PACKET_SIZE ) || ( desc[5] ) || ( desc[6] != 1 ) )
				{
					return ( FALSE );
				}

				*notification = desc[2];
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

	if ( ( ! map ) || ( ! *notification ) || ( endpoints != interface[4] ) )
	{
		return ( FALSE );
	}

	used = 0;
	secondary = 0;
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
			if ( ( sink ) || ( secondary ) )
			{
				return ( FALSE );
			}

			secondary = TRUE;
		}
		else
		{
			bit = 1U << sink;

			if ( *sinks & bit )
			{
				return ( FALSE );
			}

			*sinks |= bit;
		}
	}

	return ( ( secondary ) && ( used == bulk ) );
}

// --

static S32
FindMap( const struct LegacyTarget *target, U8 alternate, U8 *notification, U32 *sinks )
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
			valid = ReadMap( setting, end, notification, sinks );
		}
	}

	free( config );

	return ( valid );
}

// --

static S32
ShowNotification( const U8 *data, U32 size, U32 sinks )
{
	U32 idx;
	U32 response;

	if ( ( size < BDP_HEADER ) || ( size != data[1] ) )
	{
		return ( FALSE );
	}

	if ( data[0] == BDP_RESPONSE_READY )
	{
		if ( ( data[3] >= 16 ) || ( ! ( sinks & ( 1U << data[3] ) ) ) )
		{
			return ( FALSE );
		}

		if ( ! ( data[2] & BDP_IMMEDIATE ) )
		{
			if ( size != BDP_HEADER + 2 )
			{
				return ( FALSE );
			}

			response = data[4] | ( (U32) data[5] << 8 );

			if ( response <= BDP_IMMEDIATE_MAX )
			{
				return ( FALSE );
			}

			printf( "Response ready for sink %u, %u bytes to retrieve\n", (unsigned) data[3], (unsigned) response );

			return ( TRUE );
		}

		if ( ( size == BDP_HEADER ) || ( size - BDP_HEADER > BDP_IMMEDIATE_MAX ) )
		{
			return ( FALSE );
		}

		printf( "Immediate response for sink %u", (unsigned) data[3] );
	}
	else if ( data[0] == BDP_EVENT )
	{
		if ( size == BDP_HEADER )
		{
			return ( FALSE );
		}

		fputs( "Bulk Display event", stdout );
	}
	else
	{
		return ( FALSE );
	}

	for ( idx = BDP_HEADER; idx < size; idx++ )
	{
		printf( " %02X", (unsigned) data[idx] );
	}

	putchar( '\n' );

	return ( TRUE );
}

// --

S32
Legacy_BulkDisplayWatch( struct USB2_Register *reg, struct LegacyTarget *target, const char *alternate_text, const char *count_text )
{
	struct USB2_EPResource *endpoint;

	U32 alternate;
	U32 count;
	U32 sinks;
	U32 seen;
	U8 previous;
	U8 data[BDP_NOTIFICATION_MAX];
	S32 actual;
	S32 tail;
	S32 detached;
	S32 result;

	count = 1;

	if ( ( ! Legacy_Number( alternate_text, 255, &alternate ) ) ||
		( ( count_text ) && ( ( ! Legacy_Number( count_text, BDP_WATCH_MAX, &count ) ) || ( ! count ) ) ) )
	{
		fputs( "Choose an alternate setting from 0 to 255 and a notification count from 1 to 256.\n", stderr );

		return ( FALSE );
	}

	if ( ! FindMap( target, alternate, &target->InterruptIn, &sinks ) )
	{
		fputs( "No valid Bulk Display notification endpoint and stream map in this alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( Legacy_Control( reg, REQTYPE_Read | REQTYPE_Standard | REQTYPE_Interface,
		REQCODE_Get_Interface, 0, target->Interface.IFC_Num, &previous, 1 ) != 1 )
	{
		fputs( "Could not read the previous Bulk Display alternate setting.\n", stderr );

		return ( FALSE );
	}

	if ( ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, alternate ) ) )
	{
		fputs( "Could not select the Bulk Display alternate setting.\n", stderr );

		return ( FALSE );
	}

	seen = 0;
	detached = FALSE;
	result = FALSE;

	endpoint = Legacy_InterruptInput( reg, target );

	if ( endpoint )
	{
		if ( endpoint->EndPointMax == BDP_PACKET_SIZE )
		{
			while ( ( seen < count ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
			{
				actual = Legacy_InterruptRead( endpoint, data, BDP_PACKET_SIZE );

				if ( ( actual == BDP_PACKET_SIZE ) && ( data[0] == BDP_EVENT ) && ( data[1] > BDP_PACKET_SIZE ) )
				{
					tail = Legacy_InterruptRead( endpoint, data + BDP_PACKET_SIZE, data[1] - BDP_PACKET_SIZE );

					actual = tail < 0 ? tail : actual + tail;
				}

				if ( actual < 0 )
				{
					detached = endpoint->IORequests[0]->io_Error == USB2Err_Device_Detached;

					fputs( detached ? "Bulk Display device disconnected.\n" : "Bulk Display notification read failed or timed out.\n", stderr );

					break;
				}

				if ( ! ShowNotification( data, actual, sinks ) )
				{
					fputs( "Invalid Bulk Display notification.\n", stderr );

					break;
				}

				seen++;
			}

			result = seen == count;
		}
		else
		{
			fputs( "Invalid Bulk Display notification endpoint packet size.\n", stderr );
		}

		USB2_EPRes_Release( endpoint );
	}
	else
	{
		fputs( "Could not open the Bulk Display notification endpoint.\n", stderr );
	}

	if ( ( ! detached ) && ( previous != alternate ) && ( ! USB2_Ifc_SetAlt( reg, &target->Interface, previous ) ) )
	{
		fputs( "Could not restore the previous Bulk Display alternate setting.\n", stderr );

		result = FALSE;
	}

	return ( result );
}

// --
