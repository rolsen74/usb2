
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

#define I3C_WIRE_TIMEOUT 5000000U
#define I3C_WIRE_CHUNK 16384U

S32
Legacy_I3CName( USB2_ID interface, const char *kind, char *name, U32 size )
{
	struct TimeVal time;

	S32 actual;

	if ( USB2_Attr_Get( 0, USB2Tag_Stack_StartupTime, &time, sizeof( time ) ) != sizeof( time ) )
	{
		return ( FALSE );
	}

	actual = snprintf( name, size, USB2_ENV( "I3C-%s-%08lx%08lx-%016llX" ), kind,
		(unsigned long) time.Seconds, (unsigned long) time.Microseconds,
		(unsigned long long) interface );

	return ( actual >= 0 && (U32) actual < size );
}

// --

S32
Legacy_I3CBlocked( USB2_ID interface )
{
	char marker[80];
	char data[4];
	LONG actual;

	if ( ! Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) )
	{
		return ( TRUE );
	}

	actual = GetVar( marker, data, sizeof( data ), GVF_GLOBAL_ONLY );

	if ( USB2_EnvMissing( IDOS, actual ) )
	{
		return ( FALSE );
	}

	fputs( actual >= 0 ? "An I3C request is unresolved. Use drain, abort, cancel, resume, or reset.\n" :
		"Could not check the outstanding I3C request record.\n", stderr );

	return ( TRUE );
}

// --

S32
Legacy_I3CRecord( USB2_ID interface, U16 first, U8 count )
{
	char marker[80];
	char data[3];

	if ( ! Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) )
	{
		return ( FALSE );
	}

	data[0] = first;
	data[1] = first >> 8;
	data[2] = count;

	return ( USB2_SetEnv( IDOS, marker, data, sizeof( data ), I3C_STATE_FLAGS ) );
}

// --

S32
Legacy_I3CForget( USB2_ID interface )
{
	char marker[80];
	S32 removed;

	if ( ! Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) )
	{
		return ( FALSE );
	}

	removed = DeleteVar( marker, GVF_GLOBAL_ONLY );

	return ( ( removed ) || ( USB2_EnvMissing( IDOS, -1 ) ) );
}

// --

static S32
RawPending( USB2_ID interface )
{
	char marker[80];
	char data[4];

	return ( ( Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) ) &&
		( GetVar( marker, data, sizeof( data ), I3C_STATE_FLAGS ) == 3 ) && ( ! data[2] ) );
}

// --

U32
Legacy_I3CFrameCapacity( struct USB2_EPResource *in, U32 limit )
{
	U32 packet;

	packet = in->EndPointMax;

	return ( ( packet && packet <= I3C_WIRE_CHUNK ) ? limit + packet - limit % packet : 0 );
}

// --

S32
Legacy_I3CReadFrame( struct USB2_EPResource *in, U8 *response, U32 capacity, U64 deadline )
{
	U64 now;
	U8 *discard;
	U8 *buffer;
	U32 received;
	U32 size;
	S32 amount;
	S32 result;

	received = 0;
	discard = NULL;
	result = -1;

	for ( ;; )
	{
		now = Legacy_I3CNow();

		if ( ( ! now ) || ( now >= deadline ) || ( CheckSignal( SIGBREAKF_CTRL_C ) ) )
		{
			break;
		}

		size = capacity - received;

		if ( ! size )
		{
			if ( ! discard )
			{
				discard = malloc( I3C_WIRE_CHUNK );

				if ( ! discard )
				{
					break;
				}
			}

			buffer = discard;
			size = I3C_WIRE_CHUNK;
		}
		else
		{
			buffer = response + received;

			if ( size > I3C_WIRE_CHUNK )
			{
				size = I3C_WIRE_CHUNK;
			}
		}

		size -= size % in->EndPointMax;

		amount = Legacy_BulkTransferTimeout( in, buffer, size, TRUE, deadline - now );

		if ( ( amount < 0 ) || ( (U32) amount > size ) )
		{
			break;
		}

		if ( buffer != discard )
		{
			received += amount;
		}

		if ( (U32) amount < size )
		{
			result = discard ? -2 : (S32) received;

			break;
		}
	}

	free( discard );

	return ( result );
}

// --

S32
Legacy_I3CRaw( struct USB2_Register *reg, const struct LegacyTarget *target, char **argv, S32 vendor )
{
	struct USB2_EPResource *in;
	struct USB2_EPResource *out;
	struct I3CEvents events;
	FILE *file;

	U8 *data;
	U32 size;
	U32 capacity;
	U32 limit;
	U32 prefix;
	U64 now;
	U64 deadline;
	U16 number;
	U16 id;
	S32 failed;
	S32 actual;
	S32 recorded;
	S32 result;

	if ( ( ! Legacy_Number( argv[2], LEGACY_LIMIT, &limit ) ) ||
		( ( vendor ) && ( ! limit || ! strcmp( argv[0], "-" ) ) ) ||
		( ( ( vendor ) || ( strcmp( argv[0], "-" ) ) || ( ! RawPending( target->Interface.IFC_ID ) ) ) &&
		  ( Legacy_I3CBlocked( target->Interface.IFC_ID ) ) ) )
	{
		return ( FALSE );
	}

	in = NULL;
	out = NULL;
	data = NULL;
	recorded = FALSE;
	result = FALSE;
	number = target->Interface.IFC_Num;
	prefix = vendor ? 4 : 0;
	id = 0;

	memset( &events, 0, sizeof( events ) );

	events.Interface = target->Interface.IFC_ID;

	if ( strcmp( argv[0], "-" ) )
	{
		file = fopen( argv[0], "rb" );

		if ( ! file )
		{
			goto done;
		}

		data = malloc( LEGACY_LIMIT + 1 );
		size = data ? prefix + fread( data + prefix, 1, LEGACY_LIMIT + 1 - prefix, file ) : 0;
		failed = ferror( file );

		fclose( file );

		if ( ( failed ) || ( size < 4 ) || ( size > ( LEGACY_LIMIT & ~3U ) ) ||
			( ( ! vendor ) && ( size & 3 ) ) )
		{
			goto done;
		}

		out = Legacy_BulkEndpoint( reg, number, target->Outputs[0] );

		if ( ! out )
		{
			goto done;
		}
	}

	if ( limit )
	{
		in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

		if ( ! in )
		{
			goto done;
		}

		capacity = Legacy_I3CFrameCapacity( in, vendor ? 1024U * 1024U : limit );

		if ( ! capacity )
		{
			goto done;
		}
	}

	if ( out )
	{
		if ( vendor )
		{
			now = Legacy_I3CNow();

			if ( ! now )
			{
				goto done;
			}

			id = 1 + now % 65535;

			Legacy_I3CPutDWord( data, ( (U32) id << 16 ) | 2 );

			while ( size & 3 )
			{
				data[size++] = 0;
			}
		}

		recorded = Legacy_I3CRecord( target->Interface.IFC_ID, id, vendor ? 0xff : 0 );

		if ( ! recorded )
		{
			goto done;
		}

		out->IORequests[0]->io_AddZeroPackets = TRUE;

		if ( Legacy_BulkTransfer( out, data, size, FALSE ) != (S32) size )
		{
			goto done;
		}
	}

	if ( in )
	{
		free( data );

		data = malloc( capacity );
		now = Legacy_I3CNow();

		if ( ( ! data ) || ( ! now ) )
		{
			goto done;
		}

		deadline = now + I3C_WIRE_TIMEOUT;

		for ( ;; )
		{
			actual = Legacy_I3CReadFrame( in, data, capacity, deadline );

			if ( ( ! vendor ) || ( actual < 0 ) )
			{
				break;
			}

			if ( actual == 0 )
			{
				continue;
			}

			if ( ( actual < 4 ) || ( actual & 3 ) )
			{
				goto done;
			}

			if ( ( data[0] & 3 ) == 1 || ( data[0] & 3 ) == 3 )
			{
				if ( ! Legacy_I3CBulkEvent( &events, data, actual ) )
				{
					goto done;
				}

				continue;
			}

			if ( ( Legacy_I3CDWord( data ) & 0xffffU ) != 2 )
			{
				goto done;
			}

			if ( Legacy_I3CWord( data + 2 ) == id )
			{
				break;
			}
		}

		if ( ( vendor ) && ( actual >= 4 ) && ( ! Legacy_I3CForget( target->Interface.IFC_ID ) ) )
		{
			goto done;
		}

		if ( ( actual < 4 ) || ( actual & 3 ) || ( (U32) actual > limit ) )
		{
			fputs( "No complete I3C frame within the requested limit.\n", stderr );

			goto done;
		}

		file = fopen( argv[1], "wb" );

		if ( ! file )
		{
			goto done;
		}

		size = fwrite( data, 1, actual, file );
		failed = fclose( file );

		if ( ( failed ) || ( size != (U32) actual ) )
		{
			goto done;
		}
	}

	result = ( in ) || ( out );

	if ( ( result ) && ( ! vendor ) && ( out ) )
	{
		puts( "Raw exchange remains open. Receive remaining frames and use raw-finish once complete." );
	}

done:
	free( data );

	free( events.Data );

	if ( in )
	{
		USB2_EPRes_Release( in );
	}

	if ( out )
	{
		USB2_EPRes_Release( out );
	}

	return ( result );
}

// --

static S32
RecordState( USB2_ID interface, U16 *first, U8 *count, U16 *matched )
{
	char marker[80];
	char data[5];
	LONG actual;

	if ( ! Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) )
	{
		return ( FALSE );
	}

	actual = GetVar( marker, data, sizeof( data ), I3C_STATE_FLAGS );

	if ( ( actual != 3 ) && ( actual != 5 ) )
	{
		return ( FALSE );
	}

	*first = Legacy_I3CWord( (const U8 *) data );
	*count = (U8) data[2];
	*matched = actual == 5 ? Legacy_I3CWord( (const U8 *) data + 3 ) : 0;

	return ( ( *count == 0xff ) || ( ( *count ) && ( *count <= 16 ) && ( (U32) *first + *count <= 65536 ) &&
		( *matched < ( 1U << *count ) ) ) );
}

// --

S32
Legacy_I3CRecordProgress( USB2_ID interface, U16 first, U8 count, U16 matched )
{
	char marker[80];
	char data[5];

	if ( ! Legacy_I3CName( interface, "request", marker, sizeof( marker ) ) )
	{
		return ( FALSE );
	}

	data[0] = first;
	data[1] = first >> 8;
	data[2] = count;
	data[3] = matched;
	data[4] = matched >> 8;

	return ( USB2_SetEnv( IDOS, marker, data, sizeof( data ), I3C_STATE_FLAGS ) );
}

// --

static S32
DrainFrame( const U8 *data, U32 size, U16 first, U8 count, U16 *matched )
{
	U32 offset;
	U32 header;
	U32 id;
	U32 desc;
	U32 length;

	if ( ( size < 4 ) || ( size & 3 ) )
	{
		return ( FALSE );
	}

	if ( Legacy_I3CDWord( data ) )
	{
		return ( ( data[0] & 3 ) != 0 );
	}

	offset = 4;

	while ( offset < size )
	{
		header = Legacy_I3CDWord( data + offset );
		id = header & 0xffff;
		offset += 4;

		if ( header & 0xfcff0000U )
		{
			return ( FALSE );
		}

		desc = 0;

		if ( header & ( 1U << 25 ) )
		{
			if ( ( size - offset < 8 ) || ( Legacy_I3CDWord( data + offset + 4 ) ) )
			{
				return ( FALSE );
			}

			desc = Legacy_I3CDWord( data + offset );
			length = desc & 0x003fffff;
			offset += 8;

			if ( ( desc & 0x0fc00000U ) || ( ( length != 0 ) != ( ( header & ( 1U << 24 ) ) != 0 ) ) ||
				( ( ( length + 3 ) & ~3U ) > size - offset ) )
			{
				return ( FALSE );
			}

			offset += ( length + 3 ) & ~3U;
		}
		else if ( header & ( 1U << 24 ) )
		{
			return ( FALSE );
		}

		if ( ( id >= first ) && ( id < (U32) first + count ) && ( desc >> 28 != 6 ) )
		{
			*matched |= 1U << ( id - first );
		}
	}

	return ( TRUE );
}

// --

S32
Legacy_I3CRecovery( struct USB2_Register *reg, const struct LegacyTarget *target, const char *verb )
{
	struct USB2_EPResource *in;
	struct I3CEvents events;

	U8 request[2];
	U8 *data;
	U8 count;
	U16 first;
	U16 matched;
	U16 seen;
	S32 vendor;
	U16 index;
	U16 number;
	U32 capacity;
	U64 now;
	U64 deadline;
	S32 actual;
	S32 result;

	number = target->Interface.IFC_Num;

	if ( ! strcmp( verb, "raw-finish" ) )
	{
		return ( ( RawPending( target->Interface.IFC_ID ) ) && ( Legacy_I3CForget( target->Interface.IFC_ID ) ) );
	}

	if ( ! RecordState( target->Interface.IFC_ID, &first, &count, &matched ) )
	{
		fputs( "No structured request IDs available. Use reset for an unresolved raw exchange.\n", stderr );

		return ( FALSE );
	}

	vendor = count == 0xff;

	if ( vendor )
	{
		count = 1;
	}

	if ( matched == ( 1U << count ) - 1 )
	{
		return ( Legacy_I3CForget( target->Interface.IFC_ID ) );
	}

	if ( ! strcmp( verb, "abort" ) )
	{
		if ( target->I3CVersion < 0x0110 )
		{
			return ( FALSE );
		}

		for ( index = 0; index < count; index++ )
		{
			if ( ! ( matched & ( 1U << index ) ) )
			{
				request[0] = first + index;
				request[1] = ( first + index ) >> 8;

				// Requests that already finished may report an error here. Drain their queued replies.
				Legacy_Control( reg, I3C_CLASS_OUT, I3C_ABORT, 0, number, request, sizeof( request ) );
			}
		}
	}
	else if ( strcmp( verb, "drain" ) )
	{
		if ( ( vendor ) || ( Legacy_Control( reg, I3C_CLASS_OUT, I3C_CANCEL_RESUME, ! strcmp( verb, "resume" ), number, NULL, 0 ) != 0 ) )
		{
			return ( FALSE );
		}
	}

	in = Legacy_BulkEndpoint( reg, number, target->Inputs[0] );

	if ( ! in )
	{
		return ( FALSE );
	}

	memset( &events, 0, sizeof( events ) );

	events.Interface = target->Interface.IFC_ID;
	capacity = Legacy_I3CFrameCapacity( in, 16 * ( LEGACY_LIMIT + 2 ) + 512 );
	data = capacity ? malloc( capacity ) : NULL;
	now = Legacy_I3CNow();
	deadline = now + I3C_WIRE_TIMEOUT;
	result = FALSE;

	while ( ( data ) && ( now ) )
	{
		actual = Legacy_I3CReadFrame( in, data, capacity, deadline );

		if ( actual < 0 )
		{
			break;
		}

		if ( ! actual )
		{
			continue;
		}

		seen = matched;

		if ( ( data[0] & 3 ) == 1 || ( data[0] & 3 ) == 3 )
		{
			if ( ! Legacy_I3CBulkEvent( &events, data, actual ) )
			{
				break;
			}

			continue;
		}

		if ( vendor )
		{
			if ( ( actual >= 4 ) && ( ! ( actual & 3 ) ) &&
				( Legacy_I3CDWord( data ) == ( (U32) first << 16 | 2U ) ) )
			{
				result = Legacy_I3CForget( target->Interface.IFC_ID );

				break;
			}

			continue;
		}

		if ( ! DrainFrame( data, actual, first, count, &seen ) )
		{
			break;
		}

		if ( seen == ( 1U << count ) - 1 )
		{
			result = Legacy_I3CForget( target->Interface.IFC_ID );

			break;
		}

		if ( seen != matched )
		{
			if ( ! Legacy_I3CRecordProgress( target->Interface.IFC_ID, first, count, seen ) )
			{
				break;
			}

			matched = seen;
		}
	}

	free( data );

	free( events.Data );

	USB2_EPRes_Release( in );

	return ( result );
}

// --
