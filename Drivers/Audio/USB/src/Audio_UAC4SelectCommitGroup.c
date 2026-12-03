
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

static U16
Word( const U8 *data )
{
	return ( data[0] | ( (U16) data[1] << 8 ) );
}

// --

static S32
SupportsGroups( struct AudioUnit *unit, const U8 *control, const U8 *limit, const struct IOStdReq *ioreq )
{
	const U8 *list;
	U8 *data;

	U32 index;
	S32 supported;

	for( list = control + control[0]; ( list < limit ) && ( list[1] != DSCTYPE_Interface ); list += list[0] )
	{
		if ( ( list[0] < 4 ) || ( ( list[1] != 0x21 ) && ( list[1] != 0x24 ) ) || ( list[2] != 1 ) ||
			( list[0] != 4U + 2U * list[3] ) )
		{
			continue;
		}

		for( index = 0; index < list[3]; index++ )
		{
			if ( ioreq->io_Flags & AUDIO_IO_ABORT )
			{
				return ( FALSE );
			}

			data = Audio_UAC4Descriptor( unit, control[2], Word( list + 4 + 2 * index ) );

			if ( ! data )
			{
				return ( FALSE );
			}

			if ( Word( data + 4 ) == 1 )
			{
				supported = ( Word( data ) == 14 ) && ( data[10] & 2 );

				FreeVec( data );

				return ( supported );
			}

			FreeVec( data );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
Audio_UAC4SelectCommitGroup( struct AudioUnit *unit, struct IOStdReq *ioreq, U16 *selection )
{
	struct USB2_IORequest *transfer;

	const U8 *control;
	U8 *data;

	U32 size;
	U32 streams;
	U16 group;
	S32 valid;

	if ( unit->Protocol != AUDIO_PROTOCOL_UAC4 )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length != sizeof( group ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ( unit->ReadCount ) || ( unit->ReadActive ) || ( unit->WriteCount ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	CopyMem( ioreq->io_Data, &group, sizeof( group ) );

	if ( group )
	{
		transfer = unit->Register->Res_Control->IORequests[0];
		transfer->io_Error = 0;

		if ( USB2_Attr_Get( unit->StartMsg->Function->FKT_ID, USB2Tag_Attr_ConfigSize, &size, sizeof( size ) ) != sizeof( size ) )
		{
			ioreq->io_Error = USB2Err_Device_Detached;

			return;
		}

		control = Audio_ControlInterface( unit, size, &streams );

		if ( ( ! control ) || ( ! SupportsGroups( unit, control, (const U8 *) unit->StartMsg->ConfigDescriptors + size, ioreq ) ) )
		{
			ioreq->io_Error = transfer->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : IOERR_NOCMD;

			return;
		}

		data = Audio_UAC4Descriptor( unit, control[2], group );

		valid = ( data ) && ( Word( data ) >= 22 ) && ( Word( data + 4 ) == AUDIO_UAC4_COMMIT_GROUP_DESCRIPTOR ) &&
			( Word( data ) == 12U + 10U * Word( data + 10 ) );

		FreeVec( data );

		if ( ! valid )
		{
			ioreq->io_Error = transfer->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : IOERR_BADADDRESS;

			return;
		}
	}

	if ( ! ( ioreq->io_Flags & AUDIO_IO_ABORT ) )
	{
		*selection = group;
		ioreq->io_Actual = sizeof( group );
	}
}

// --
