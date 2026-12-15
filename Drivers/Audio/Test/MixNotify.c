
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MixTest.h"
#include <interfaces/usb2.h>

// --

void
Mix_StartUSBWatch( struct MixServer *server )
{
	server->USBEvents = AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! server->USBEvents )
	{
		return;
	}

	server->USBRequest.io_Message.mn_Length = sizeof( server->USBRequest );
	server->USBRequest.io_Message.mn_ReplyPort = server->USBEvents;

	if ( OpenDevice( "usb2.device", 0, & server->USBRequest, 0 ) )
	{
		server->USBRequest.io_Device = NULL;

		Mix_StopUSBWatch( server );

		return;
	}

	server->USBInterface = (PTR) GetInterface( (PTR) server->USBRequest.io_Device, "main", 1, NULL );

	if ( server->USBInterface )
	{
		server->USBSubscription = server->USBInterface->USB2_Notify_Add( USBNT_Function, server->USBEvents );
	}

	if ( ! server->USBSubscription )
	{
		Mix_StopUSBWatch( server );
	}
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

	if ( ( changed ) && ( server->Tick - server->LastScan < MIX_SCAN_TICKS - 1U ) )
	{
		// Give the USB class time to publish its endpoints before the scan.
		server->LastScan = server->Tick - ( MIX_SCAN_TICKS - 1U );
	}
}

// --

void
Mix_StopUSBWatch( struct MixServer *server )
{
	struct Message *message;

	if ( server->USBSubscription )
	{
		server->USBInterface->USB2_Notify_Remove( server->USBSubscription );

		server->USBSubscription = NULL;
	}

	if ( server->USBEvents )
	{
		while( ( message = GetMsg( server->USBEvents ) ) )
		{
			ReplyMsg( message );
		}
	}

	if ( server->USBInterface )
	{
		DropInterface( (PTR) server->USBInterface );

		server->USBInterface = NULL;
	}

	if ( server->USBRequest.io_Device )
	{
		CloseDevice( & server->USBRequest );

		server->USBRequest.io_Device = NULL;
	}

	if ( server->USBEvents )
	{
		FreeSysObject( ASOT_PORT, server->USBEvents );

		server->USBEvents = NULL;
	}
}

// --
