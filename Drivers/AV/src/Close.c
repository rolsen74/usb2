
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/AV.h"

// --

void
AV_Close( struct AVFunction *av )
{
	struct USB2IFace *usb;

	usb = av->USB;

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
		usb->USB2_Ifc_SetAlt( av->Registration, av->Interface, 0 );

		av->Active = FALSE;
	}

	av->ReceiveOffset = 0;
	av->ReceiveSize = 0;
}

// --
