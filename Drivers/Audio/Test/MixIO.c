
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dostags.h>
#include "MixTest.h"

// --

static LONG
Mix_IOProcess ( void )
{
	struct MixIOWorker * worker;
	struct MixIOWork *	 work;
	struct MixOutput *	 output;
	struct MixWrite *	 write;
	struct Message *	 message;
	struct Task *		 task;

	U32 mask;
	U32 pending;
	U32 slot;

	pending = 0;

	task = FindTask ( NULL );

	worker = task->tc_UserData;
	output = worker->Control.Output;

	worker->Commands = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	worker->Replies = AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ( ! worker->Commands ) || ( ! worker->Replies ) )
	{
		if ( worker->Commands )
		{
			FreeSysObject ( ASOT_PORT, worker->Commands );
		}

		if ( worker->Replies )
		{
			FreeSysObject ( ASOT_PORT, worker->Replies );
		}

		worker->Commands = NULL;
		worker->Replies	 = NULL;

		ReplyMsg ( &worker->Control.Message );

		return ( RETURN_FAIL );
	}

	mask = ( 1UL << worker->Commands->mp_SigBit ) | ( 1UL << worker->Replies->mp_SigBit );

	ReplyMsg ( &worker->Control.Message );

	for ( ;; )
	{
		Wait ( mask );

		while ( ( message = GetMsg ( worker->Replies ) ) )
		{
			for ( slot = 0; slot < output->Depth; slot++ )
			{
				write = &output->Writes[slot];

				if ( ( pending & ( 1U << slot ) ) && ( message == &write->Request.IO.io_Message ) )
				{
					pending &= ~( 1U << slot );

					ReplyMsg ( &write->Work.Message );

					break;
				}
			}
		}

		while ( ( work = (PTR)GetMsg ( worker->Commands ) ) )
		{
			switch ( work->Operation )
			{
				case MIX_IO_OPEN:
				{
					// The slot keeps its ID until the open replies, including after a timeout.
					worker->OpenError = Mix_OpenOutput ( worker->Replies, &worker->Prepared, output->Status.ID );

					break;
				}

				case MIX_IO_WRITE:
				{
					write = (PTR)work;
					slot  = write - output->Writes;
					pending |= 1U << slot;

					SendIO ( (PTR)&write->Request.IO );

					// Keep the write and its samples until the device replies.
					continue;
				}

				case MIX_IO_ABORT:
				{
					for ( slot = 0; slot < output->Depth; slot++ )
					{
						if ( pending & ( 1U << slot ) )
						{
							AbortIO ( (PTR)&output->Writes[slot].Request.IO );
						}
					}

					break;
				}

				case MIX_IO_CLOSE:
				{
					CloseDevice ( (PTR)&output->Request.IO );

					break;
				}

				case MIX_IO_STOP:
				{
					FreeSysObject ( ASOT_PORT, worker->Replies );

					FreeSysObject ( ASOT_PORT, worker->Commands );

					return ( RETURN_OK );
				}
			}

			ReplyMsg ( &work->Message );
		}
	}
}

// --

BOOL
Mix_StartIO ( struct MixServer * server )
{
	struct MixIOWorker * worker;
	struct Process *	 process;

	U32 slot;

	for ( slot = 0; slot < MIX_OUTPUTS; slot++ )
	{
		worker								 = &server->Workers[slot];
		worker->Control.Output				 = &server->Outputs[slot];
		worker->Control.Message.mn_Length	 = sizeof ( worker->Control );
		worker->Control.Message.mn_ReplyPort = server->IOReplies;
		worker->Death.dm_Msg.mn_Node.ln_Type = NT_MESSAGE;
		worker->Death.dm_Msg.mn_Length		 = sizeof ( worker->Death );
		worker->Death.dm_Msg.mn_ReplyPort	 = server->IOExits;

		process = CreateNewProcTags (				 //
			NP_Entry, Mix_IOProcess,				 //
			NP_Name, "USB2Audio output",			 //
			NP_UserData, worker,					 //
			NP_Child, FALSE,						 //
			NP_Input, 0,							 //
			NP_Output, 0,							 //
			NP_CurrentDir, 0,						 //
			NP_ProgramDir, 0,						 //
			NP_CopyVars, FALSE,						 //
			NP_Priority, AUDIO_WORKER_PRIORITY,		 //
			NP_NotifyOnDeathMessage, &worker->Death, //
			TAG_END									 //
		);

		if ( ! process )
		{
			return ( FALSE );
		}

		worker->Started = TRUE;

		WaitPort ( server->IOReplies );

		GetMsg ( server->IOReplies );

		if ( ! worker->Commands )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

void
Mix_StopIO ( struct MixServer * server )
{
	struct MixIOWorker * worker;

	U32 slot;
	U32 started;

	started = 0;

	for ( slot = 0; slot < MIX_OUTPUTS; slot++ )
	{
		worker = &server->Workers[slot];
		started += worker->Started;

		if ( worker->Commands )
		{
			worker->Control.Operation = MIX_IO_STOP;

			PutMsg ( worker->Commands, &worker->Control.Message );
		}
	}

	while ( started )
	{
		WaitPort ( server->IOExits );

		GetMsg ( server->IOExits );

		started--;
	}
}

// --

void
Mix_CollectIO ( struct MixServer * server )
{
	struct MixIOWork * work;
	struct MixOutput * output;

	while ( ( work = (PTR)GetMsg ( server->IOReplies ) ) )
	{
		output = work->Output;

		switch ( work->Operation )
		{
			case MIX_IO_OPEN:
			{
				Mix_FinishOpen ( server, output );

				break;
			}

			case MIX_IO_WRITE:
			{
				( (struct MixWrite *)work )->Replied = TRUE;
				break;
			}

			case MIX_IO_ABORT:
			{
				output->Cancelling = FALSE;
				break;
			}

			case MIX_IO_CLOSE:
			{
				output->Status.State = output->CloseState;
				break;
			}

			case MIX_IO_STOP:
			{
				break;
			}
		}
	}
}

// --

void
Mix_QueueWrite ( struct MixServer * server, struct MixOutput * output, struct MixWrite * write )
{
	struct MixIOWorker * worker;

	worker							 = &server->Workers[output - server->Outputs];
	write->Replied					 = FALSE;
	write->Work.Operation			 = MIX_IO_WRITE;
	write->Work.Output				 = output;
	write->Work.Message.mn_Length	 = sizeof ( write->Work );
	write->Work.Message.mn_ReplyPort = server->IOReplies;

	PutMsg ( worker->Commands, &write->Work.Message );
}

// --

void
Mix_QueueAbort ( struct MixServer * server, struct MixOutput * output )
{
	struct MixIOWorker * worker;

	worker					  = &server->Workers[output - server->Outputs];
	output->Cancelling		  = TRUE;
	worker->Control.Operation = MIX_IO_ABORT;

	PutMsg ( worker->Commands, &worker->Control.Message );
}

// --

void
Mix_QueueClose ( struct MixServer * server, struct MixOutput * output, U32 state )
{
	struct MixIOWorker * worker;

	worker					  = &server->Workers[output - server->Outputs];
	output->Status.State	  = MIX_CLOSING;
	output->CloseState		  = state;
	worker->Control.Operation = MIX_IO_CLOSE;

	PutMsg ( worker->Commands, &worker->Control.Message );
}

// --
