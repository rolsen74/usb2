
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"

// --

SEC_CODE void
MediaBluetooth_Stop ( struct MediaBluetooth * stream )
{
	stream->Stopping	   = TRUE;
	stream->AbortingWrites = stream->Count != 0;

	__atomic_store_n ( &stream->Audio.PCM.Audio.Cancel, 1, __ATOMIC_RELAXED );

	if ( stream->Playing )
	{
		// Wake Bluetooth2's cancellable reply wait, even if USB I/O is still pending.
		stream->Base->IExec->Signal ( stream->Worker, SIGBREAKF_CTRL_C );
	}
	else
	{
		while ( stream->Count )
		{
			MediaBluetooth_Reply ( stream, 0, IOERR_ABORTED );
		}

		stream->AbortingWrites = FALSE;
	}
}

// --

static SEC_CODE void
FinishWrites ( struct MediaBluetooth * stream )
{
	struct MediaBluetoothWrite * write;

	U32 index;
	S32 unsent;
	U32 bytes;

	index = 0;

	while ( index < stream->Count )
	{
		write = &stream->Writes[index];

		// Frames are credited after Bluetooth2 submits each complete media packet.
		if ( ! write->Copied )
		{
			break;
		}

		unsent = (S32)( write->EndFrame - stream->SentFrames );
		bytes  = unsent > 0 ? MIN ( write->Copied / MEDIA_BT_FRAME_BYTES, (U32)unsent ) * MEDIA_BT_FRAME_BYTES : 0;
		write->Request->io_Actual = write->Copied - bytes;

		if ( write->Request->io_Actual != write->Request->io_Length )
		{
			break;
		}

		if ( stream->Stopping )
		{
			index++;
		}
		else
		{
			MediaBluetooth_Reply ( stream, index, 0 );
		}
	}
}

// --

static SEC_CODE void
SentPCM ( PTR context, U32 frames )
{
	struct MediaBluetooth *	 stream;
	struct USB2MediaDevice * base;

	stream = context;
	base   = stream->Base;

	base->IExec->ObtainSemaphore ( &base->Lock );

	stream->SentFrames = frames;

	FinishWrites ( stream );

	base->IExec->ReleaseSemaphore ( &base->Lock );
}

// --

static SEC_CODE S32
ReadPCM ( PTR context, U8 * data, U32 length )
{
	struct MediaBluetooth *		 stream;
	struct USB2MediaDevice *	 base;
	struct MediaBluetoothWrite * write;
	struct IOStdReq *			 request;

	U32 index;
	U32 used;
	U32 bytes;
	U32 frames;
	S32 result;

	stream = context;
	base   = stream->Base;
	used   = 0;
	result = length;

	base->IExec->ObtainSemaphore ( &base->Lock );

	if ( stream->Stopping )
	{
		result = -1;
		goto done;
	}

	if ( ( ! stream->Count ) && ( ( stream->Closing ) || ( stream->IdleFrames >= stream->Audio.PCM.Audio.Rate / 4 ) ) )
	{
		stream->Draining = TRUE;
		result			 = 0;
		goto done;
	}

#ifndef USB2_QUIET
	if ( ! stream->Frames )
	{
		base->IExec->DebugPrintF ( "USB2 Bluetooth audio: A2DP streaming at %lu Hz\n", stream->Audio.PCM.Audio.Rate );
	}
#endif

	for ( index = 0; ( index < stream->Count ) && ( used < length ); index++ )
	{
		write	= &stream->Writes[index];
		request = write->Request;
		bytes	= MIN ( length - used, request->io_Length - write->Copied );

		if ( ! bytes )
		{
			continue;
		}

		base->IExec->CopyMem ( (U8 *)request->io_Data + write->Copied, data + used, bytes );

		used += bytes;
		write->Copied += bytes;
		stream->Frames += bytes / MEDIA_BT_FRAME_BYTES;
		write->EndFrame = stream->Frames;
	}

	if ( used )
	{
		stream->IdleFrames = 0;
	}

	frames = ( length - used ) / MEDIA_BT_FRAME_BYTES;
	stream->Frames += frames;
	stream->IdleFrames += frames;

	// Fill the current SBC batch while waiting for the next client write.
	while ( used < length )
	{
		data[used++] = 0;
	}

done:
	base->IExec->ReleaseSemaphore ( &base->Lock );

	return ( result );
}

// --

static SEC_CODE S8
Play ( struct MediaBluetooth * stream )
{
	struct USB2MediaDevice *	  base;
	struct Bluetooth2IFace *	  bt;
	struct Bluetooth2AudioIFace * audio;
	struct IORequest			  device;
	struct BTHCIError			  error;
	enum BTHCIResult			  result;

	base = stream->Base;

	bt = MediaBluetooth_Interface ( base, &device );

	if ( ! bt )
	{
		return ( USB2Err_Device_Detached );
	}

	audio = (PTR)base->IExec->GetInterface ( (PTR)device.io_Device, BLUETOOTH2_AUDIO_INTERFACE, BLUETOOTH2_AUDIO_VERSION, NULL );

	if ( ! audio )
	{
		result = BT_HCI_UNSUPPORTED;
	}
	else
	{
		error = (struct BTHCIError){ 0 };

		result = audio->PlayController ( stream->Route.Local, &stream->Audio, &error );

		base->IExec->DropInterface ( (PTR)audio );
	}

	if ( ( audio ) && ( result != BT_HCI_OK ) && ( result != BT_RFCOMM_CANCELLED ) )
	{
		base->IExec->DebugPrintF (
			"USB2 Bluetooth audio: result %lu, HCI $%04lx status $%02lx, transport %ld, AVDTP $%02lx/$%02lx\n", (U32)result,
			(U32)error.Opcode, (U32)error.Status, (S32)error.TransportError, (U32)stream->Audio.PCM.Audio.Signal,
			(U32)stream->Audio.PCM.Audio.Status );
	}

	MediaBluetooth_Release ( base, bt, &device );

	if ( result == BT_HCI_NO_CONTROLLER )
	{
		return ( USB2Err_Device_Detached );
	}

	if ( result == BT_HCI_CONTROLLER_BUSY )
	{
		return ( IOERR_UNITBUSY );
	}

	return ( AUDIO_ERR_BLUETOOTH );
}

// --

SEC_CODE S32
MediaBluetooth_Worker ( void )
{
	struct MediaBluetooth *	 stream;
	struct USB2MediaDevice * base;
	struct ExecIFace *		 IExec;
	struct Task *			 task;

	S8 error;

	IExec = USB2_GetExecIFace ();

	task = IExec->FindTask ( NULL );

	stream					  = task->tc_UserData;
	base					  = stream->Base;
	stream->Audio.PCM.Context = stream;
	stream->Audio.PCM.Read	  = ReadPCM;
	stream->Audio.Sent		  = SentPCM;

	IExec->CopyMem ( stream->Route.Peer, stream->Audio.PCM.Audio.Address, sizeof ( stream->Route.Peer ) );

	IExec->ObtainSemaphore ( &base->Lock );

	stream->Worker = task;

	while ( ! stream->Closing )
	{
		if ( stream->Count )
		{
			stream->Audio.PCM.Audio.Rate = stream->Rate;
			stream->SentFrames			 = 0;
			stream->Draining			 = FALSE;
			stream->Frames				 = 0;
			stream->IdleFrames			 = 0;
			stream->Stopping			 = FALSE;
			stream->Playing				 = TRUE;

			IExec->SetSignal ( 0, SIGBREAKF_CTRL_C );

			__atomic_store_n ( &stream->Audio.PCM.Audio.Cancel, 0, __ATOMIC_RELAXED );

			IExec->ReleaseSemaphore ( &base->Lock );

			error = Play ( stream );

			IExec->ObtainSemaphore ( &base->Lock );

			stream->Playing = FALSE;

			if ( stream->AbortingWrites )
			{
				while ( stream->Count )
				{
					MediaBluetooth_Reply ( stream, 0, IOERR_ABORTED );
				}

				stream->AbortingWrites = FALSE;
			}
			else if ( ( ! stream->Stopping ) && ( ! stream->Draining ) )
			{
				while ( stream->Count )
				{
					MediaBluetooth_Reply ( stream, 0, error );
				}
			}
		}
		else
		{
			IExec->ReleaseSemaphore ( &base->Lock );

			IExec->Wait ( MEDIA_BT_WAKE );

			IExec->ObtainSemaphore ( &base->Lock );
		}
	}

	base->Bluetooth = NULL;

	IExec->ReleaseSemaphore ( &base->Lock );

	IExec->FreeVec ( stream );

	return ( 0 );
}

// --
