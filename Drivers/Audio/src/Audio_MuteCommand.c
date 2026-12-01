
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"

// --

SEC_CODE void
Audio_MuteCommand( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioMute mute;

	U32 size;
	S32 read;
	U8 code;
	U8 value;

	ioreq->io_Actual = 0;
	read = ioreq->io_Command == AUDIO_CMD_GET_MUTE;
	size = read ? sizeof( mute ) : sizeof( value );

	if ( ( ! unit->MuteEntity ) || ( ( ! read ) && ( ! unit->MuteWritable ) ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( unit->ReadActive ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	value = read ? 0 : *(const U8 *) ioreq->io_Data;

	if ( value > 1 )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	code = ( ( read ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) ) ? 0x81 : 0x01;

	if ( ( Audio_EntityControl( unit, unit->MuteInterface, unit->MuteEntity,
		0x0100, code, read, &value, sizeof( value ) ) != sizeof( value ) ) || ( value > 1 ) )
	{
		ioreq->io_Error = AUDIO_ERR_MUTE_CONTROL;

		return;
	}

	if ( read )
	{
		mute.Muted = value;
		mute.Writable = unit->MuteWritable;

		CopyMem( &mute, ioreq->io_Data, sizeof( mute ) );
	}

	ioreq->io_Actual = size;
}

// --

SEC_CODE void
Audio_QueryChannelMute( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct USB2_IORequest *control;

	U32 channel;
	U8 feature;
	U8 value;

	channel = ioreq->io_Offset;
	ioreq->io_Actual = 0;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < sizeof( value ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( unit->Detached )
	{
		ioreq->io_Error = USB2Err_Device_Detached;

		return;
	}

	if ( ( ! channel ) || ( channel > unit->Format.Channels ) || ( channel > AUDIO_UAC2_PCM_CHANNELS ) )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	feature = unit->ChannelMuteEntity[channel - 1];

	if ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) || ( ! feature ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	if ( ( Audio_EntityControl( unit, unit->ChannelMuteInterface, feature,
		0x0100 | channel, 1, TRUE, &value, sizeof( value ) ) != sizeof( value ) ) || ( value > 1 ) )
	{
		control = unit->Register->Res_Control->IORequests[0];
		ioreq->io_Error = control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : AUDIO_ERR_MUTE_CONTROL;

		return;
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	*(U8 *) ioreq->io_Data = value;
	ioreq->io_Actual = sizeof( value );
}

// --
