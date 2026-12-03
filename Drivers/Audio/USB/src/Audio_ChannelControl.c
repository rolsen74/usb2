
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/All.h"
#include <stddef.h>

// --

static S32
GainAllowed( const struct AudioGainRanges *gain, S32 value )
{
	const struct AudioGainSubrange *range;

	U32 idx;

	for ( idx = 0; idx < gain->Count; idx++ )
	{
		range = &gain->Ranges[idx];

		if ( ( value >= range->Minimum ) && ( value <= range->Maximum ) &&
			( ( ! range->Step ) || ( ! ( ( value - range->Minimum ) % range->Step ) ) ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

SEC_CODE void
Audio_ChannelControl( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioGainRanges *result )
{
	struct USB2_IORequest *control;

	S32 gain;
	S32 automatic;
	S32 input_gain;
	S32 capture_control;
	S32 ranges;
	S32 write;
	S32 requested;
	S32 minimum;
	S32 actual;
	U32 channel;
	U32 size;
	U32 width;
	U16 selector;
	U8 feature;
	U32 writable;
	U8 interface;
	U8 data[2];

	channel = ioreq->io_Offset;
	ranges = ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN_RANGES ) ||
		( ioreq->io_Command == AUDIO_CMD_GET_INPUT_GAIN_RANGES );
	automatic = ( ioreq->io_Command == AUDIO_CMD_GET_AUTOMATIC_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN );
	input_gain = ( ioreq->io_Command == AUDIO_CMD_GET_INPUT_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_INPUT_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_GET_INPUT_GAIN_RANGES );
	capture_control = ( automatic ) || ( input_gain );
	write = ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_MUTE ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_INPUT_GAIN );
	gain = ( input_gain ) || ( ranges ) || ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN );
	size = ranges ? offsetof( struct AudioGainRanges, Ranges ) : gain ? sizeof( requested ) : 1;
	width = gain ? sizeof( data ) : 1;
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

	if ( ( ( ! capture_control ) && ( ! channel ) ) || ( channel > unit->Format.Channels ) || ( channel > AUDIO_UAC2_PCM_CHANNELS ) )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	if ( automatic )
	{
		feature = unit->AutomaticGainEntity[channel];
		writable = unit->AutomaticGainWritable & ( 1U << channel );
	}
	else if ( input_gain )
	{
		feature = unit->InputGainEntity[channel];
		writable = unit->InputGainWritable & ( 1U << channel );
	}
	else
	{
		feature = gain ? unit->ChannelGainEntity[channel - 1] : unit->ChannelMuteEntity[channel - 1];
		writable = ( gain ? unit->ChannelGainWritable : unit->ChannelMuteWritable ) & ( 1U << ( channel - 1 ) );
	}

	if ( ( ( unit->Protocol != AUDIO_PROTOCOL_UAC2 ) && ( unit->Protocol != AUDIO_PROTOCOL_UAC3 ) ) || ( ! feature ) ||
		( ( capture_control ) && ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) ) || ( ( write ) && ( ! writable ) ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	interface = unit->ChannelControlInterface;
	selector = ( ( automatic ? AUDIO_FU_AUTOMATIC_GAIN : input_gain ? AUDIO_FU_INPUT_GAIN : gain ? 2 : 1 ) << 8 ) | channel;
	requested = 0;

	if ( write )
	{
		if ( gain )
		{
			CopyMem( ioreq->io_Data, &requested, sizeof( requested ) );
		}
		else
		{
			requested = *(const U8 *) ioreq->io_Data;
		}

		minimum = input_gain ? -32767 : AUDIO_GAIN_SILENCE;

		if ( ( gain ) ? ( ( requested < minimum ) || ( requested > 32767 ) ) : ( requested > 1 ) )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}
	}

	if ( ( ranges ) || ( ( gain ) && ( write ) && ( requested != AUDIO_GAIN_SILENCE ) ) )
	{
		ioreq->io_Error = Audio_ReadGainRanges( unit, interface, feature, selector, result );

		if ( ioreq->io_Error )
		{
			return;
		}

		if ( ranges )
		{
			size += result->Count * sizeof( result->Ranges[0] );

			if ( ioreq->io_Length < size )
			{
				ioreq->io_Actual = size;
				ioreq->io_Error = IOERR_BADLENGTH;

				return;
			}
		}
		else if ( ! GainAllowed( result, requested ) )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}
	}

	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		ioreq->io_Error = IOERR_ABORTED;

		return;
	}

	if ( write )
	{
		data[0] = (U16) requested;
		data[1] = (U16) requested >> 8;

		if ( Audio_EntityControl( unit, interface, feature, selector, 1, FALSE, data, width ) != width )
		{
			goto transfer_failed;
		}

		if ( ioreq->io_Flags & AUDIO_IO_ABORT )
		{
			ioreq->io_Error = IOERR_ABORTED;

			return;
		}
	}

	if ( ( Audio_EntityControl( unit, interface, feature, selector, 1, TRUE, data, width ) != width ) ||
		( ( ! gain ) && ( data[0] > 1 ) ) )
	{
		goto transfer_failed;
	}

	actual = gain ? Audio_GainValue( data ) : data[0];

	if ( ( input_gain ) && ( actual == AUDIO_GAIN_SILENCE ) )
	{
		goto transfer_failed;
	}

	if ( write )
	{
		if ( actual != requested )
		{
			goto transfer_failed;
		}
	}
	else if ( gain )
	{
		result->Current = actual;
	}
	else
	{
		*(U8 *) result = actual;
	}

	ioreq->io_Actual = size;

	return;

transfer_failed:
	control = unit->Register->Res_Control->IORequests[0];
	ioreq->io_Error = control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached :
		automatic ? AUDIO_ERR_AUTOMATIC_GAIN : gain ? AUDIO_ERR_GAIN_QUERY : AUDIO_ERR_MUTE_CONTROL;
}

// --
