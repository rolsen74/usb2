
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
Audio_QueryChannelControl( struct AudioUnit *unit, struct IOStdReq *ioreq, U8 *result )
{
	struct USB2_IORequest *control;

	S32 value;
	S32 gain;
	U32 channel;
	U32 size;
	U32 width;
	U16 selector;
	U8 feature;
	U8 data[2];

	channel = ioreq->io_Offset;
	gain = ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN;
	size = gain ? sizeof( value ) : sizeof( data[0] );
	width = gain ? sizeof( data ) : sizeof( data[0] );
	ioreq->io_Actual = 0;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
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

	feature = gain ? unit->ChannelGainEntity[channel - 1] : unit->ChannelMuteEntity[channel - 1];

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

	selector = gain ? 0x0200 : 0x0100;

	if ( ( Audio_EntityControl( unit, unit->ChannelControlInterface, feature,
		selector | channel, 1, TRUE, data, width ) != width ) || ( ( ! gain ) && ( data[0] > 1 ) ) )
	{
		control = unit->Register->Res_Control->IORequests[0];
		ioreq->io_Error = control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached :
			gain ? AUDIO_ERR_GAIN_QUERY : AUDIO_ERR_MUTE_CONTROL;

		return;
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	if ( gain )
	{
		value = Audio_GainValue( data );

		CopyMem( &value, result, sizeof( value ) );
	}
	else
	{
		result[0] = data[0];
	}

	ioreq->io_Actual = size;
}

// --
