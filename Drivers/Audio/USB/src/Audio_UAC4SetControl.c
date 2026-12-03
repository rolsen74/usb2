
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

#define UAC4_CUR 1
#define UAC4_NEXT 2
#define UAC4_COMMIT 0xfe

struct AudioUAC4CommitFailure
{
	struct AudioUAC4CommitFailure *Next;
	USB2_ID Device;
	U8 Interface;
};

// --

static U16
Word( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static S32
ScopeContains( struct AudioUnit *unit, const struct AudioUAC4Address *address, U16 group )
{
	U8 *data;
	const U8 *member;

	U32 index;
	U32 matches;
	U16 count;

	if ( ! group )
	{
		return ( TRUE );
	}

	data = Audio_UAC4Descriptor( unit, address->Interface, group );

	if ( ! data )
	{
		return ( FALSE );
	}

	matches = 0;

	if ( ( Word( data ) >= 12 ) && ( Word( data + 4 ) == AUDIO_UAC4_COMMIT_GROUP_DESCRIPTOR ) )
	{
		count = Word( data + 10 );

		if ( Word( data ) == 12U + 10U * count )
		{
			for( index = 0; index < count; index++ )
			{
				member = data + 12 + 10 * index;

				if ( ( Word( member ) == address->Selector ) && ( Word( member + 2 ) == address->Entity ) &&
					( Word( member + 4 ) == address->Channel ) && ( Word( member + 6 ) == address->Channel ) &&
					( Word( member + 8 ) == address->Pin ) )
				{
					matches++;
				}
			}
		}
	}

	FreeVec( data );

	return ( matches == 1 );
}

// --

static S32
Commit( struct AudioUnit *unit, U8 interface, U16 group )
{
	U8 data[2];

	data[0] = group;
	data[1] = group >> 8;

	return ( Audio_ControlTransfer( unit, UAC4_COMMIT, 0, interface, FALSE, data, sizeof( data ) ) == sizeof( data ) );
}

// --

static S32
CommitBlocked( struct AudioBase *base, USB2_ID device, U8 interface )
{
	struct AudioUAC4CommitFailure **link;
	struct AudioUAC4CommitFailure *entry;

	U32 size;

	link = &base->CommitFailures;

	while(( entry = *link ))
	{
		if ( entry->Device == device )
		{
			if ( entry->Interface == interface )
			{
				return ( TRUE );
			}
		}
		else if ( USB2_Attr_Get( entry->Device, USB2Tag_Attr_DeviceSize, &size, sizeof( size ) ) != sizeof( size ) )
		{
			*link = entry->Next;

			FreeVec( entry );

			continue;
		}

		link = &entry->Next;
	}

	return ( FALSE );
}

// --

static S32
VerifyValue( struct AudioUnit *unit, const struct AudioUAC4Address *address, const U8 *expected, U16 length )
{
	U8 value[5];
	U32 index;

	if ( Audio_UAC4AddressControl( unit, address, UAC4_CUR, TRUE, value, length + 1, NULL ) != length )
	{
		return ( FALSE );
	}

	for( index = 0; index < length; index++ )
	{
		if ( value[index] != expected[index] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
CheckChanges( struct AudioUnit *unit, const struct AudioUAC4Change *changes, U32 count, U16 group, S32 restore )
{
	const struct AudioUAC4Change *change;

	U32 index;

	for( index = 0; index < count; index++ )
	{
		change = &changes[index];

		if ( ! change->Changed )
		{
			continue;
		}

		if ( ( ! ScopeContains( unit, &change->Address, group ) ) ||
			( ! VerifyValue( unit, &change->Address, restore ? change->Previous : change->Value, change->Width ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
CheckScope( struct AudioUnit *unit, const struct AudioUAC4Change *changes, U32 count, U16 group )
{
	U32 index;

	for( index = 0; ( group ) && ( index < count ); index++ )
	{
		if ( ( changes[index].Changed ) && ( ! ScopeContains( unit, &changes[index].Address, group ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

static S32
RestoreChanges( struct AudioUnit *unit, struct AudioUAC4Change *changes, U32 count, U16 group )
{
	struct AudioUAC4Change *change;

	U32 index;

	if ( ! CheckScope( unit, changes, count, group ) )
	{
		return ( FALSE );
	}

	for( index = 0; index < count; index++ )
	{
		change = &changes[index];

		if ( ( change->Changed ) && ( Audio_UAC4AddressControl( unit, &change->Address,
			UAC4_NEXT, FALSE, change->Previous, change->Width, NULL ) != change->Width ) )
		{
			return ( FALSE );
		}
	}

	return ( ( CheckScope( unit, changes, count, group ) ) &&
		( Commit( unit, changes[0].Address.Interface, group ) ) &&
		( CheckChanges( unit, changes, count, group, TRUE ) ) );
}

// --

static S32
SetNext( struct AudioUnit *unit, struct AudioUAC4Change *changes, U32 count, const struct IOStdReq *ioreq )
{
	struct AudioUAC4CommitFailure *entry;
	struct USB2_IORequest *control;
	struct AudioUAC4Change *change;

	USB2_ID device;
	U16 group;
	U8 previous[5];
	U32 index;
	U32 item;
	U32 attempted;
	S32 changed;
	S32 committed;
	S32 accepted;
	S32 error;

	device = unit->StartMsg->Function->FKT_ID;
	group = unit->CommitGroup;
	changed = FALSE;
	attempted = 0;
	accepted = FALSE;

	if ( ( ! count ) || ( ! device ) )
	{
		return ( FALSE );
	}

	for( item = 0; item < count; item++ )
	{
		change = &changes[item];

		if ( ( ! change->Width ) || ( change->Width > sizeof( change->Previous ) ) ||
			( change->Address.Interface != changes[0].Address.Interface ) ||
			( Audio_UAC4AddressControl( unit, &change->Address, UAC4_CUR, TRUE, previous, change->Width + 1, ioreq ) != change->Width ) )
		{
			return ( FALSE );
		}

		change->Changed = FALSE;

		for( index = 0; index < change->Width; index++ )
		{
			change->Previous[index] = previous[index];
			change->Changed |= change->Value[index] != previous[index];
		}

		changed |= change->Changed;
	}

	if ( ! changed )
	{
		return ( TRUE );
	}

	if ( ( CommitBlocked( unit->Base, device, changes[0].Address.Interface ) ) ||
		( ! CheckScope( unit, changes, count, group ) ) )
	{
		return ( FALSE );
	}

	entry = AllocVecTags( sizeof( *entry ), TAG_END );

	if ( ! entry )
	{
		return ( FALSE );
	}

	control = unit->Register->Res_Control->IORequests[0];

	for( item = 0; item < count; item++ )
	{
		change = &changes[item];

		if ( ( ioreq ) && ( ioreq->io_Flags & AUDIO_IO_ABORT ) )
		{
			break;
		}

		if ( ! change->Changed )
		{
			continue;
		}

		// Even a failed NEXT may have armed the control at the device.
		attempted = item + 1;

		if ( Audio_UAC4AddressControl( unit, &change->Address, UAC4_NEXT, FALSE,
			change->Value, change->Width, NULL ) != change->Width )
		{
			break;
		}
	}

	if ( ( item == count ) && ( CheckScope( unit, changes, count, group ) ) &&
		( ( ! ioreq ) || ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) ) ) )
	{
		accepted = Commit( unit, changes[0].Address.Interface, group );
	}

	committed = ( accepted ) && ( CheckChanges( unit, changes, count, group, FALSE ) );

	// A STALL can occur before the COMMIT data reaches the device.
	if ( ( attempted ) && ( ! committed ) && ( ( ! accepted ) || ( group ) ||
		( ( ioreq ) && ( ioreq->io_Command == AUDIO_CMD_SET_UAC4_FEATURE_BATCH ) ) ) )
	{
		error = control->io_Error;

		if ( ( error == USB2Err_Device_Detached ) || ( ! RestoreChanges( unit, changes, attempted, group ) ) )
		{
			entry->Device = device;
			entry->Interface = changes[0].Address.Interface;
			entry->Next = unit->Base->CommitFailures;
			unit->Base->CommitFailures = entry;
			entry = NULL;

			AUDIO_TRACE( "UAC4 interface %lu staging state uncertain, reconnect required\n",
				(U32) changes[0].Address.Interface );
		}

		if ( control->io_Error != USB2Err_Device_Detached )
		{
			control->io_Error = error;
		}
	}

	FreeVec( entry );

	return ( committed );
}

// --

SEC_CODE S32
Audio_UAC4SetChanges( struct AudioUnit *unit, struct AudioUAC4Change *changes, U32 count,
	const struct IOStdReq *ioreq )
{
	S32 written;

	ObtainSemaphore( &unit->Base->ControlSemaphore );

	written = SetNext( unit, changes, count, ioreq );

	ReleaseSemaphore( &unit->Base->ControlSemaphore );

	return ( written );
}

// --

SEC_CODE S32
Audio_UAC4SetControl( struct AudioUnit *unit, const struct AudioUAC4Address *address,
	U8 caps, U8 *value, U16 length, const struct IOStdReq *ioreq )
{
	struct AudioUAC4Change change;

	if ( ( caps & AUDIO_UAC4_CAP_CUR ) && ( ( ! unit->CommitGroup ) || ( ! ( caps & AUDIO_UAC4_CAP_NEXT ) ) ) )
	{
		return ( Audio_UAC4AddressControl( unit, address, UAC4_CUR, FALSE, value, length, ioreq ) == length );
	}

	if ( ! ( caps & AUDIO_UAC4_CAP_NEXT ) )
	{
		return ( FALSE );
	}

	if ( ( ! length ) || ( length > sizeof( change.Value ) ) )
	{
		return ( FALSE );
	}

	change.Address = *address;
	change.Width = length;

	CopyMem( value, change.Value, length );

	return ( Audio_UAC4SetChanges( unit, &change, 1, ioreq ) );
}

// --
