
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U32
Command( struct AudioUnit *unit, U8 interface, U16 entity, U16 selector,
	U16 attribute, U16 channel, U8 pin, U32 read, U8 *buffer, U16 length, const struct IOStdReq *ioreq )
{
	U8 address[12];
	U8 command[16];

	U32 actual;
	U32 index;

	for( index = 0; index < sizeof( address ); index++ )
	{
		address[index] = 0;
	}

	address[0] = entity;
	address[1] = entity >> 8;
	address[2] = selector;
	address[3] = selector >> 8;
	address[4] = attribute;
	address[5] = attribute >> 8;
	address[6] = channel;
	address[7] = channel >> 8;
	address[8] = channel;
	address[9] = channel >> 8;
	address[10] = pin;

	ObtainSemaphore( &unit->Base->ControlSemaphore );

	if ( ( ioreq ) && ( ioreq->io_Flags & AUDIO_IO_ABORT ) )
	{
		ReleaseSemaphore( &unit->Base->ControlSemaphore );

		return ( 0 );
	}

	if ( read )
	{
		actual = Audio_ControlTransfer( unit, 2, 0, interface, FALSE, address, sizeof( address ) );

		if ( actual == sizeof( address ) )
		{
			actual = Audio_ControlTransfer( unit, 2, 0, interface, TRUE, buffer, length );
		}
		else
		{
			actual = 0;
		}
	}
	else
	{
		actual = 0;

		if ( length <= sizeof( command ) - sizeof( address ) )
		{
			CopyMem( address, command, sizeof( address ) );

			CopyMem( buffer, command + sizeof( address ), length );

			if ( ( ! ioreq ) || ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) ) )
			{
				actual = Audio_ControlTransfer( unit, 1, 0, interface, FALSE, command, sizeof( address ) + length );

				actual = ( actual == sizeof( address ) + length ) ? length : 0;
			}
		}
	}

	ReleaseSemaphore( &unit->Base->ControlSemaphore );

	return ( actual );
}

// --

SEC_CODE U32
Audio_UAC4Command( struct AudioUnit *unit, U8 interface, U16 entity, U16 selector,
	U16 attribute, U32 read, U8 *buffer, U16 length )
{
	return ( Command( unit, interface, entity, selector, attribute, 0, 0, read, buffer, length, NULL ) );
}

// --

SEC_CODE U32
Audio_UAC4AddressControl( struct AudioUnit *unit, const struct AudioUAC4Address *address,
	U16 attribute, U32 read, U8 *buffer, U16 length, const struct IOStdReq *ioreq )
{
	return ( Command( unit, address->Interface, address->Entity, address->Selector,
		attribute, address->Channel, address->Pin, read, buffer, length, ioreq ) );
}

// --

SEC_CODE U32
Audio_UAC4FeatureControl( struct AudioUnit *unit, const struct AudioUAC4Feature *feature,
	U16 attribute, U32 read, U8 *buffer, U16 length, const struct IOStdReq *ioreq )
{
	return ( Command( unit, feature->Interface, feature->Entity, feature->Selector,
		attribute, feature->Channel, 1, read, buffer, length, ioreq ) );
}

// --

SEC_CODE U8 *
Audio_UAC4Descriptor( struct AudioUnit *unit, U8 interface, U16 id )
{
	U8 header[64];
	U8 *data;
	U16 length;
	U32 index;
	U32 actual;

	if ( ! id )
	{
		return ( NULL );
	}

	actual = Audio_UAC4Command( unit, interface, id, 0, 6, TRUE, header, sizeof( header ) );

	if ( ( actual < 10 ) || ( header[2] != 1 ) || ( header[3] ) || ( ( header[6] | ( (U16) header[7] << 8 ) ) != id ) )
	{
		return ( NULL );
	}

	length = header[0] | ( (U16) header[1] << 8 );

	if ( ( length < 10 ) || ( actual != ( length < sizeof( header ) ? length : sizeof( header ) ) ) )
	{
		return ( NULL );
	}

	data = AllocVecTags( length, TAG_END );

	if ( ! data )
	{
		return ( NULL );
	}

	if ( length <= sizeof( header ) )
	{
		CopyMem( header, data, length );

		return ( data );
	}

	if ( Audio_UAC4Command( unit, interface, id, 0, 6, TRUE, data, length ) != length )
	{
		FreeVec( data );

		return ( NULL );
	}

	for( index = 0; index < sizeof( header ); index++ )
	{
		if ( header[index] != data[index] )
		{
			FreeVec( data );

			return ( NULL );
		}
	}

	return ( data );
}

// --
