
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <proto/dos.h>
#include <proto/exec.h>
#include "SDR.h"

// --

#define SDR_CAPTURE_BLOCK_BYTES 65536U
#define SDR_CAPTURE_READS 2U
#define SDR_CAPTURE_TIMEOUT_US 4000000U

// --

static U32
QueueRead( struct USB2_IORequest *request, U8 *samples, U64 bytes, U32 block, U32 packet )
{
	U32 length;

	length = bytes ? MIN( bytes, block ) : block;

	// Bulk IN can return a full packet even when the recording needs less.
	request->io_Command = CMD_READ;
	request->io_Data = samples;
	request->io_Length = ( ( length + packet - 1 ) / packet ) * packet;
	request->io_TimeOut = SDR_CAPTURE_TIMEOUT_US;
	request->io_AllowShortPackets = ( request->io_Length != length );

	SendIO( (PTR) request );

	return ( length );
}

// --

static S32
ReadIQ( struct USB2_Register *reg, struct USB2_EPResource *bulk, U8 **buffers, const struct SDRTuning *tuning,
	U8 endpoint, U64 bytes, SDR_IQSink sink, PTR context, S32 *stalled, struct SDRIQStatus *status )
{
	struct USB2_IORequest *request;

	U8 *samples;
	U32 slot;
	U32 packet;
	U32 block;
	U64 queued;
	U64 received;
	U32 signals;
	U32 wanted;
	S32 error;
	S32 retried;

	received = 0;
	retried = FALSE;
	packet = bulk->EndPointMax;

	if ( ( ! packet ) || ( packet & 1 ) || ( packet > SDR_CAPTURE_BLOCK_BYTES ) )
	{
		status->Failure = "Invalid SDR bulk input packet size.";

		Printf( "Invalid SDR bulk input packet size.\n" );

		return ( FALSE );
	}

	block = SDR_CAPTURE_BLOCK_BYTES - SDR_CAPTURE_BLOCK_BYTES % packet;

	// The RTL2832U FIFO must be running before the host polls Bulk IN.
	if ( SDR_HoldFIFO( reg->Res_Control, FALSE ) )
	{
		status->Failure = "Could not start the SDR sample stream.";

		return ( FALSE );
	}

queue_reads:
	queued = 0;

	for( slot = 0; ( slot < SDR_CAPTURE_READS ) && ( ( ! bytes ) || ( queued < bytes ) ); slot++ )
	{
		queued += QueueRead( bulk->IORequests[slot], buffers[slot], bytes ? bytes - queued : 0, block, packet );
	}

	slot = 0;

	while( ( ! bytes ) || ( received < bytes ) )
	{
		if ( SDR_ReceiverDetached( reg ) )
		{
			status->Failure = "The SDR receiver was disconnected.";

			Printf( "The SDR receiver was disconnected.\n" );

			return ( FALSE );
		}

		if ( CheckSignal( SIGBREAKF_CTRL_C ) )
		{
			break;
		}

		request = bulk->IORequests[slot];

		if ( ! CheckIO( (PTR) request ) )
		{
			signals = Wait( bulk->MsgPortBit | reg->Stack_MsgPortBit | SIGBREAKF_CTRL_C );

			if ( signals & SIGBREAKF_CTRL_C )
			{
				break;
			}

			continue;
		}

		error = WaitIO( (PTR) request );

		request->io_Data = NULL;
		wanted = bytes ? MIN( bytes - received, request->io_Length ) : request->io_Length;

		if ( ( error ) || ( request->io_Actual < wanted ) || ( request->io_Actual > request->io_Length ) )
		{
			*stalled = ( error == USB2Err_Host_Stall );

			if ( ( *stalled ) && ( ! retried ) && ( ! received ) && ( ! request->io_Actual ) &&
				( SDR_RestartIQ( reg->Res_Control, bulk, SDR_CAPTURE_READS ) ) )
			{
				retried = TRUE;
				*stalled = FALSE;
				goto queue_reads;
			}

			Printf( "SDR bulk read failed (USB error %ld, %lu of %lu required bytes in the block).\n",
				error, request->io_Actual, wanted );

			status->Failure = "SDR bulk read failed.";
			status->USBError = error;
			status->Actual = request->io_Actual;
			status->Wanted = wanted;

			return ( FALSE );
		}

		samples = buffers[slot];

		if ( ! status->RepeatedBytes )
		{
			status->RepeatedBytes = SDR_RepeatedIQ( samples, wanted );

			if ( status->RepeatedBytes )
			{
				SDR_ReportRepeatedIQ( reg, endpoint, tuning, samples, status->RepeatedBytes, received,
					request->io_Actual, request->io_Length );
			}
		}

		received += wanted;

		if ( ( ! bytes ) || ( queued < bytes ) )
		{
			buffers[slot] = buffers[SDR_CAPTURE_READS];
			buffers[SDR_CAPTURE_READS] = samples;

			queued += QueueRead( request, buffers[slot], bytes ? bytes - queued : 0, block, packet );
		}

		if ( ! sink( context, samples, wanted ) )
		{
			return ( FALSE );
		}

		slot = ( slot + 1 ) % SDR_CAPTURE_READS;
	}

	if ( ( bytes ) && ( received != bytes ) )
	{
		Printf( "SDR capture interrupted.\n" );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

S32
SDR_ValidTuning( const struct SDRTuning *tuning )
{
	return ( ( tuning ) && ( tuning->Frequency >= SDR_MIN_HZ ) && ( tuning->Frequency <= SDR_MAX_HZ ) &&
		( tuning->SampleRate >= SDR_MIN_SAMPLE_RATE ) && ( tuning->SampleRate <= SDR_MAX_SAMPLE_RATE ) &&
		( ! ( tuning->SampleRate % SDR_FM_DECIMATION ) ) &&
		( ( ! tuning->Bandwidth ) || ( tuning->Bandwidth == 6000000 ) ||
		  ( tuning->Bandwidth == 7000000 ) || ( tuning->Bandwidth == 8000000 ) ) &&
		( tuning->Gain >= -1 ) && ( tuning->Gain <= 496 ) && ( tuning->PPM >= -200 ) && ( tuning->PPM <= 200 ) );
}

// --

S32
SDR_StreamIQStatus( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U64 bytes, SDR_IQSink sink, PTR context, struct SDRIQStatus *status )
{
	struct USB2_EPResource *bulk;

	U8 *buffers[SDR_CAPTURE_READS + 1];
	U8 *memory;
	U32 slot;
	U32 speed;
	S32 captured;
	S32 stopped;
	S32 stalled;

	*status = (struct SDRIQStatus) { 0 };

	if ( ( ! reg ) || ( ! sink ) || ( bytes & 1 ) || ( ! SDR_ValidTuning( tuning ) ) )
	{
		return ( RETURN_FAIL );
	}

	if ( ( USB2_Attr_Get( reg->FKT_ID, USB2Tag_Attr_Speed, &speed, sizeof( speed ) ) != sizeof( speed ) ) ||
		( speed != USBSPEED_High ) )
	{
		Printf( "I/Q capture requires a high-speed USB connection.\n" );

		return ( RETURN_FAIL );
	}

	memory = AllocVecTags( sizeof( buffers ) / sizeof( buffers[0] ) * SDR_CAPTURE_BLOCK_BYTES, TAG_END );

	if ( ! memory )
	{
		return ( RETURN_FAIL );
	}

	for( slot = 0; slot <= SDR_CAPTURE_READS; slot++ )
	{
		buffers[slot] = memory + slot * SDR_CAPTURE_BLOCK_BYTES;
	}

	bulk = SDR_OpenIQ( reg, endpoint, tuning, SDR_CAPTURE_READS );

	if ( ! bulk )
	{
		FreeVec( memory );

		return ( RETURN_FAIL );
	}

	stalled = FALSE;

	captured = ReadIQ( reg, bulk, buffers, tuning, endpoint, bytes, sink, context, &stalled, status );

	stopped = SDR_CloseIQ( reg->Res_Control, bulk, tuning->TunerAddress, SDR_CAPTURE_READS, stalled );

	FreeVec( memory );

	return ( captured ? ( ( stopped ) && ( ! status->RepeatedBytes ) ? RETURN_OK : RETURN_WARN ) : RETURN_FAIL );
}

// --

S32
SDR_StreamIQ( struct USB2_Register *reg, U8 endpoint, const struct SDRTuning *tuning,
	U64 bytes, SDR_IQSink sink, PTR context )
{
	struct SDRIQStatus status;

	return ( SDR_StreamIQStatus( reg, endpoint, tuning, bytes, sink, context, &status ) );
}

// --
