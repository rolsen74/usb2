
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
Audio_Feedback_Start( struct AudioUnit *unit )
{
	struct USB2_IORequest *ioreq;

	U8 *data;
	U64 rate;
	U32 index;
	S32 capture;

	capture = !! ( unit->EndPoint & EPADR_Dir_Mask );

	if ( ( ! unit->Feedback ) || ( unit->FeedbackPending ) || ( unit->Detached ) ||
		( ( ! unit->RawActive ) && ( capture ? ( ! unit->ReadCount ) : ( ! unit->WriteCount ) ) ) )
	{
		return;
	}

	ioreq = unit->Feedback->IORequests[0];
	unit->FeedbackPacketLength = capture ? unit->FeedbackBytes : USB2_ISO_PACKET_ERROR;
	ioreq->io_Command = capture ? CMD_WRITE : CMD_READ;
	ioreq->io_Data = unit->Feedback->Buffers[0];
	ioreq->io_Length = unit->FeedbackBytes;
	ioreq->io_IsoPacketLengths = & unit->FeedbackPacketLength;
	ioreq->io_IsoPacketCount = 1;
	ioreq->io_TimeOut = AUDIO_READ_TIMEOUT;
	unit->FeedbackPending = TRUE;

	if ( capture )
	{
		// Full speed uses a frame. High speed and SuperSpeed use a 125 us bus interval.
		if ( unit->FeedbackBytes == 8 )
		{
			rate = ( ( (U64) unit->Format.SampleRate << 32 ) + 4000 ) / 8000;
		}
		else if ( unit->FeedbackBytes == 4 )
		{
			rate = ( ( (U64) unit->Format.SampleRate << 16 ) + 4000 ) / 8000;
		}
		else
		{
			rate = ( ( (U64) unit->Format.SampleRate << 14 ) + 500 ) / 1000;
		}

		data = ioreq->io_Data;

		for( index = 0; index < unit->FeedbackBytes; index++ )
		{
			data[index] = rate >> ( index * 8 );
		}
	}

	SendIO( (PTR) ioreq );
}

// --

SEC_CODE void
Audio_Feedback_Done( struct AudioUnit *unit )
{
	struct USB2_IORequest *ioreq;

	const U8 *data;
	U64 rate;
	U32 index;
	U32 nominal;
	U32 tolerance;

	ioreq = (PTR) GetMsg( unit->Feedback->MsgPort );

	if ( ! ioreq )
	{
		return;
	}

	unit->FeedbackPending = FALSE;

	if ( ( ioreq->io_Command == CMD_READ ) && ( ! ioreq->io_Error ) && ( ioreq->io_Actual == unit->FeedbackBytes ) &&
		( unit->FeedbackPacketLength == unit->FeedbackBytes ) )
	{
		data = ioreq->io_Data;
		rate = 0;

		for( index = 0; index < unit->FeedbackBytes; index++ )
		{
			rate |= (U64) data[index] << ( index * 8 );
		}

		// Normalize 32.32, 16.16 and 10.14 to Q16 samples per millisecond.
		if ( unit->FeedbackBytes == 8 )
		{
			rate = ( rate >> 13 ) + ( ( rate >> 12 ) & 1 );
		}
		else
		{
			rate <<= ( unit->FeedbackBytes == 4 ) ? 3 : 2;
		}

		nominal = ( (U64) unit->Format.SampleRate << 16 ) / 1000U;
		tolerance = nominal / 100U;

		if ( ( rate >= nominal - tolerance ) && ( rate <= nominal + tolerance ) )
		{
			if ( ! unit->FeedbackRate )
			{
				unit->FeedbackPhase = ( (U64) unit->WritePhase << 19 ) / 1000000U;
			}

			unit->FeedbackRate = rate;
			unit->FeedbackAge = 0;
		}
	}

	Audio_Feedback_Start( unit );
}

// --

SEC_CODE void
Audio_Feedback_Stop( struct AudioUnit *unit )
{
	struct USB2_IORequest *ioreq;

	if ( unit->FeedbackPending )
	{
		ioreq = unit->Feedback->IORequests[0];

		if ( ! CheckIO( (PTR) ioreq ) )
		{
			AbortIO( (PTR) ioreq );
		}

		WaitIO( (PTR) ioreq );

		unit->FeedbackPending = FALSE;
	}

	unit->FeedbackRate = 0;
	unit->FeedbackPhase = 0;
	unit->FeedbackAge = 0;
}

// --

SEC_CODE U32
Audio_FeedbackFrames( struct AudioUnit *unit, U32 nominal )
{
	U64 phase;

	if ( ! unit->FeedbackRate )
	{
		return ( nominal );
	}

	phase = (U64) unit->FeedbackRate * ( unit->IntervalUS / 125U ) + unit->FeedbackPhase;
	unit->FeedbackPhase = phase & 0x7ffffU;

	return ( MAX( 1U, MIN( phase >> 19, Audio_FramesPerInterval( unit ) ) ) );
}

// --

SEC_CODE U32
Audio_Feedback_Packet( struct AudioUnit *unit, const U8 *source, U8 *dest, U32 frames, U32 nominal )
{
	U32 frame;
	U32 framesize;
	U32 wire;
	U32 sampleBytes;
	U32 shift;

	sampleBytes = AudioPCM_SampleBytes( unit->Format.Encoding );
	framesize = sampleBytes * unit->Format.Channels;
	shift = 32 - unit->Format.BitsPerSample;
	wire = Audio_FeedbackFrames( unit, nominal );

	if ( frames < nominal )
	{
		wire = MAX( 1U, ( wire * frames + nominal / 2 ) / nominal );
	}

	if ( wire == frames )
	{
		CopyMem( (PTR) source, dest, frames * framesize );

		return ( wire * framesize );
	}

	// Keep source request lengths on the nominal timeline and adapt the PCM to the DAC clock.
	for( frame = 0; frame < wire; frame++ )
	{
		U32 position;
		U32 index;
		U32 next;
		U32 fraction;
		U32 divisor;
		U32 channel;

		position = frame * ( frames - 1 );
		divisor = MAX( 1U, wire - 1 );
		index = position / divisor;
		fraction = position % divisor;
		next = MIN( index + 1, frames - 1 );

		for( channel = 0; channel < framesize; channel += sampleBytes )
		{
			const U8 *first;
			const U8 *second;
			S32 a;
			S32 b;
			S32 sample;

			first = source + index * framesize + channel;
			second = source + next * framesize + channel;
			a = AudioPCM_Decode( first, unit->Format.Encoding, sampleBytes ) >> shift;
			b = AudioPCM_Decode( second, unit->Format.Encoding, sampleBytes ) >> shift;
			sample = a + ( (S64) b - a ) * fraction / divisor;

			AudioPCM_Encode( dest + frame * framesize + channel, unit->Format.Encoding, sampleBytes,
				(S32) ( (U32) sample << shift ) );
		}
	}

	return ( wire * framesize );
}

// --
