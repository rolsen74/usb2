
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <exec/io.h>
#include <math.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "Playback.h"

// --

#define SDR_LIVE_BYTES	( SDR_FM_BLOCK_PAIRS * 2 )
#define SDR_LIVE_READS	2U
#define SDR_LIVE_SPARE	SDR_LIVE_READS

// --

static S32
Listen( struct USB2_Register *reg, struct USB2_EPResource *bulk, struct SDRFMDecoder *decoder,
	struct SDRPlayback *play, U8 **iq, U8 *pcm, S32 *stalled, struct SDRFMMonitor *monitor,
	const struct SDRTuning *tuning, U8 endpoint )
{
	struct USB2_IORequest *request;

	U8 *samples;
	U64 received;
	U32 period;
	U32 slot;
	U32 frames;
	U32 signals;
	U32 waitMask;
	S32 error;
	S32 retried;

	waitMask = bulk->MsgPortBit | reg->Stack_MsgPortBit | ( 1UL << play->Port->mp_SigBit ) | SIGBREAKF_CTRL_C;
	received = 0;
	retried = FALSE;

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		return ( RETURN_OK );
	}

	if ( SDR_HoldFIFO( reg->Res_Control, FALSE ) )
	{
		monitor->Failure = "Could not start the SDR sample stream.";

		return ( RETURN_FAIL );
	}

queue_reads:
	for( slot = 0; slot < SDR_LIVE_READS; slot++ )
	{
		request = bulk->IORequests[slot];
		request->io_Command = CMD_READ;
		request->io_Data = iq[slot];
		request->io_Length = SDR_LIVE_BYTES;
		request->io_TimeOut = 2000000;
		request->io_AllowShortPackets = FALSE;

		SendIO( (PTR) request );
	}

	slot = 0;

	for( ;; )
	{
		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			return ( RETURN_OK );
		}

		if ( SDR_ReceiverDetached( reg ) )
		{
			monitor->Failure = "The SDR receiver was disconnected.";

			Printf( "The SDR receiver was disconnected.\n" );

			return ( RETURN_FAIL );
		}

		if ( ! SDR_ServicePlayback( play ) )
		{
			monitor->Failure = "USB audio playback failed.";

			return ( RETURN_FAIL );
		}

		request = bulk->IORequests[slot];

		if ( ! CheckIO( (PTR) request ) )
		{
			signals = Wait( waitMask );

			if ( signals & SIGBREAKF_CTRL_C )
			{
				return ( RETURN_OK );
			}

			continue;
		}

		error = WaitIO( (PTR) request );

		request->io_Data = NULL;

		if ( ( error ) || ( request->io_Actual != SDR_LIVE_BYTES ) )
		{
			*stalled = ( error == USB2Err_Host_Stall );

			if ( ( *stalled ) && ( ! retried ) && ( ! received ) && ( ! request->io_Actual ) &&
				( SDR_RestartIQ( reg->Res_Control, bulk, SDR_LIVE_READS ) ) )
			{
				retried = TRUE;
				*stalled = FALSE;
				goto queue_reads;
			}

			Printf( "SDR bulk read failed (USB error %ld, %lu of %lu bytes).\n",
				error, request->io_Actual, (U32) SDR_LIVE_BYTES );

			monitor->Failure = "Could not read samples from the SDR receiver.";

			return ( RETURN_FAIL );
		}

		// Requeue immediately using the spare buffer while decoding this block.
		samples = iq[slot];

		period = SDR_RepeatedIQ( samples, SDR_LIVE_BYTES );

		if ( period )
		{
			SDR_ReportRepeatedIQ( reg, endpoint, tuning, samples, period, received, request->io_Actual, request->io_Length );

			monitor->Failure = "Repeated I/Q from the receiver. FM playback stopped.";

			return ( RETURN_FAIL );
		}

		received += SDR_LIVE_BYTES;
		iq[slot] = iq[SDR_LIVE_SPARE];
		iq[SDR_LIVE_SPARE] = samples;
		request->io_Data = iq[slot];

		SendIO( (PTR) request );

		slot = ( slot + 1 ) % SDR_LIVE_READS;

		frames = SDR_ProcessFM( decoder, samples, SDR_FM_BLOCK_PAIRS, pcm );

		if ( ! SDR_QueuePlayback( play, pcm, frames ) )
		{
			monitor->Failure = "USB audio playback failed.";

			return ( RETURN_FAIL );
		}

		if ( ( monitor->Samples ) && ( ! monitor->Samples( monitor->Context, samples, SDR_LIVE_BYTES ) ) )
		{
			return ( RETURN_FAIL );
		}
	}
}

// --

S32
SDR_ListenFM( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U32 output, S32 volumeDB, struct SDRFMMonitor *monitor )
{
	struct SDRPlayback play;
	struct SDRFMDecoder *decoder;
	struct USB2_EPResource *bulk;
	struct SDRFMMonitor noMonitor;

	U8 *iq[SDR_LIVE_READS + 1];
	U8 *pcm;
	U32 slot;
	S32 result;
	S32 stalled;

	play = (struct SDRPlayback) { 0 };
	decoder = NULL;
	pcm = NULL;
	result = RETURN_FAIL;
	stalled = FALSE;
	noMonitor = (struct SDRFMMonitor) { 0 };
	volumeDB = MAX( SDR_FM_MIN_DB, MIN( SDR_FM_MAX_DB, volumeDB ) );

	play.Gain = lround( pow( 10.0, volumeDB / 20.0 ) * SDR_PLAYBACK_UNITY );

	if ( ! monitor )
	{
		monitor = &noMonitor;
	}

	monitor->Failure = NULL;

	for( slot = 0; slot <= SDR_LIVE_SPARE; slot++ )
	{
		iq[slot] = NULL;
	}

	if ( ! SDR_OpenPlayback( & play, output, tuning->SampleRate ) )
	{
		monitor->Failure = "Could not open a compatible USB audio output.";

		goto bailout;
	}

	if ( CheckSignal( SIGBREAKF_CTRL_C ) )
	{
		result = RETURN_OK;
		goto bailout;
	}

	decoder = SDR_CreateFMDecoder( tuning->SampleRate, play.Format.SampleRate );

	pcm = AllocVecTags( play.BlockFrames * 2, TAG_END );

	if ( ( ! decoder ) || ( ! pcm ) )
	{
		goto allocation_failed;
	}

	for( slot = 0; slot <= SDR_LIVE_SPARE; slot++ )
	{
		iq[slot] = AllocVecTags( SDR_LIVE_BYTES, TAG_END );

		if ( ! iq[slot] )
		{
			goto allocation_failed;
		}
	}

	bulk = SDR_OpenIQ( reg, endpoint, tuning, SDR_LIVE_READS );

	if ( ! bulk )
	{
		monitor->Failure = "Could not tune or open the SDR receiver for listening.";

		goto bailout;
	}

	Printf( "Listening at %lu Hz on USB audio unit %lu (%lu Hz PCM%lu, %lu channel(s), %ld dB). Ctrl+C stops.\n",
		tuning->Frequency, play.Unit, play.Format.SampleRate, play.Format.BitsPerSample, play.Format.Channels, volumeDB );

	result = Listen( reg, bulk, decoder, & play, iq, pcm, & stalled, monitor, tuning, endpoint );

	if ( ( ! SDR_ClosePlayback( & play ) ) && ( result == RETURN_OK ) )
	{
		monitor->Failure = "USB audio playback failed during shutdown.";
		result = RETURN_FAIL;
	}

	if ( ( ! SDR_CloseIQ( reg->Res_Control, bulk, tuning->TunerAddress, SDR_LIVE_READS, stalled ) ) && ( result == RETURN_OK ) )
	{
		monitor->Failure = "FM stopped because the receiver could not shut down cleanly.";
		result = RETURN_WARN;
	}

	if ( ( play.ShortBytes ) || ( play.SkippedBlocks ) || ( play.GapUS ) )
	{
		Printf( "FM playback lost %lu bytes to short writes, skipped %lu audio blocks, and reported %llu us of USB gaps.\n",
			play.ShortBytes, play.SkippedBlocks, (unsigned long long) play.GapUS );

		if ( result == RETURN_OK )
		{
			result = RETURN_WARN;
		}
	}

	goto free_buffers;

allocation_failed:
	monitor->Failure = "Could not allocate the live FM buffers.";

	Printf( "Could not allocate the live FM buffers.\n" );

bailout:
	SDR_ClosePlayback( & play );

free_buffers:
	for( slot = 0; slot <= SDR_LIVE_SPARE; slot++ )
	{
		FreeVec( iq[slot] );
	}

	FreeVec( pcm );

	FreeVec( decoder );

	return ( result );
}

// --
