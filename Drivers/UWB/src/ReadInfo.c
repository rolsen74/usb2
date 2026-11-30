
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/UWB.h"

// --

void
UWB_Read_Info( struct UWBController *controller )
{
	// General DEV_ADDR, context 1, read the EUI-48 address.
	static const U8 addressQuery[] = { 0, UWB_DEV_ADDR, 0, 1, 2, 0, 0, 0, 0, 0, 0 };
	static const U8 ieQuery[] = { 0, UWB_GET_IE, 0, 2 };

	U8 addressCommand[sizeof( addressQuery )];
	U8 ieCommand[sizeof( ieQuery )];
	const U8 *reply;
	S32 length;
	U16 ieLength;

	reply = controller->Events->Buffers[0];

	IExec->CopyMem( addressQuery, addressCommand, sizeof( addressCommand ) );

	length = UWB_Exchange( controller, addressCommand, sizeof( addressCommand ) );

	if ( ( length >= 11 ) && ( ! reply[10] ) )
	{
		IExec->CopyMem( reply + 4, controller->Info.Address, sizeof( controller->Info.Address ) );

		controller->Info.Flags |= USB2_UWB_HAS_ADDRESS;
	}

	IExec->CopyMem( ieQuery, ieCommand, sizeof( ieCommand ) );

	length = UWB_Exchange( controller, ieCommand, sizeof( ieCommand ) );

	if ( length >= 6 )
	{
		ieLength = reply[4] | ( (U16) reply[5] << 8 );

		if ( ieLength <= length - 6 )
		{
			controller->Info.InformationBytes = ieLength;
			controller->Info.Flags |= USB2_UWB_HAS_IES;
		}
	}
}

// --
