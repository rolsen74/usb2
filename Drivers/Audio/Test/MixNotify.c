
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MixTest.h"
#include <interfaces/usb2media.h>

// --

void
Mix_StartUSBWatch( struct MixServer *server )
{
	server->USBEvents = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! server->USBEvents )
	{
		return;
	}

	server->AudioRequest.io_Message.mn_Length = sizeof( server->AudioRequest );
	server->AudioRequest.io_Message.mn_ReplyPort = server->USBEvents;

	if ( OpenDevice( AUDIO_DEVICE_NAME, USB2_MEDIA_QUERY_UNIT, & server->AudioRequest, 0 ) )
	{
		server->AudioRequest.io_Device = NULL;

		Mix_StopUSBWatch( server );

		return;
	}

	server->AudioControl = (PTR) GetInterface( (PTR) server->AudioRequest.io_Device, USB2_MEDIA_INTERFACE, USB2_MEDIA_INTERFACE_VERSION, NULL );

	if ( ( server->AudioControl ) && ( server->AudioControl->Data.PositiveSize < sizeof( *server->AudioControl ) ) )
	{
		DropInterface( (PTR) server->AudioControl );

		server->AudioControl = NULL;
	}

	if ( ( server->AudioControl ) && ( server->Discover ) )
	{
		server->USBSubscription = server->AudioControl->AddUSBNotify( server->USBEvents );
	}

	if ( ! server->AudioControl )
	{
		Mix_StopUSBWatch( server );
	}
}

// --

void
Mix_ReadSpeaker( struct MixServer *server )
{
	U32 level;

	if ( ( server->AudioControl ) &&
		( server->AudioControl->GetAudioAttr( 0, USB2Tag_Attr_AHIPlaybackControl, &level, sizeof( level ) ) == sizeof( level ) ) )
	{
		server->Master = level & ~USB2_AHI_PLAYBACK_MUTED;
		server->MasterMuted = !! ( level & USB2_AHI_PLAYBACK_MUTED );
	}
}

// --

BOOL
Mix_SetSpeaker( struct MixServer *server, U32 operation, U32 value )
{
	struct USB2_AHIPlaybackControl control;

	U32 level;

	if ( ( server->AudioControl ) &&
		( server->AudioControl->GetAudioAttr( 0, USB2Tag_Attr_AHIPlaybackControl, &level, sizeof( level ) ) == sizeof( level ) ) )
	{
		control.Expected = level;
		control.Save = operation == MIX_SAVE_MASTER;
		control.Level = level;

		if ( operation == MIX_MASTER )
		{
			control.Level = ( level & USB2_AHI_PLAYBACK_MUTED ) | value;
		}
		else if ( operation == MIX_MASTER_MUTE )
		{
			control.Level = ( level & ~USB2_AHI_PLAYBACK_MUTED ) | ( value ? USB2_AHI_PLAYBACK_MUTED : 0 );
		}

		if ( server->AudioControl->SetAudioAttr( 0, USB2Tag_Attr_AHIPlaybackControl, &control, sizeof( control ) ) != sizeof( control ) )
		{
			return ( FALSE );
		}

		Mix_ReadSpeaker( server );

		return ( TRUE );
	}

	if ( operation == MIX_MASTER )
	{
		server->Master = value;
	}
	else if ( operation == MIX_MASTER_MUTE )
	{
		server->MasterMuted = value != 0;
	}

	return ( TRUE );
}

// --

void
Mix_CollectUSBEvents( struct MixServer *server )
{
	struct USB2_NotifyMessage *message;

	U32 count;
	BOOL changed;

	count = 0;
	changed = FALSE;

	while( ( message = (PTR) GetMsg( server->USBEvents ) ) )
	{
		if ( ( message->nm_Message.mn_Length >= sizeof( *message ) ) &&
			( message->nm_Type == USBNT_Function ) &&
			( ( message->nm_Command == USBNC_Adding ) || ( message->nm_Command == USBNC_Removing ) ||
			  ( message->nm_Command == USBNC_Detached ) ) )
		{
			changed = TRUE;
		}

		ReplyMsg( & message->nm_Message );

		if ( ++count == 16 )
		{
			Signal( server->USBEvents->mp_SigTask, 1UL << server->USBEvents->mp_SigBit );

			break;
		}
	}

	if ( ( changed ) && ( ! server->ScanOnUSBChange ) )
	{
		server->ScanOnUSBChange = TRUE;
		server->USBChangeTick = server->Tick;
	}
}

// --

void
Mix_StopUSBWatch( struct MixServer *server )
{
	struct Message *message;

	if ( server->USBSubscription )
	{
		if ( server->AudioControl )
		{
			server->AudioControl->RemoveUSBNotify( server->USBSubscription );
		}

		server->USBSubscription = NULL;
	}

	if ( server->USBEvents )
	{
		while( ( message = GetMsg( server->USBEvents ) ) )
		{
			ReplyMsg( message );
		}
	}

	if ( server->AudioControl )
	{
		DropInterface( (PTR) server->AudioControl );

		server->AudioControl = NULL;
	}

	if ( server->AudioRequest.io_Device )
	{
		CloseDevice( & server->AudioRequest );

		server->AudioRequest.io_Device = NULL;
	}

	if ( server->USBEvents )
	{
		FreeSysObject( ASOT_PORT, server->USBEvents );

		server->USBEvents = NULL;
	}
}

// --
