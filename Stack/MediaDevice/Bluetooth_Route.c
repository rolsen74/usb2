
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "MediaBluetooth.h"

// --

SEC_CODE struct Bluetooth2IFace *
MediaBluetooth_Interface ( struct USB2MediaDevice * base, struct IORequest * io )
{
	struct Bluetooth2IFace * bt;
	struct USBBase *		 usbbase;

	usbbase = base->USB;

	MEM_SET ( io, 0, sizeof ( *io ) );

	io->io_Message.mn_Length = sizeof ( *io );

	if ( base->IExec->OpenDevice ( BLUETOOTH2_NAME, 0, io, 0 ) )
	{
		return ( NULL );
	}

	bt = (PTR)base->IExec->GetInterface ( (PTR)io->io_Device, BLUETOOTH2_INTERFACE, BLUETOOTH2_INTERFACE_VERSION, NULL );

	if ( ! bt )
	{
		base->IExec->CloseDevice ( io );
	}

	return ( bt );
}

// --

SEC_CODE void
MediaBluetooth_Release ( struct USB2MediaDevice * base, struct Bluetooth2IFace * bt, struct IORequest * io )
{
	base->IExec->DropInterface ( (PTR)bt );

	base->IExec->CloseDevice ( io );
}

// --

SEC_CODE BOOL
MediaBluetooth_Adapter ( struct USB2MediaDevice * base, struct Bluetooth2IFace * bt, const U8 * address, U32 * unit,
						 BOOL * busy )
{
	struct BT2PrefsAdapter * entries;

	U32	 capacity;
	U32	 count;
	U32	 index;
	U32	 byte;
	BOOL found;

	capacity = bt->prefs_Adapters ( NULL, 0 );

	if ( ( ! capacity ) || ( capacity > UINT32_MAX / sizeof ( *entries ) ) )
	{
		return ( FALSE );
	}

	entries = base->IExec->AllocVecTags ( capacity * sizeof ( *entries ), TAG_END );

	if ( ! entries )
	{
		return ( FALSE );
	}

	count = bt->prefs_Adapters ( entries, capacity );

	found = FALSE;

	for ( index = 0; index < MIN ( count, capacity ); index++ )
	{
		if ( ! entries[index].Ready )
		{
			continue;
		}

		for ( byte = 0; ( byte < 6 ) && ( address[byte] == entries[index].Address[byte] ); byte++ )
		{
		}

		if ( byte == 6 )
		{
			*unit = entries[index].Unit;
			*busy = entries[index].Busy;
			found = TRUE;
			break;
		}
	}

	base->IExec->FreeVec ( entries );

	return ( found );
}

// --

SEC_CODE BOOL
MediaBluetooth_Route ( struct USB2MediaDevice * base, struct BT2AudioOutput * route, BOOL * busy )
{
	struct Bluetooth2IFace *	  bt;
	struct IORequest			  io;
	struct Bluetooth2AudioIFace * audio;

	BOOL found;
	U32	 unit;

	bt = MediaBluetooth_Interface ( base, &io );

	if ( ! bt )
	{
		return ( FALSE );
	}

	audio = (PTR)base->IExec->GetInterface ( (PTR)io.io_Device, BLUETOOTH2_AUDIO_INTERFACE, BLUETOOTH2_AUDIO_VERSION, NULL );

	found = FALSE;

	if ( audio )
	{
		found = ( bt->control_AudioOutput ( route, FALSE ) == BT_HCI_OK ) && ( route->Selected )
				&& ( MediaBluetooth_Adapter ( base, bt, route->Local, &unit, busy ) );

		base->IExec->DropInterface ( (PTR)audio );
	}

	MediaBluetooth_Release ( base, bt, &io );

	return ( found );
}

// --
