
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "AC97.h"
#include <exec/execbase.h>

// --

#define AC97_WAKE SIGBREAKF_CTRL_E
#define AC97_POLL_US 2000U
#define AC97_TIMEOUT_US 250000U

struct WorkerStartup
{
	struct Message Message;
	struct AC97Base *Base;
	BOOL Ready;
};

// --

static U32
Now( struct AC97Base *base )
{
	struct TimeVal time;

	base->Timer->GetUpTime( &time );

	return ( time.Seconds * 1000000U + time.Microseconds );
}

// --

struct AC97Position
{
	U32 Complete;
	U16 Status;
	U16 Remaining;
};

// --

// Compare CIV before and after the status and sample-count reads.
static BOOL
ReadPosition( struct AC97Base *base, struct AC97Position *position )
{
	struct PCIDevice *device;

	U32 attempt;
	U8 index;
	U8 current;

	device = base->Device;

	for( attempt = 0; attempt < 4; attempt++ )
	{
		index = device->InByte( base->Native + AC97_PO_CIV );

		position->Status = device->InWord( base->Native + AC97_PO_SR );

		position->Remaining = device->InWord( base->Native + AC97_PO_PICB );

		current = device->InByte( base->Native + AC97_PO_CIV );

		if ( index == current )
		{
			if ( ( index > AC97_DESCRIPTOR_MASK ) || ( position->Status == 0xffff ) )
			{
				return ( FALSE );
			}

			position->Complete = ( index - base->Head ) & AC97_DESCRIPTOR_MASK;

			// CELV is a hardware state. LVBCI can be lost when an old event is acknowledged.
			if ( ( ( position->Status & ( AC97_HALTED | AC97_CURRENT_EQUALS_LAST ) ) ==
				( AC97_HALTED | AC97_CURRENT_EQUALS_LAST ) ) && ( position->Complete == base->Count - 1 ) )
			{
				position->Complete++;
			}

			return ( position->Complete <= base->Count );
		}
	}

	return ( FALSE );
}

// --

// Playback state and queued requests are protected by base->Lock.
static void
Retire( struct AC97Base *base, U32 bytes, S8 error )
{
	struct AC97Write *write;
	struct IOStdReq *request;

	write = &base->Writes[base->Head % AC97_BUFFER_SLOTS];
	request = write->Request;
	base->Head = ( base->Head + 1 ) & AC97_DESCRIPTOR_MASK;
	base->Count--;
	request->io_Actual += bytes;

	if ( ! base->Ordinary )
	{
		request->io_Error = error;

		base->Exec->ReplyMsg( (PTR) request );
	}
}

// --

static void
FinishOrdinary( struct AC97Base *base, S8 error )
{
	struct IOStdReq *request;

	request = base->Ordinary;
	base->Ordinary = NULL;
	request->io_Error = error;

	base->Exec->ReplyMsg( (PTR) request );
}

// --

void
AC97_Stop( struct AC97Base *base, S8 error )
{
	struct AC97Position position;
	struct AC97Write *write;
	struct PCIDevice *device;

	U32 attempt;
	U32 completed;
	U32 partial;
	U32 remaining;
	U32 length;
	U16 command;
	U16 status;

	device = base->Device;
	completed = 0;
	partial = 0;

	device->OutByte( base->Native + AC97_PO_CR, 0 );

	for( attempt = 0; attempt < 2048; attempt++ )
	{
		status = device->InWord( base->Native + AC97_PO_SR );

		if ( ( status != 0xffff ) && ( status & AC97_HALTED ) )
		{
			break;
		}
	}

	if ( attempt < 2048 )
	{
		if ( ( base->Count ) && ( ReadPosition( base, &position ) ) )
		{
			completed = position.Complete;

			if ( completed < base->Count )
			{
				write = &base->Writes[( base->Head + completed ) % AC97_BUFFER_SLOTS];
				remaining = position.Remaining * 2;

				if ( ( remaining ) && ( remaining < write->Length ) )
				{
					partial = ( write->Length - remaining ) & ~( AC97_FRAME_BYTES - 1 );
				}
			}
		}

		device->OutByte( base->Native + AC97_PO_CR, AC97_RESET );

		for( attempt = 0; attempt < 2048; attempt++ )
		{
			if ( ! ( device->InByte( base->Native + AC97_PO_CR ) & AC97_RESET ) )
			{
				break;
			}
		}

		device->OutWord( base->Native + AC97_PO_SR, AC97_STATUS_CLEAR );
	}

	if ( attempt == 2048 )
	{
		command = device->ReadConfigWord( PCI_COMMAND );

		device->WriteConfigWord( PCI_COMMAND, command & ~PCI_COMMAND_MASTER );

		base->Fault = TRUE;

		base->Exec->DebugPrintF( "USB2 Audio: AC97 DMA did not stop, disabling bus mastering\n" );
	}

	while( base->Count )
	{
		if ( completed )
		{
			length = base->Writes[base->Head % AC97_BUFFER_SLOTS].Length;
			completed--;
		}
		else
		{
			length = partial;
			partial = 0;
		}

		Retire( base, length, error );
	}

	if ( base->Ordinary )
	{
		FinishOrdinary( base, error );
	}

	base->Started = FALSE;
	base->Head = 0;
}

// --

static void
Submit( struct AC97Base *base, struct IOStdReq *request, U32 sent, U32 length )
{
	struct AC97Descriptor *descriptor;
	struct PCIDevice *device;
	struct AC97Write *write;

	U32 index;
	U32 slot;
	U32 offset;
	U8 *buffer;

	device = base->Device;
	index = ( base->Head + base->Count ) & AC97_DESCRIPTOR_MASK;
	slot = index % AC97_BUFFER_SLOTS;
	offset = ( slot + 1 ) * AC97_BLOCK_BYTES;
	buffer = (U8 *) base->DMA + offset;
	descriptor = &base->DMA[index];
	write = &base->Writes[slot];

	base->Exec->CopyMem( (U8 *) request->io_Data + sent, buffer, length );

	descriptor->Address = __builtin_bswap32( base->DMAAddress + offset );
	descriptor->Control = __builtin_bswap32( AC97_INTERRUPT_ON_COMPLETION | ( length / 2 ) );

	base->Exec->CacheClearE( buffer, length, CACRF_ClearD );

	base->Exec->CacheClearE( descriptor, sizeof( *descriptor ), CACRF_ClearD );

	// The controller may fetch the descriptor as soon as LVI is written.
	__asm__ volatile( "sync" : : : "memory" );

	write->Request = request;
	write->Length = length;

	if ( ! base->Count )
	{
		base->Progress = Now( base );
	}

	if ( ! base->Started )
	{
		device->OutLong( base->Native + AC97_PO_BDBAR, base->DMAAddress );
	}

	device->OutByte( base->Native + AC97_PO_LVI, index );

	if ( ! base->Started )
	{
		device->OutByte( base->Native + AC97_PO_CR, AC97_RUN );

		base->Started = TRUE;
	}

	base->Count++;
}

// --

static void
FillOrdinary( struct AC97Base *base )
{
	struct IOStdReq *request;

	U32 length;

	request = base->Ordinary;

	while( ( base->Count < AUDIO_MAX_QUEUED_WRITES ) && ( base->Submitted < request->io_Length ) )
	{
		length = request->io_Length - base->Submitted;

		if ( length > AC97_BLOCK_BYTES )
		{
			length = AC97_BLOCK_BYTES;
		}

		Submit( base, request, base->Submitted, length );

		base->Submitted += length;
	}
}

// --

BOOL
AC97_Queue( struct AC97Base *base, struct IOStdReq *request )
{
	BOOL ordinary;

	ordinary = request->io_Command == CMD_WRITE;

	if ( ( ! request->io_Data ) || ( ! request->io_Length ) || ( request->io_Length % AC97_FRAME_BYTES ) ||
		( ( ! ordinary ) && ( request->io_Length > AC97_BLOCK_BYTES ) ) )
	{
		request->io_Error = IOERR_BADLENGTH;

		return ( FALSE );
	}

	if ( ( base->Ordinary ) || ( base->Count == AUDIO_MAX_QUEUED_WRITES ) || ( ( base->Count ) && ( ordinary ) ) )
	{
		request->io_Error = IOERR_UNITBUSY;

		return ( FALSE );
	}

	request->io_Offset = 0;
	request->io_Flags &= ~IOF_QUICK;
	request->io_Message.mn_Node.ln_Type = NT_MESSAGE;

	if ( ordinary )
	{
		base->Ordinary = request;
		base->Submitted = 0;

		FillOrdinary( base );
	}
	else
	{
		Submit( base, request, 0, request->io_Length );
	}

	base->Exec->Signal( base->Worker, AC97_WAKE );

	return ( TRUE );
}

// --

static void
PollPlayback( struct AC97Base *base )
{
	struct AC97Position position;

	U32 now;

	now = Now( base );

	if ( ReadPosition( base, &position ) )
	{
		if ( position.Complete )
		{
			base->Progress = now;
		}

		base->Device->OutWord( base->Native + AC97_PO_SR, position.Status & AC97_STATUS_CLEAR );

		while( position.Complete )
		{
			Retire( base, base->Writes[base->Head % AC97_BUFFER_SLOTS].Length, 0 );

			position.Complete--;
		}

		// Exhaustion of the last submitted buffer can also set FIFOE.
		if ( ( base->Count ) && ( position.Status & AC97_FIFO_ERROR ) && ( ! ( position.Status & AC97_LAST_COMPLETE ) ) )
		{
			AC97_Stop( base, AUDIO_ERR_SHORT_WRITE );

			return;
		}

		if ( base->Ordinary )
		{
			if ( base->Ordinary->io_Actual == base->Ordinary->io_Length )
			{
				FinishOrdinary( base, 0 );
			}
			else
			{
				FillOrdinary( base );
			}
		}
	}

	if ( ( base->Count ) && ( Now( base ) - base->Progress >= AC97_TIMEOUT_US ) )
	{
		AC97_Stop( base, AUDIO_ERR_SHORT_WRITE );
	}
}

// --

static BOOL
Publish( struct AC97Base *base )
{
	struct IORequest request;
	struct USB2MediaIFace *media;
	struct ExecIFace *exec;

	BOOL registered;

	exec = base->Exec;
	request = (struct IORequest) { 0 };
	request.io_Message.mn_Length = sizeof( request );

	if ( exec->OpenDevice( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, &request, 0 ) )
	{
		return ( FALSE );
	}

	media = (PTR) exec->GetInterface( (PTR) request.io_Device, USB2_MEDIA_PCI_AUDIO_INTERFACE, USB2_MEDIA_INTERFACE_VERSION, NULL );

	registered = FALSE;

	if ( media )
	{
		registered = media->RegisterBackend( (PTR) base );

		exec->DropInterface( (PTR) media );
	}

	exec->CloseDevice( &request );

	return ( registered );
}

// --

static S32
Worker( void )
{
	struct ExecIFace *exec;
	struct WorkerStartup *startup;
	struct AC97Base *base;
	struct MsgPort *port;
	struct TimeRequest *timer;

	BOOL active;
	BOOL opened;

	exec = IExec;

	startup = exec->FindTask( NULL )->tc_UserData;
	base = startup->Base;
	timer = NULL;
	opened = FALSE;

	port = exec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( port )
	{
		timer = exec->AllocSysObjectTags( ASOT_IOREQUEST, ASOIOR_Size, sizeof( *timer ), ASOIOR_ReplyPort, port, TAG_END );
	}

	if ( timer )
	{
		opened = ! exec->OpenDevice( TIMERNAME, UNIT_MICROHZ, (PTR) timer, 0 );
	}

	if ( opened )
	{
		base->Timer = (PTR) exec->GetInterface( (PTR) timer->Request.io_Device, "main", 1, NULL );
	}

	if ( base->Timer )
	{
		base->Worker = exec->FindTask( NULL );

		startup->Ready = Publish( base );

		if ( startup->Ready )
		{
			exec->ReplyMsg( &startup->Message );

			for( ;; )
			{
				exec->ObtainSemaphore( &base->Lock );

				if ( base->Count )
				{
					PollPlayback( base );
				}

				active = base->Count != 0;

				exec->ReleaseSemaphore( &base->Lock );

				if ( active )
				{
					timer->Request.io_Command = TR_ADDREQUEST;
					timer->Time.Seconds = 0;
					timer->Time.Microseconds = AC97_POLL_US;

					if ( exec->DoIO( (PTR) timer ) )
					{
						exec->ObtainSemaphore( &base->Lock );

						AC97_Stop( base, AUDIO_ERR_SHORT_WRITE );

						exec->ReleaseSemaphore( &base->Lock );
					}
				}
				else
				{
					exec->Wait( AC97_WAKE );
				}
			}
		}

		exec->DropInterface( (PTR) base->Timer );
	}

	if ( opened )
	{
		exec->CloseDevice( (PTR) timer );
	}

	if ( timer )
	{
		exec->FreeSysObject( ASOT_IOREQUEST, timer );
	}

	if ( port )
	{
		exec->FreeSysObject( ASOT_PORT, port );
	}

	// Keep the failed library mapped until this process has returned to DOS.
	exec->Forbid();

	exec->ReplyMsg( &startup->Message );

	return ( RETURN_FAIL );
}

// --

BOOL
AC97_StartWorker( struct AC97Base *base, struct DOSIFace *dos )
{
	struct WorkerStartup startup;
	struct MsgPort *reply;
	struct ExecIFace *exec;

	exec = base->Exec;

	reply = exec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( FALSE );
	}

	startup = (struct WorkerStartup) { 0 };
	startup.Message.mn_ReplyPort = reply;
	startup.Base = base;

	if ( dos->CreateNewProcTags( NP_Entry, Worker, NP_Name, "AC97 playback", NP_UserData, &startup,
		NP_Child, FALSE, NP_Input, 0, NP_Output, 0, NP_CurrentDir, 0, NP_ProgramDir, 0,
		NP_CopyVars, FALSE, TAG_END ) )
	{
		exec->WaitPort( reply );

		exec->GetMsg( reply );
	}

	exec->FreeSysObject( ASOT_PORT, reply );

	return ( startup.Ready );
}

// --
