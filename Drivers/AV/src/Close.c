
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

S32
AV_Close( struct AVFunction *av )
{
	struct USB2IFace *usb;

	usb = av->USB;

	AV_ResetReceive( av );

	AV_ClearEvents( av );

	av->ControlFault = FALSE;

	if ( av->In )
	{
		usb->USB2_EPRes_Release( av->In );

		av->In = NULL;
	}

	if ( av->Out )
	{
		usb->USB2_EPRes_Release( av->Out );

		av->Out = NULL;
	}

	if ( av->Active )
	{
		if ( ( ! av->Detached ) && ( ! usb->USB2_Ifc_SetAlt( av->Registration, av->Interface, 0 ) ) )
		{
			av->RecoveryFailed = TRUE;
		}

		av->Active = FALSE;
	}

	return ( ! av->RecoveryFailed );
}

// --
