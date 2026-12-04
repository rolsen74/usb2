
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

	struct UWBRequest command;

	U8 reply[11];
	U16 ieLength;

	command.Input = addressQuery;
	command.Output = reply;
	command.Capacity = sizeof( reply );
	command.Length = sizeof( addressQuery );
	command.Actual = 0;
	command.Timeout = UWB_TRANSFER_TIMEOUT;

	UWB_Exchange( controller, &command );

	if ( ( command.Result == USB2_UWB_OK ) && ( command.Actual == 11 ) && ( ! reply[10] ) )
	{
		IExec->CopyMem( reply + 4, controller->Info.Address, sizeof( controller->Info.Address ) );

		controller->Info.Flags |= USB2_UWB_HAS_ADDRESS;
	}

	command.Input = ieQuery;
	command.Length = sizeof( ieQuery );
	command.Actual = 0;

	UWB_Exchange( controller, &command );

	if ( ( ( command.Result == USB2_UWB_OK ) || ( command.Result == USB2_UWB_SHORT_BUFFER ) ) && ( command.Actual >= 6 ) )
	{
		ieLength = command.Actual - 6;
		controller->Info.InformationBytes = ieLength;
		controller->Info.Flags |= USB2_UWB_HAS_IES;
	}
}

// --
