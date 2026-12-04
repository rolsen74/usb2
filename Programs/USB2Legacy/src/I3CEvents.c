
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "Legacy.h"
#include "I3C.h"
#include <proto/dos.h>
#include <devices/usb2env.h>

// --

#define I3C_EVENT_LIMIT ( 1024U * 1024U )
#define I3C_EVENT_TIMEOUT 5000000U

S32
Legacy_I3CReadEvent( struct USB2_EPResource *resource, U8 *event, U32 timeout )
{
	struct USB2_IORequest *io;

	U8 bytes[64];
	U32 code;
	U8 type;
	S32 error;

	io = resource->IORequests[0];
	io->io_Command = CMD_READ;
	io->io_Data = bytes;
	io->io_Length = resource->EndPointMax < sizeof( bytes ) ? resource->EndPointMax : sizeof( bytes );
	io->io_TimeOut = timeout;
	io->io_AllowShortPackets = TRUE;

	error = DoIO( (PTR) io );

	io->io_Data = NULL;

	if ( error == USB2Err_Host_Timeout )
	{
		return ( 0 );
	}

	if ( error == USB2Err_Host_Stall )
	{
		USB2_EPRes_Destall( resource );
	}

	if ( ( error ) || ( io->io_Actual != 4 ) )
	{
		return ( -1 );
	}

	type = bytes[0];

	code = Legacy_I3CWord( bytes + 1 );

	if ( ( type && type <= I3C_DISCOVERY_STATUS && type != I3C_IBI_STATUS && type != I3C_DEVICE_STATUS && bytes[3] ) ||
		( type == I3C_IBI_STATUS && ( ( bytes[3] & 0x80 ) || ( ( code == 5 || code == 6 ) && bytes[3] != 2 ) ) ) )
	{
		fputs( "Malformed I3C notification.\n", stderr );

		return ( -1 );
	}

	memcpy( event, bytes, 4 );

	return ( 1 );
}

// --

static void
Describe( const U8 *event )
{
	static const char *const types[] =
	{
		NULL, "bus initialization", "address change", "bus error", "in-band interrupt",
		"active controller event", "stall on NACK", "bridge status", "target discovery"
	};
	static const char *const codes[][9] =
	{
		[I3C_BUS_INITIALIZATION_STATUS] = { "successful", "could not enable bus",
			"discovery or address assignment failed", "target table update failed" },
		[I3C_ADDRESS_CHANGE_STATUS] = { "all addresses changed", "address change failed",
			"Hot-Join address assigned", "Hot-Join address assignment failed" },
		[I3C_BUS_ERROR] = { NULL, "incorrect CCC format", "incorrect transmitted data",
			"broadcast address NACK", "new controller failed to drive the bus" },
		[I3C_IBI_STATUS] = { NULL, "acknowledged without data", "acknowledged with data", "automatic pending read",
			"NACK", "Hot-Join acknowledged", "Hot-Join NACK", "controller role request acknowledged", "controller role request NACK" },
		[I3C_CONTROLLER_EVENT] = { NULL, NULL, "CCC received", "read requested", "write requested" },
		[I3C_DISCOVERY_STATUS] = { "successful", "discovery failed" }
	};
	const char *description;
	U32 code;
	U8 type;

	type = event[0];

	code = Legacy_I3CWord( event + 1 );

	printf( "I3C notification %02X code %04X", type, (unsigned) code );

	if ( type && type <= I3C_DISCOVERY_STATUS )
	{
		printf( " (%s)", types[type] );

		description = code < 9 ? codes[type][code] : NULL;

		if ( description )
		{
			printf( " %s", description );
		}
	}

	if ( type == I3C_IBI_STATUS )
	{
		printf( " target %02X", event[3] );
	}
	else if ( type == I3C_NACK_STATUS )
	{
		printf( " request %04X", (unsigned) code );
	}
	else if ( type == I3C_DEVICE_STATUS )
	{
		printf( "%s%s vendor %02X/%02X", code & 2 ? " firmware error" : "",
			code & 4 ? " hardware error" : "", (unsigned) ( code >> 8 ), event[3] );
	}

	putchar( '\n' );
}

// --

static S32 HandleNotice( struct USB2_Register *reg, const struct LegacyTarget *target, const U8 *event );

// --

static S32
Receipt( USB2_ID interface, U8 address, S32 pending, S32 operation )
{
	char name[80];
	signed char counts[256];
	LONG actual;
	U32 item;

	if ( ! Legacy_I3CName( interface, "ibi", name, sizeof( name ) ) )
	{
		return ( -1 );
	}

	actual = GetVar( name, (STRPTR) counts, sizeof( counts ), I3C_STATE_FLAGS );

	if ( USB2_EnvMissing( IDOS, actual ) )
	{
		memset( counts, 0, sizeof( counts ) );
	}
	else if ( actual != sizeof( counts ) )
	{
		return ( -1 );
	}

	item = address + ( pending ? 128 : 0 );

	if ( operation > 0 )
	{
		if ( counts[item] == 127 )
		{
			return ( -1 );
		}

		counts[item]++;
	}
	else
	{
		if ( counts[item] <= 0 )
		{
			if ( ! operation )
			{
				return ( 0 );
			}

			if ( counts[item] == -127 )
			{
				return ( -1 );
			}
		}

		counts[item]--;
	}

	return ( USB2_SetEnv( IDOS, name, (STRPTR) counts, sizeof( counts ), I3C_STATE_FLAGS ) ? 1 : -1 );
}

// --

S32
Legacy_I3CClearEvents( USB2_ID interface )
{
	char name[80];

	if ( ! Legacy_I3CName( interface, "ibi", name, sizeof( name ) ) )
	{
		return ( FALSE );
	}

	if ( ( ! DeleteVar( name, GVF_GLOBAL_ONLY ) ) && ( ! USB2_EnvMissing( IDOS, -1 ) ) )
	{
		return ( FALSE );
	}

	if ( ! Legacy_I3CName( interface, "credit", name, sizeof( name ) ) )
	{
		return ( FALSE );
	}

	return ( ( DeleteVar( name, GVF_GLOBAL_ONLY ) ) || ( USB2_EnvMissing( IDOS, -1 ) ) );
}

// --

S32
Legacy_I3CWaitEvent( struct USB2_Register *reg, const struct LegacyTarget *target,
	struct USB2_EPResource *resource, U8 type, U16 *code )
{
	U8 event[4];
	U64 now;
	U64 deadline;

	now = Legacy_I3CNow();
	deadline = now + I3C_EVENT_TIMEOUT;

	while ( ( now ) && ( now < deadline ) && ( ! CheckSignal( SIGBREAKF_CTRL_C ) ) )
	{
		if ( Legacy_I3CReadEvent( resource, event, deadline - now ) != 1 )
		{
			break;
		}

		Describe( event );

		if ( event[0] == type )
		{
			*code = Legacy_I3CWord( event + 1 );

			// Hot-Join completion shares the address-change event type.
			if ( ( type != I3C_ADDRESS_CHANGE_STATUS ) || ( *code <= 1 ) )
			{
				return ( TRUE );
			}
		}

		if ( ! HandleNotice( reg, target, event ) )
		{
			break;
		}

		now = Legacy_I3CNow();
	}

	return ( FALSE );
}

// --

static S32
CreditAcknowledged( USB2_ID interface, U8 address )
{
	char name[80];
	char recorded[4];
	LONG actual;

	if ( ! Legacy_I3CName( interface, "credit", name, sizeof( name ) ) )
	{
		return ( FALSE );
	}

	actual = GetVar( name, recorded, sizeof( recorded ), I3C_STATE_FLAGS );

	if ( USB2_EnvMissing( IDOS, actual ) )
	{
		return ( TRUE );
	}

	return ( ( actual == 1 ) && ( ( (U8) recorded[0] != address ) || ( DeleteVar( name, GVF_GLOBAL_ONLY ) ) ) );
}

// --

S32
Legacy_I3CBulkEvent( struct I3CEvents *events, const U8 *data, U32 size )
{
	U8 *grown;
	U32 header;
	U32 footer;
	U32 sequence;
	U32 length;
	U32 index;
	U32 valid;
	U8 address;

	if ( ( size < 4 ) || ( size & 3 ) )
	{
		return ( FALSE );
	}

	header = Legacy_I3CDWord( data );

	if ( ( header & 3 ) == 3 )
	{
		if ( ( header & 0xffff00fcU ) || ( !( data[1] ) ) || ( size != 4 + 4U * data[1] ) )
		{
			return ( FALSE );
		}

		for ( index = 4; index < size; index += 4 )
		{
			if ( ( data[index] & 0x80 ) || ( data[index + 1] ) )
			{
				return ( FALSE );
			}
		}

		for ( index = 4; index < size; index += 4 )
		{
			printf( "I3C target %02X has %u IBI credits.\n", data[index],
				(unsigned) Legacy_I3CWord( data + index + 2 ) );

			if ( ( events->Interface ) && ( ! CreditAcknowledged( events->Interface, data[index] ) ) )
			{
				return ( FALSE );
			}

			if ( events->CreditAddress == data[index] )
			{
				events->CreditConfirmed = TRUE;
			}
		}

		return ( TRUE );
	}

	if ( ( ( header & 0xffffU ) != 1 ) || ( size < 8 ) )
	{
		return ( FALSE );
	}

	footer = Legacy_I3CDWord( data + size - 4 );
	sequence = header >> 16;
	length = size - 8;
	valid = ( footer >> 14 ) & 3;
	address = footer & 0x7f;

	if ( ( footer & 0xfffe0080U ) || ( ( valid ) && ( length < 4 ) ) ||
		( ( events->Sequence ) && ( ( sequence != events->Sequence ) || ( address != events->Address ) ) ) ||
		( ( ! events->Sequence ) && ( sequence ) ) )
	{
		return ( FALSE );
	}

	if ( valid )
	{
		length -= 4 - valid;

		for ( index = 4 + length; index < size - 4; index++ )
		{
			if ( data[index] )
			{
				return ( FALSE );
			}
		}
	}

	if ( footer & ( 1U << 12 ) )
	{
		if ( ! events->Pending )
		{
			events->Pending = TRUE;
			events->PendingOffset = events->Length;
		}
	}
	else if ( events->Pending )
	{
		return ( FALSE );
	}

	events->Flags |= footer;

	if ( length > I3C_EVENT_LIMIT - events->Length )
	{
		return ( FALSE );
	}

	if ( length )
	{
		grown = realloc( events->Data, events->Length + length );

		if ( ! grown )
		{
			return ( FALSE );
		}

		events->Data = grown;

		memcpy( events->Data + events->Length, data + 4, length );
	}

	events->Length += length;
	events->Address = address;

	if ( footer & ( 1U << 13 ) )
	{
		printf( "I3C IBI target %02X%s%s%s, %u bytes", address,
			events->Pending ? " with pending read" : "",
			events->Flags & ( 1U << 9 ) ? " bus error" : "",
			events->Flags & ( 1U << 16 ) ? " credits exhausted" : "", (unsigned) events->Length );

		for ( index = 0; index < events->Length; index++ )
		{
			if ( ( events->Pending ) && ( index == events->PendingOffset ) )
			{
				fputs( " |", stdout );
			}

			printf( " %02X", events->Data[index] );
		}

		putchar( '\n' );

		free( events->Data );

		events->Data = NULL;
		events->Length = 0;
		events->Sequence = 0;
		events->CompletedAddress = address;
		events->CompletedPending = events->Pending;
		events->Completed = TRUE;
		events->Pending = FALSE;
		events->Flags = 0;

		if ( ( events->Interface ) &&
			( ( ! events->Waiting ) || ( events->WaitAddress != address ) || ( events->WaitPending != events->CompletedPending ) ) &&
			( Receipt( events->Interface, address, events->CompletedPending, TRUE ) < 0 ) )
		{
			return ( FALSE );
		}
	}
	else
	{
		events->Sequence = sequence + 1;
	}

	return ( TRUE );
}

// --

static S32
ReadEvents( struct USB2_EPResource *in, struct I3CEvents *events, U8 address, S32 pending, S32 credits )
{
	U8 *bytes;
	U32 capacity;
	U64 now;
	U64 deadline;
	S32 amount;
	S32 result;

	capacity = Legacy_I3CFrameCapacity( in, I3C_EVENT_LIMIT );
	bytes = capacity ? malloc( capacity ) : NULL;
	now = Legacy_I3CNow();
	deadline = now + I3C_EVENT_TIMEOUT;
	result = FALSE;
	events->Waiting = ! credits;
	events->WaitAddress = address;
	events->WaitPending = pending;

	while ( ( bytes ) && ( now ) )
	{
		amount = Legacy_I3CReadFrame( in, bytes, capacity, deadline );

		if ( amount < 0 )
		{
			break;
		}

		if ( ! amount )
		{
			continue;
		}

		if ( ( bytes[0] & 3 ) != 1 && ( bytes[0] & 3 ) != 3 )
		{
			fputs( "Unexpected command response while waiting for an I3C event.\n", stderr );

			break;
		}

		events->Completed = FALSE;

		if ( ! Legacy_I3CBulkEvent( events, bytes, amount ) )
		{
			break;
		}

		if ( credits ? events->CreditConfirmed : ( events->Completed && events->CompletedAddress == address && events->CompletedPending == pending ) )
		{
			result = TRUE;

			break;
		}
	}

	free( bytes );

	events->Waiting = FALSE;

	return ( result );
}

// --

static S32
HandleNotice( struct USB2_Register *reg, const struct LegacyTarget *target, const U8 *event )
{
	struct USB2_EPResource *in;
	struct I3CEvents events;

	U32 code;
	U16 number;
	S32 pending;
	S32 received;
	S32 result;

	code = Legacy_I3CWord( event + 1 );
	number = target->Interface.IFC_Num;

	if ( ( event[0] == I3C_ADDRESS_CHANGE_STATUS ) && ( code == 2 ) )
	{
		return ( Legacy_I3CListTargets( reg, number, TRUE ) );
	}

	if ( ( event[0] != I3C_IBI_STATUS ) || ( code != 2 && code != 3 ) )
	{
		return ( TRUE );
	}

	pending = code == 3;

	received = Receipt( target->Interface.IFC_ID, event[3], pending, FALSE );

	if ( received )
	{
		return ( received > 0 );
	}

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	memset( &events, 0, sizeof( events ) );

	events.Interface = target->Interface.IFC_ID;

	result = ReadEvents( in, &events, event[3], pending, FALSE );

	free( events.Data );

	USB2_EPRes_Release( in );

	return ( result );
}

// --

S32
Legacy_I3CWatch( struct USB2_Register *reg, const struct LegacyTarget *target, S32 continuous )
{
	struct USB2_EPResource *interrupt;

	U8 event[4];
	S32 status;
	S32 result;
	S32 blocked;

	blocked = Legacy_I3CBlocked( target->Interface.IFC_ID );

	if ( ( blocked ) && ( continuous ) )
	{
		return ( FALSE );
	}

	interrupt = Legacy_InterruptInput( reg, target );

	if ( ! interrupt )
	{
		return ( FALSE );
	}

	result = FALSE;

	while ( ! CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		status = Legacy_I3CReadEvent( interrupt, event, LEGACY_TIMEOUT );

		if ( ( status < 0 ) || ( ( ! status ) && ( ! continuous ) ) )
		{
			result = FALSE;

			break;
		}

		if ( ! status )
		{
			continue;
		}

		Describe( event );

		if ( blocked )
		{
			// Bulk belongs to the unresolved command. The reader can report NACK without touching it.
			if ( event[0] == I3C_IBI_STATUS && ( Legacy_I3CWord( event + 1 ) == 2 || Legacy_I3CWord( event + 1 ) == 3 ) )
			{
				if ( Receipt( target->Interface.IFC_ID, event[3], Legacy_I3CWord( event + 1 ) == 3, -1 ) < 0 )
				{
					result = FALSE;

					break;
				}

				fputs( "Use drain to process any IBI data queued with the pending command.\n", stderr );
			}

			result = TRUE;

			break;
		}

		result = HandleNotice( reg, target, event );

		if ( ( ! result ) || ( ! continuous ) )
		{
			break;
		}
	}

	USB2_EPRes_Release( interrupt );

	return ( result );
}

// --

S32
Legacy_I3CCredits( struct USB2_Register *reg, const struct LegacyTarget *target, U8 address, U16 count, S32 increment )
{
	struct USB2_EPResource *in;
	struct I3CEvents events;

	char name[80];
	char recorded[4];
	U8 data[8];
	U16 number;
	LONG actual;
	S32 result;

	if ( ! ( target->I3CAttributes & I3C_DESC_CREDITS ) )
	{
		return ( FALSE );
	}

	if ( ! Legacy_I3CName( target->Interface.IFC_ID, "credit", name, sizeof( name ) ) )
	{
		return ( FALSE );
	}

	actual = GetVar( name, recorded, sizeof( recorded ), I3C_STATE_FLAGS );

	if ( count )
	{
		if ( ! USB2_EnvMissing( IDOS, actual ) )
		{
			fputs( "An I3C credit update is unresolved. Use credits-drain ADDRESS or reset.\n", stderr );

			return ( FALSE );
		}
	}
	else if ( ( actual != 1 ) || ( (U8) recorded[0] != address ) )
	{
		return ( FALSE );
	}

	number = target->Interface.IFC_Num;

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	memset( &events, 0, sizeof( events ) );

	events.Interface = target->Interface.IFC_ID;
	events.CreditAddress = address;

	memset( data, 0, sizeof( data ) );

	data[0] = 1;
	data[4] = address;
	data[5] = increment ? 1 : 0;
	data[6] = count;
	data[7] = count >> 8;

	recorded[0] = address;
	result = ( ( ! count ) ||
		( ( USB2_SetEnv( IDOS, name, recorded, 1, I3C_STATE_FLAGS ) ) &&
		  ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_IBI_CREDITS, 0, number, data, sizeof( data ) ) == sizeof( data ) ) ) ) &&
		( ReadEvents( in, &events, address, FALSE, TRUE ) );

	free( events.Data );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
