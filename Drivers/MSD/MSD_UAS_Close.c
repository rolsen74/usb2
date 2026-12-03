
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "MSD.h"

// --

#ifdef MSD_UAS

SEC_CODE void
MSD_UAS_Close( struct USBBase *usbbase, struct MSDDevice *msddev )
{
	struct USB2_EPResource **pipes[4];

	U32 index;

	pipes[0] = &msddev->msddev_UASCommand;
	pipes[1] = &msddev->msddev_UASStatus;
	pipes[2] = &msddev->msddev_Res_Bulk_In;
	pipes[3] = &msddev->msddev_Res_Bulk_Out;

	for ( index = 0; index < 4; index++ )
	{
		if ( *pipes[index] )
		{
			ENDPOINTRES_RELEASE( *pipes[index] );

			*pipes[index] = NULL;
		}
	}
}

#endif

// --
