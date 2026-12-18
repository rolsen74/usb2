
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"
#include <dos/dostags.h>

// --

SEC_CODE BOOL
MediaBluetooth_Matches ( struct IORequest * io, U32 unit )
{
	struct AudioEndpointRequest * request;

	const char id[] = AUDIO_BLUETOOTH_ID;
	U32		   index;

	if ( unit == AUDIO_UNIT_BLUETOOTH )
	{
		return ( TRUE );
	}

	if ( ( unit != AUDIO_UNIT_ENDPOINT ) || ( io->io_Message.mn_Length < sizeof ( *request ) ) )
	{
		return ( FALSE );
	}

	request = (PTR)io;

	if ( ( request->Version != AUDIO_ENDPOINT_VERSION ) || ( request->Direction != AUDIO_ENDPOINT_OUTPUT ) )
	{
		return ( FALSE );
	}

	for ( index = 0; index < sizeof ( id ); index++ )
	{
		if ( id[index] != request->ID[index] )
		{
			return ( FALSE );
		}
	}

	return ( TRUE );
}

// --

SEC_CODE void
MediaBluetooth_Open ( struct USB2MediaDevice * base, struct IORequest * request )
{
	struct MediaBluetooth * stream;
	struct ExecIFace *		IExec;
	struct DOSIFace *		IDOS;
	struct BT2AudioOutput	route;

	BOOL busy;

	IExec = base->IExec;
	IDOS  = base->USB->usb_IDOS;

	if ( ! IDOS )
	{
		return;
	}

	if ( ! MediaBluetooth_Route ( base, &route, &busy ) )
	{
		return;
	}

	if ( busy )
	{
		request->io_Error = IOERR_UNITBUSY;

		return;
	}

	stream = IExec->AllocVecTags ( sizeof ( *stream ), AVT_ClearWithValue, 0, TAG_END );

	if ( ! stream )
	{
		return;
	}

	stream->Base  = base;
	stream->Route = route;
	stream->Rate  = MEDIA_BT_RATE;

	IExec->ObtainSemaphore ( &base->Lock );

	if ( base->Bluetooth )
	{
		IExec->ReleaseSemaphore ( &base->Lock );

		IExec->FreeVec ( stream );

		request->io_Error = IOERR_UNITBUSY;

		return;
	}

	base->Bluetooth = stream;

	IExec->ReleaseSemaphore ( &base->Lock );

	if ( ! IDOS->CreateNewProcTags (		  //
			 NP_Name, "USB2 Bluetooth audio", //
			 NP_Child, FALSE,				  //
			 NP_StackSize, 1024 * 32,		  //
			 NP_Input, 0,					  //
			 NP_Output, 0,					  //
			 NP_CurrentDir, 0,				  //
			 NP_ProgramDir, 0,				  //
			 NP_CopyVars, FALSE,			  //
			 NP_Entry, MediaBluetooth_Worker, //
			 NP_UserData, stream,			  //
			 TAG_END ) )
	{
		IExec->ObtainSemaphore ( &base->Lock );

		base->Bluetooth = NULL;

		IExec->ReleaseSemaphore ( &base->Lock );

		IExec->FreeVec ( stream );

		return;
	}

	request->io_Unit  = (PTR)&base->Bluetooth;
	request->io_Error = 0;
}

// --
