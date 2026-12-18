
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "PCIAudio.h"

// --

#define PCI_AUDIO_POLL_US 2000U

struct WorkerStartup
{
	struct Message		  Message;
	struct PCIAudioBase * Base;
	BOOL				  Ready;
};

// --

static BOOL
Publish ( struct PCIAudioBase * base, struct IORequest * request )
{
	struct USB2MediaIFace * media;
	struct ExecIFace *		exec;

	BOOL registered;

	exec						  = base->Exec;
	*request					  = (struct IORequest){ 0 };
	request->io_Message.mn_Length = sizeof ( *request );

	if ( exec->OpenDevice ( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, request, 0 ) )
	{
		return ( FALSE );
	}

	media = (PTR)exec->GetInterface ( (PTR)request->io_Device, PCI_AUDIO_MEDIA_INTERFACE, USB2_MEDIA_INTERFACE_VERSION, NULL );

	registered = FALSE;

	if ( media )
	{
		base->AudioControl = (PTR)exec->GetInterface ( (PTR)request->io_Device, USB2_AUDIO_CONTROL_INTERFACE,
													   USB2_AUDIO_CONTROL_INTERFACE_VERSION, NULL );

		registered = media->RegisterBackend ( (PTR)base );

		exec->DropInterface ( (PTR)media );
	}

	if ( ! registered )
	{
		if ( base->AudioControl )
		{
			exec->DropInterface ( (PTR)base->AudioControl );
			base->AudioControl = NULL;
		}

		exec->CloseDevice ( request );
	}

	return ( registered );
}

// --

static void
ServiceWrites ( struct PCIAudioBase * base, struct TimeRequest * timer, struct MsgPort * port )
{
	struct ExecIFace * exec;

	U32	 signals;
	BOOL active;
	BOOL armed;
	BOOL failed;

	exec	= base->Exec;
	signals = ( 1UL << port->mp_SigBit ) | PCI_AUDIO_WAKE;
	armed	= FALSE;

	for ( ;; )
	{
		failed = FALSE;

		if ( ( armed ) && ( exec->GetMsg ( port ) ) )
		{
			armed  = FALSE;
			failed = timer->Request.io_Error != 0;
		}

		exec->ObtainSemaphore ( &base->Lock );

		if ( failed )
		{
			PCIAudio_Stop ( base, AUDIO_ERR_SHORT_WRITE );
		}
		else if ( base->Count )
		{
			PCIAudio_Poll ( base );
		}

		active = base->Count != 0;

		exec->ReleaseSemaphore ( &base->Lock );

		if ( ( active ) && ( ! armed ) )
		{
			timer->Request.io_Command = TR_ADDREQUEST;
			timer->Time.Seconds		  = 0;
			timer->Time.Microseconds  = PCI_AUDIO_POLL_US;
			armed					  = TRUE;

			exec->SendIO ( (PTR)timer );
		}

		// A queued write can wake the worker before the next DMA poll.
		exec->Wait ( signals );
	}
}

// --

static S32
Worker ( void )
{
	struct IORequest	   audioRequest;
	struct ExecIFace *	   exec;
	struct WorkerStartup * startup;
	struct PCIAudioBase *  base;
	struct MsgPort *	   port;
	struct TimeRequest *   timer;

	BOOL opened;

	exec = IExec;

	startup = exec->FindTask ( NULL )->tc_UserData;
	base	= startup->Base;
	timer	= NULL;
	opened	= FALSE;

	port = exec->AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( port )
	{
		timer = exec->AllocSysObjectTags ( ASOT_IOREQUEST, ASOIOR_Size, sizeof ( *timer ), ASOIOR_ReplyPort, port, TAG_END );
	}

	if ( timer )
	{
		opened = ! exec->OpenDevice ( TIMERNAME, UNIT_MICROHZ, (PTR)timer, 0 );
	}

	if ( opened )
	{
		base->Timer = (PTR)exec->GetInterface ( (PTR)timer->Request.io_Device, "main", 1, NULL );
	}

	if ( ( opened ) && ( base->Timer ) )
	{
		base->Worker = exec->FindTask ( NULL );

		startup->Ready = Publish ( base, &audioRequest );

		if ( startup->Ready )
		{
			exec->ReplyMsg ( &startup->Message );

			ServiceWrites ( base, timer, port );

			if ( base->AudioControl )
			{
				exec->DropInterface ( (PTR)base->AudioControl );
				base->AudioControl = NULL;
			}

			exec->CloseDevice ( &audioRequest );
		}

		exec->DropInterface ( (PTR)base->Timer );
	}

	if ( opened )
	{
		exec->CloseDevice ( (PTR)timer );
	}

	if ( timer )
	{
		exec->FreeSysObject ( ASOT_IOREQUEST, timer );
	}

	if ( port )
	{
		exec->FreeSysObject ( ASOT_PORT, port );
	}

	// Keep the failed library mapped until this process has returned to DOS.
	exec->Forbid ();

	exec->ReplyMsg ( &startup->Message );

	return ( RETURN_FAIL );
}

// --

BOOL
PCIAudio_StartWorker ( struct PCIAudioBase * base, struct DOSIFace * dos )
{
	struct WorkerStartup startup;
	struct MsgPort *	 reply;
	struct ExecIFace *	 exec;

	exec = base->Exec;

	reply = exec->AllocSysObjectTags ( ASOT_PORT, TAG_END );

	if ( ! reply )
	{
		return ( FALSE );
	}

	startup						 = (struct WorkerStartup){ 0 };
	startup.Message.mn_ReplyPort = reply;
	startup.Base				 = base;

	if ( dos->CreateNewProcTags (	   //
			 NP_Entry, Worker,		   //
			 NP_Name, PCI_AUDIO_TITLE, //
			 NP_UserData, &startup,	   //
			 NP_Child, FALSE,		   //
			 NP_Input, 0,			   //
			 NP_Output, 0,			   //
			 NP_CurrentDir, 0,		   //
			 NP_ProgramDir, 0,		   //
			 NP_CopyVars, FALSE,	   //
			 TAG_END ) )
	{
		exec->WaitPort ( reply );

		exec->GetMsg ( reply );
	}

	exec->FreeSysObject ( ASOT_PORT, reply );

	return ( startup.Ready );
}

// --
