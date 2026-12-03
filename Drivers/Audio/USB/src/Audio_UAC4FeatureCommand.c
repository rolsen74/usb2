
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
RangeContains( const struct AudioGainSubrange *range, S32 value )
{
	return ( ( value >= range->Minimum ) && ( value <= range->Maximum ) &&
		( ( ! range->Step ) || ( ! ( ( value - range->Minimum ) % range->Step ) ) ) );
}

// --

static S32
ReadRanges( struct AudioUnit *unit, const struct AudioUAC4Feature *feature, U8 caps,
	struct AudioGainRanges *result, const struct IOStdReq *ioreq, S32 value, struct AudioGainSubrange *match )
{
	struct AudioGainSubrange range;

	U8 local[2 + 6 * AUDIO_GAIN_MAX_RANGES + 1];
	U8 *data;
	U32 actual;
	U32 expected;
	U32 count;
	U32 stride;
	U32 index;
	U32 slot;
	S32 previous;
	S32 found;
	S32 valid;

	stride = ( caps & 4 ) ? 2 : 6;

	actual = Audio_UAC4FeatureControl( unit, feature, 3, TRUE, local, sizeof( local ), ioreq );

	if ( actual < 2 )
	{
		return ( FALSE );
	}

	count = local[0] | ( (U32) local[1] << 8 );
	expected = 2 + count * stride;

	if ( ( ! count ) || ( expected >= 65535 ) || ( ( result ) && ( count > AUDIO_GAIN_MAX_RANGES ) ) )
	{
		return ( FALSE );
	}

	data = local;
	found = FALSE;
	valid = FALSE;
	previous = AUDIO_GAIN_SILENCE;

	if ( expected >= sizeof( local ) )
	{
		if ( actual != sizeof( local ) )
		{
			return ( FALSE );
		}

		data = AllocVecTags( expected + 1, TAG_END );

		if ( ! data )
		{
			return ( FALSE );
		}

		actual = Audio_UAC4FeatureControl( unit, feature, 3, TRUE, data, expected + 1, ioreq );
	}

	if ( ( actual != expected ) || ( data[0] != local[0] ) || ( data[1] != local[1] ) )
	{
		goto done;
	}

	for( index = 0; index < count; index++ )
	{
		range.Minimum = Audio_GainValue( data + 2 + stride * index );

		range.Maximum = range.Minimum;
		range.Step = 0;

		if ( stride == 6 )
		{
			range.Maximum = Audio_GainValue( data + 4 + stride * index );

			range.Step = data[6 + stride * index] | ( (U32) data[7 + stride * index] << 8 );

			if ( ( range.Maximum < range.Minimum ) || ( ( index ) && ( previous >= range.Minimum ) ) ||
				( ( range.Minimum == range.Maximum ) ? ( range.Step != 0 ) :
				  ( ( ! range.Step ) || ( range.Minimum == AUDIO_GAIN_SILENCE ) ) ) )
			{
				goto done;
			}

			previous = range.Maximum;
		}

		if ( ( match ) && ( RangeContains( &range, value ) ) )
		{
			*match = range;
			found = TRUE;
		}

		if ( result )
		{
			// Value lists can be returned in device order. The API reports ascending ranges.
			slot = index;

			while( ( stride == 2 ) && ( slot ) && ( result->Ranges[slot - 1].Minimum > range.Minimum ) )
			{
				result->Ranges[slot] = result->Ranges[slot - 1];
				slot--;
			}

			result->Ranges[slot] = range;
		}
	}

	if ( result )
	{
		for( index = 1; index < count; index++ )
		{
			if ( result->Ranges[index - 1].Maximum >= result->Ranges[index].Minimum )
			{
				goto done;
			}
		}

		result->Count = count;
	}

	// A zero step with reversed bounds identifies a well-formed range that excludes value.
	if ( ( match ) && ( ! found ) )
	{
		match->Minimum = 1;
		match->Maximum = 0;
		match->Step = 0;
	}

	valid = TRUE;

done:
	if ( data != local )
	{
		FreeVec( data );
	}

	return ( valid );
}

// --

SEC_CODE void
Audio_UAC4FeatureCommand( struct AudioUnit *unit, struct IOStdReq *ioreq, struct AudioGainRanges *result )
{
	struct AudioUAC4Feature feature;
	struct AudioUAC4Address address;
	struct AudioGain primary;
	struct AudioMute mute;
	struct USB2_IORequest *control;
	struct AudioGainSubrange range;

	U32 channel;
	U32 index;
	U32 size;
	U32 width;
	S32 requested;
	S32 current;
	S32 gain;
	S32 automatic;
	S32 write;
	S32 ranges;
	S32 primary_gain;
	S32 primary_mute;
	S32 channel_control;
	U8 caps;
	U8 data[3];

	if ( unit->Detached )
	{
		ioreq->io_Error = USB2Err_Device_Detached;

		return;
	}

	primary_gain = ( ioreq->io_Command == AUDIO_CMD_GET_GAIN );
	primary_mute = ( ioreq->io_Command == AUDIO_CMD_GET_MUTE );
	automatic = ( ioreq->io_Command == AUDIO_CMD_GET_AUTOMATIC_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN );
	ranges = ( ioreq->io_Command == AUDIO_CMD_GET_GAIN_RANGES ) ||
		( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN_RANGES );
	gain = ( primary_gain ) || ( ranges ) || ( ioreq->io_Command == AUDIO_CMD_SET_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN );
	write = ( ioreq->io_Command == AUDIO_CMD_SET_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_MUTE ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_MUTE ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_AUTOMATIC_GAIN );
	channel_control = ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN ) ||
		( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_GAIN ) || ( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_GAIN_RANGES ) ||
		( ioreq->io_Command == AUDIO_CMD_GET_CHANNEL_MUTE ) || ( ioreq->io_Command == AUDIO_CMD_SET_CHANNEL_MUTE );
	channel = ( channel_control || automatic ) ? ioreq->io_Offset : 0;
	size = ranges ? offsetof( struct AudioGainRanges, Ranges ) : primary_gain ? sizeof( primary ) :
		primary_mute ? sizeof( mute ) : gain ? sizeof( requested ) : 1;
	width = gain ? 2 : 1;

	if ( ( ! ioreq->io_Data ) || ( ioreq->io_Length < size ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ( ( channel_control ) && ( ! channel ) ) || ( channel > unit->Layout.Channels ) || ( channel > 65535 ) )
	{
		ioreq->io_Error = IOERR_BADADDRESS;

		return;
	}

	if ( ( automatic ) && ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadActive ) || ( unit->ReadCount ) || ( unit->WriteCount ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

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

		if ( gain ? ( ( requested < AUDIO_GAIN_SILENCE ) || ( requested > 32767 ) ) : ( requested > 1 ) )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}
	}

	feature.Channel = channel;
	feature.Selector = gain ? AUDIO_UAC4_GAIN : automatic ? AUDIO_UAC4_AUTOMATIC_GAIN : AUDIO_UAC4_MUTE;

	control = unit->Register->Res_Control->IORequests[0];
	control->io_Error = 0;

	if ( ! Audio_UAC4FindFeature( unit, &feature, ioreq ) )
	{
		ioreq->io_Error = ( ioreq->io_Flags & AUDIO_IO_ABORT ) ? IOERR_ABORTED :
			control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached : IOERR_NOCMD;

		return;
	}

	if ( Audio_UAC4FeatureControl( unit, &feature, 4, TRUE, data, 2, ioreq ) != 1 )
	{
		goto transfer_failed;
	}

	caps = data[0];
	feature.Writable = ( feature.Writable ) && ( caps & ( AUDIO_UAC4_CAP_CUR | AUDIO_UAC4_CAP_NEXT ) );

	if ( ( write ) && ( ! feature.Writable ) )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	if ( ( gain ) && ( write ) )
	{
		if ( ! ReadRanges( unit, &feature, caps, NULL, ioreq, requested, &range ) )
		{
			goto transfer_failed;
		}

		if ( range.Maximum < range.Minimum )
		{
			ioreq->io_Error = IOERR_BADADDRESS;

			return;
		}
	}

	if ( ranges )
	{
		if ( ! ReadRanges( unit, &feature, caps, result, ioreq, 0, NULL ) )
		{
			goto transfer_failed;
		}

		size += result->Count * sizeof( result->Ranges[0] );

		if ( ioreq->io_Length < size )
		{
			ioreq->io_Actual = size;
			ioreq->io_Error = IOERR_BADLENGTH;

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

		address.Interface = feature.Interface;
		address.Entity = feature.Entity;
		address.Selector = feature.Selector;
		address.Channel = feature.Channel;
		address.Pin = 1;

		if ( ! Audio_UAC4SetControl( unit, &address, caps, data, width, ioreq ) )
		{
			goto transfer_failed;
		}

		if ( ioreq->io_Flags & AUDIO_IO_ABORT )
		{
			ioreq->io_Error = IOERR_ABORTED;

			return;
		}
	}

	if ( ( Audio_UAC4FeatureControl( unit, &feature, 1, TRUE, data, width + 1, ioreq ) != width ) ||
		( ( ! gain ) && ( data[0] > 1 ) ) )
	{
		goto transfer_failed;
	}

	current = gain ? Audio_GainValue( data ) : data[0];

	if ( write )
	{
		if ( current != requested )
		{
			goto transfer_failed;
		}
	}
	else if ( primary_gain )
	{
		if ( ( ! ReadRanges( unit, &feature, caps, NULL, ioreq, current, &range ) ) ||
			( range.Maximum < range.Minimum ) )
		{
			goto transfer_failed;
		}

		primary.Minimum = range.Minimum;
		primary.Maximum = range.Maximum;
		primary.Step = range.Step;
		primary.Current = current;

		CopyMem( &primary, result, sizeof( primary ) );
	}
	else if ( ranges )
	{
		for( index = 0; index < result->Count; index++ )
		{
			if ( RangeContains( &result->Ranges[index], current ) )
			{
				break;
			}
		}

		if ( index == result->Count )
		{
			goto transfer_failed;
		}

		result->Current = current;
	}
	else if ( primary_mute )
	{
		mute.Muted = current;
		mute.Writable = feature.Writable;

		CopyMem( &mute, result, sizeof( mute ) );
	}
	else if ( gain )
	{
		result->Current = current;
	}
	else
	{
		*(U8 *) result = current;
	}

	ioreq->io_Actual = size;

	return;

transfer_failed:
	ioreq->io_Error = ( ioreq->io_Flags & AUDIO_IO_ABORT ) ? IOERR_ABORTED :
		control->io_Error == USB2Err_Device_Detached ? USB2Err_Device_Detached :
		gain ? AUDIO_ERR_GAIN_QUERY : automatic ? AUDIO_ERR_AUTOMATIC_GAIN : AUDIO_ERR_MUTE_CONTROL;
}

// --

SEC_CODE void
Audio_UAC4FeatureBatch( struct AudioUnit *unit, struct IOStdReq *ioreq )
{
	struct AudioUAC4Change changes[AUDIO_UAC4_BATCH_MAX];
	struct AudioUAC4FeatureChange request;
	struct AudioUAC4Feature feature;
	struct AudioGainSubrange range;
	struct USB2_IORequest *control;

	U32 count;
	U32 index;
	U32 previous;
	U8 caps[2];
	S8 error;

	if ( unit->Protocol != AUDIO_PROTOCOL_UAC4 )
	{
		ioreq->io_Error = IOERR_NOCMD;

		return;
	}

	count = ioreq->io_Length / sizeof( request );

	if ( ( ! ioreq->io_Data ) || ( ! count ) || ( count > AUDIO_UAC4_BATCH_MAX ) ||
		( ioreq->io_Length != count * sizeof( request ) ) )
	{
		ioreq->io_Error = IOERR_BADLENGTH;

		return;
	}

	if ( ( ! unit->Stream ) || ( unit->ReadCount ) || ( unit->ReadActive ) ||
		( unit->WriteCount ) || ( unit->RawActive ) || ( unit->ImplicitRunning ) )
	{
		ioreq->io_Error = IOERR_UNITBUSY;

		return;
	}

	control = unit->Register->Res_Control->IORequests[0];

	ObtainSemaphore( &unit->Base->ControlSemaphore );

	control->io_Error = 0;
	error = IOERR_BADADDRESS;

	for( index = 0; index < count; index++ )
	{
		CopyMem( (const U8 *) ioreq->io_Data + index * sizeof( request ), &request, sizeof( request ) );

		error = IOERR_BADADDRESS;

		if ( request.Channel > unit->Layout.Channels )
		{
			goto done;
		}

		feature.Channel = request.Channel;

		switch( request.Control )
		{
			case AUDIO_UAC4_BATCH_GAIN:
			{
				if ( ( request.Value < AUDIO_GAIN_SILENCE ) || ( request.Value > 32767 ) )
				{
					goto done;
				}

				feature.Selector = AUDIO_UAC4_GAIN;
				changes[index].Width = 2;
				break;
			}

			case AUDIO_UAC4_BATCH_AGC:
			case AUDIO_UAC4_BATCH_MUTE:
			{
				if ( ( request.Value < 0 ) || ( request.Value > 1 ) ||
					( ( request.Control == AUDIO_UAC4_BATCH_AGC ) && ( ! ( unit->EndPoint & EPADR_Dir_Mask ) ) ) )
				{
					goto done;
				}

				feature.Selector = request.Control == AUDIO_UAC4_BATCH_AGC ? AUDIO_UAC4_AUTOMATIC_GAIN : AUDIO_UAC4_MUTE;
				changes[index].Width = 1;
				break;
			}

			default:
			{
				goto done;
			}
		}

		error = IOERR_NOCMD;

		if ( ( ! Audio_UAC4FindFeature( unit, &feature, ioreq ) ) || ( ! feature.Writable ) ||
			( Audio_UAC4FeatureControl( unit, &feature, 4, TRUE, caps, sizeof( caps ), ioreq ) != 1 ) ||
			( ! ( caps[0] & AUDIO_UAC4_CAP_NEXT ) ) )
		{
			goto done;
		}

		if ( feature.Selector == AUDIO_UAC4_GAIN )
		{
			error = AUDIO_ERR_GAIN_QUERY;

			if ( ! ReadRanges( unit, &feature, caps[0], NULL, ioreq, request.Value, &range ) )
			{
				goto done;
			}

			if ( range.Maximum < range.Minimum )
			{
				error = IOERR_BADADDRESS;

				goto done;
			}
		}

		for( previous = 0; previous < index; previous++ )
		{
			if ( ( changes[previous].Address.Entity == feature.Entity ) &&
				( changes[previous].Address.Selector == feature.Selector ) &&
				( changes[previous].Address.Channel == feature.Channel ) )
			{
				error = IOERR_BADADDRESS;

				goto done;
			}
		}

		changes[index].Address.Interface = feature.Interface;
		changes[index].Address.Entity = feature.Entity;
		changes[index].Address.Channel = feature.Channel;
		changes[index].Address.Selector = feature.Selector;
		changes[index].Address.Pin = 1;
		changes[index].Value[0] = request.Value;
		changes[index].Value[1] = (U16) request.Value >> 8;
	}

	error = AUDIO_ERR_UAC4_COMMIT;

	if ( Audio_UAC4SetChanges( unit, changes, count, ioreq ) )
	{
		error = 0;
		ioreq->io_Actual = ioreq->io_Length;
	}

done:
	if ( ioreq->io_Flags & AUDIO_IO_ABORT )
	{
		error = IOERR_ABORTED;
		ioreq->io_Actual = 0;
	}
	else if ( control->io_Error == USB2Err_Device_Detached )
	{
		error = USB2Err_Device_Detached;
	}

	ioreq->io_Error = error;

	ReleaseSemaphore( &unit->Base->ControlSemaphore );
}

// --
