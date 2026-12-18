
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaDevice.h"
#include "Drivers/Audio/Test/MixTest.h"

// --

struct AudioMixerStartup
{
	struct USB2MediaDevice * Base;
	struct AudioMixerStart	 Options;
	BOOL					 LoadSaved;
};

// The mixer engine uses these interfaces for its resident process and I/O workers.
SEC_RWDATA struct ExecIFace * MediaMixerExec;
SEC_RWDATA struct DOSIFace *  MediaMixerDOS;
SEC_RWDATA struct Interface * INewlib;

// --

static SEC_CODE LONG
MediaAudio_MixerProcess ( void )
{
	struct AudioMixerStartup * startup;
	struct USB2MediaDevice *   base;
	struct ExecIFace *		   IExec;
	struct Library *		   library;
	struct MixConfig *		   config;

	char * ids[MIX_OUTPUTS];
	U32	   index;
	S32	   result;
	BOOL   valid;

	IExec	= USB2_GetExecIFace ();
	startup = IExec->FindTask ( NULL )->tc_UserData;
	base	= startup->Base;
	result	= RETURN_FAIL;
	config	= NULL;

	library = IExec->OpenLibrary ( "newlib.library", 52 );

	if ( library )
	{
		INewlib = IExec->GetInterface ( library, "main", 1, NULL );
	}

	if ( INewlib )
	{
		config = IExec->AllocVecTags ( sizeof ( *config ), TAG_END );
	}

	if ( config )
	{
		valid = ( startup->LoadSaved ) && ( Mix_LoadConfig ( config ) );

		if ( ! valid )
		{
			for ( index = 0; index < startup->Options.OutputCount; index++ )
			{
				ids[index] = startup->Options.OutputID[index];
			}

			valid = Mix_InitConfig ( config, startup->Options.OutputCount, ids );
		}

		if ( valid )
		{
			result = Mix_Serve ( config );
		}

		IExec->FreeVec ( config );
	}

	if ( INewlib )
	{
		IExec->DropInterface ( INewlib );

		INewlib = NULL;
	}

	if ( library )
	{
		IExec->CloseLibrary ( library );
	}

	if ( result != RETURN_OK )
	{
		IExec->DebugPrintF ( "USB2 Audio: playback mixer exited with error %ld.\n", result );
	}

	IExec->FreeVec ( startup );

	IExec->ObtainSemaphore ( &base->Lock );

	base->MixerRunning = FALSE;

	IExec->ReleaseSemaphore ( &base->Lock );

	return ( result );
}

// --

SEC_CODE void
MediaAudio_StartMixer ( struct USB2MediaDevice * base, struct IOStdReq * request )
{
	struct AudioMixerStartup *	   startup;
	const struct AudioMixerStart * options;
	struct ExecIFace *			   IExec;
	struct DOSIFace *			   IDOS;
	struct Process *			   process;
	struct Task *				   task;
	BOOL						   online;

	U32 index;
	U32 length;

	IExec			   = base->IExec;
	IDOS			   = base->USB->usb_IDOS;
	options			   = request->io_Data;
	request->io_Actual = 0;
	request->io_Error  = IOERR_BADLENGTH;

	if ( ( ( options ) && ( request->io_Length != sizeof ( *options ) ) ) || ( ( ! options ) && ( request->io_Length ) ) )
	{
		return;
	}

	if ( options )
	{
		if ( options->OutputCount > AUDIO_MIXER_MAX_OUTPUTS )
		{
			return;
		}

		for ( index = 0; index < options->OutputCount; index++ )
		{
			length = 0;

			while ( ( length < AUDIO_ENDPOINT_ID_SIZE ) && ( options->OutputID[index][length] ) )
			{
				length++;
			}

			if ( ( ! length ) || ( length == AUDIO_ENDPOINT_ID_SIZE ) )
			{
				return;
			}
		}
	}

	task = IExec->FindTask ( NULL );

	request->io_Error = IOERR_OPENFAIL;

	if ( ( ! IDOS ) || ( task->tc_Node.ln_Type != NT_PROCESS ) )
	{
		return;
	}

	IExec->ObtainSemaphore ( &base->Lock );

	IExec->Forbid ();

	online = IExec->FindPort ( MIX_PORT ) != NULL;

	IExec->Permit ();

	if ( ( base->MixerRunning ) || ( online ) )
	{
		request->io_Error = ( options ) ? IOERR_UNITBUSY : 0;

		IExec->ReleaseSemaphore ( &base->Lock );

		return;
	}

	startup = IExec->AllocVecTags ( sizeof ( *startup ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! startup )
	{
		IExec->ReleaseSemaphore ( &base->Lock );

		return;
	}

	startup->Base	   = base;
	startup->LoadSaved = ! options;

	if ( options )
	{
		IExec->CopyMem ( options, &startup->Options, sizeof ( *options ) );
	}

	MediaMixerExec	   = IExec;
	MediaMixerDOS	   = IDOS;
	base->MixerRunning = TRUE;

	IExec->ReleaseSemaphore ( &base->Lock );

	process = IDOS->CreateNewProcTags (	   //
		NP_Name, "USB2 Audio Mixer",	   //
		NP_Child, FALSE,				   // Don't set too true
		NP_StackSize, 1024 * 32,		   //
		NP_Input, 0,					   //
		NP_Output, 0,					   //
		NP_CurrentDir, 0,				   //
		NP_ProgramDir, 0,				   //
		NP_CopyVars, FALSE,				   //
		NP_Entry, MediaAudio_MixerProcess, //
		NP_UserData, startup,			   //
		TAG_END							   //
	);

	if ( process )
	{
		request->io_Actual = request->io_Length;
		request->io_Error  = 0;
	}
	else
	{
		IExec->FreeVec ( startup );

		IExec->ObtainSemaphore ( &base->Lock );

		base->MixerRunning = FALSE;

		IExec->ReleaseSemaphore ( &base->Lock );
	}
}

// --

SEC_CODE void
MediaAudio_BootMixer ( struct USBBase * usbbase )
{
	struct USB2MediaDevice * base;
	struct IOStdReq			 request;

	base = usbbase->usb_AudioDevice;

	if ( base )
	{
		request.io_Data	  = NULL;
		request.io_Length = 0;

		MediaAudio_StartMixer ( base, &request );
	}
}
