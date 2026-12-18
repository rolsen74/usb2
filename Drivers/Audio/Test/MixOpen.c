
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include <dos/dostags.h>
#include <string.h>
#include <devices/usb2pcm.h>
#include "MixTest.h"
#include "EndpointList.h"

// --

struct MixScanJob
{
	struct DeathMessage	   Death;
	struct AudioEndpoint * Entries;

	U32	 Count;
	BOOL USBComplete;
};

// --

static void
Mix_DescribeOutput ( struct MixOutputStatus * output, const struct AudioEndpoint * entry )
{
	memcpy ( output->Name, entry->Name, sizeof ( output->Name ) );

	output->Name[sizeof ( output->Name ) - 1] = 0;
	output->Transport						  = entry->Transport;
}

// --

static LONG
Mix_ScanJob ( void )
{
	struct MixScanJob * job;
	struct Task *		task;

	task = FindTask ( NULL );

	job = task->tc_UserData;

	job->Entries = Audio_TestGetEndpoints ( &job->Count, &job->USBComplete );

	return ( RETURN_OK );
}

// --

static BOOL
Mix_StartScan ( struct MixServer * server )
{
	struct MixScanJob * job;
	struct Process *	process;

	job = AllocVecTags ( sizeof ( *job ), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_END );

	if ( ! job )
	{
		return ( FALSE );
	}

	job->Death.dm_Msg.mn_Node.ln_Type = NT_MESSAGE;
	job->Death.dm_Msg.mn_ReplyPort	  = server->ScanReplies;
	job->Death.dm_Msg.mn_Length		  = sizeof ( job->Death );

	process = CreateNewProcTags (			  //
		NP_Entry, Mix_ScanJob,				  //
		NP_Name, "USB2Audio endpoint scan",	  //
		NP_UserData, job,					  //
		NP_Child, FALSE,					  //
		NP_Input, 0,						  //
		NP_Output, 0,						  //
		NP_CurrentDir, 0,					  //
		NP_ProgramDir, 0,					  //
		NP_CopyVars, FALSE,					  //
		NP_NotifyOnDeathMessage, &job->Death, //
		TAG_END								  //
	);

	if ( ! process )
	{
		FreeVec ( job );

		return ( FALSE );
	}

	return ( TRUE );
}

// --

void
Mix_BeginOpen ( struct MixServer * server, struct MixOutput * output )
{
	struct MixIOWorker * worker;

	worker					  = &server->Workers[output - server->Outputs];
	output->LastAttempt		  = server->Tick;
	output->Status.State	  = MIX_OPENING;
	output->Status.Error	  = 0;
	worker->Control.Operation = MIX_IO_OPEN;
	server->Opening++;

	PutMsg ( worker->Commands, &worker->Control.Message );
}

// --

void
Mix_FinishOpen ( struct MixServer * server, struct MixOutput * output )
{
	struct MixIOWorker * worker;

	BOOL timedOut;

	worker				 = &server->Workers[output - server->Outputs];
	timedOut			 = output->Status.State == MIX_OPEN_TIMED_OUT;
	output->Status.State = MIX_CLOSED;
	output->Status.Error = timedOut ? IOERR_ABORTED : worker->OpenError;

	if ( ! worker->OpenError )
	{
		if ( ( ! server->Closing ) && ( ! timedOut ) )
		{
			Mix_AdoptOutput ( output, &worker->Prepared );
		}
		else
		{
			output->Request = worker->Prepared.Request;

			Mix_QueueClose ( server, output, MIX_CLOSED );
		}
	}
	else if ( ( worker->OpenError == IOERR_UNITBUSY ) && ( ! output->Status.Name[0] ) )
	{
		// Enumeration may be waiting on another backend.
		strcpy ( output->Status.Name, output->Status.ID );
	}

	server->Opening--;
}

// --

static BOOL
Mix_DiscoverableSlot ( const struct MixServer * server, U32 slot )
{
	const struct MixOutput * output;

	U32 index;
	U32 route;

	output = &server->Outputs[slot];
	route  = slot + 1;

	if ( ( server->Default == route ) || ( server->PausedDefault == route ) )
	{
		return ( FALSE );
	}

	if ( ! output->Status.ID[0] )
	{
		return ( TRUE );
	}

	if ( ( ! output->Discovered ) || ( ( output->Status.State != MIX_CLOSED ) && ( output->Status.State != MIX_IDLE ) ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < MIX_ENGINE_STREAMS; index++ )
	{
		if ( ( server->Streams[index].Status.Selected == route )
			 || ( ( index < MIX_STREAMS ) && ( server->Slots[index].Selected == route ) ) )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

void
Mix_DiscoverOutputs ( struct MixServer * server )
{
	U32 slot;

	if ( ( ! server->Discover ) || ( server->Scanning ) )
	{
		return;
	}

	if ( server->ScanOnUSBChange )
	{
		// Give the USB class one tick to publish its endpoints.
		if ( server->Tick == server->USBChangeTick )
		{
			return;
		}

		server->ScanOnUSBChange = FALSE;
		server->ScanInterval	= MIX_SCAN_TICKS;
	}
	else if ( server->Tick - server->LastScan < server->ScanInterval )
	{
		return;
	}

	for ( slot = 0; slot < MIX_OUTPUTS; slot++ )
	{
		if ( Mix_DiscoverableSlot ( server, slot ) )
		{
			server->LastScan = server->Tick;
			server->Scanning = Mix_StartScan ( server );

			if ( ! server->Scanning )
			{
				server->ScanInterval = MIX_SCAN_TICKS;
			}

			return;
		}
	}
}

// --

static BOOL
Mix_SupportsEndpoint ( const struct AudioEndpoint * entry )
{
	return ( ( entry->Direction == AUDIO_ENDPOINT_OUTPUT )
			 && ( ( entry->Transport == AUDIO_TRANSPORT_USB ) || ( entry->Transport == AUDIO_TRANSPORT_PCI ) )
			 && ( entry->DefaultFormat.Channels == MIX_CHANNELS )
			 && ( AudioPCM_SampleBytes ( entry->DefaultFormat.Encoding ) >= 2 ) && ( entry->ID[0] )
			 && ( memchr ( entry->ID, 0, sizeof ( entry->ID ) ) ) );
}

// --

static BOOL
Mix_EndpointPresent ( const struct AudioEndpoint * entries, U32 count, const char * id )
{
	U32 index;

	for ( index = 0; index < count; index++ )
	{
		if ( ! strncmp ( entries[index].ID, id, AUDIO_ENDPOINT_ID_SIZE ) )
		{
			return ( TRUE );
		}
	}

	return ( FALSE );
}

// --

U32
Mix_FindOutput ( const struct MixServer * server, const char * id )
{
	U32 slot;

	for ( slot = 0; slot < MIX_OUTPUTS; slot++ )
	{
		if ( ! strcmp ( id, server->Outputs[slot].Status.ID ) )
		{
			return ( slot + 1U );
		}
	}

	return ( MIX_FOLLOW );
}

// --

static U32
Mix_DiscoverySlot ( const struct MixServer * server, const struct AudioEndpoint * entries, U32 count,
					const struct AudioEndpoint * entry, BOOL usbComplete )
{
	const struct MixOutput * output;

	U32 slot;
	U32 replacement;

	replacement = MIX_OUTPUTS;

	for ( slot = 0; slot < MIX_OUTPUTS; slot++ )
	{
		if ( ! Mix_DiscoverableSlot ( server, slot ) )
		{
			continue;
		}

		output = &server->Outputs[slot];

		if ( ! output->Status.ID[0] )
		{
			return ( slot );
		}

		if ( ( ! usbComplete ) && ( output->Status.Transport == AUDIO_TRANSPORT_USB ) )
		{
			continue;
		}

		if ( ( replacement == MIX_OUTPUTS )
			 && ( ( ( output->Status.State == MIX_IDLE ) && ( output->Status.Transport == AUDIO_TRANSPORT_PCI )
					&& ( entry->Transport == AUDIO_TRANSPORT_USB ) )
				  || ( ( output->Status.State == MIX_CLOSED ) && ( ! output->WasReady ) )
				  || ( ! Mix_EndpointPresent ( entries, count, output->Status.ID ) ) ) )
		{
			replacement = slot;
		}
	}

	return ( replacement );
}

// --

static void
Mix_ApplyDiscovery ( struct MixServer * server, const struct MixScanJob * job )
{
	struct MixOutput *			 output;
	const struct AudioEndpoint * entry;

	U32 index;
	U32 slot;

	for ( index = 0; index < job->Count; index++ )
	{
		entry = &job->Entries[index];

		if ( ( ! Mix_SupportsEndpoint ( entry ) ) || ( Mix_FindOutput ( server, entry->ID ) ) )
		{
			continue;
		}

		slot = Mix_DiscoverySlot ( server, job->Entries, job->Count, entry, job->USBComplete );

		if ( slot < MIX_OUTPUTS )
		{
			output = &server->Outputs[slot];

			memset ( output, 0, sizeof ( *output ) );

			strcpy ( output->Status.ID, entry->ID );

			Mix_DescribeOutput ( &output->Status, entry );

			output->Discovered	 = TRUE;
			output->Status.State = MIX_IDLE;
			server->ScanInterval = MIX_SCAN_TICKS;
		}
	}
}

// --

void
Mix_CollectDiscovery ( struct MixServer * server )
{
	struct MixScanJob * job;

	while ( ( job = (PTR)GetMsg ( server->ScanReplies ) ) )
	{
		server->Scanning = FALSE;

		if ( ( job->Entries ) && ( job->USBComplete ) && ( server->USBSubscription ) )
		{
			server->ScanInterval = MIN ( server->ScanInterval * 2U, MIX_SCAN_MAX_TICKS );
		}
		else
		{
			server->ScanInterval = MIX_SCAN_TICKS;
		}

		if ( ( ! server->Closing ) && ( job->Entries ) )
		{
			Mix_ApplyDiscovery ( server, job );
		}

		FreeVec ( job->Entries );

		FreeVec ( job );
	}
}

// --
