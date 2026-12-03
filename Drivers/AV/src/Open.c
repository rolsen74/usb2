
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
AV_Open( struct AVFunction *av )
{
	struct USB2IFace *usb;

	usb = av->USB;

	if ( av->RecoveryFailed )
	{
		return ( FALSE );
	}

	if ( ! usb->USB2_Ifc_SetAlt( av->Registration, av->Interface, 1 ) )
	{
		return ( FALSE );
	}

	av->Active = TRUE;

	av->In = usb->USB2_EPRes_ObtainTags( av->Registration, USB2Tag_EPRes_InterfaceNr, av->Info.InterfaceNumber,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_AllowShortPackets, TRUE, USB2Tag_EPRes_BufferSize, AV_BUFFER_SIZE, TAG_END );

	av->Out = usb->USB2_EPRes_ObtainTags( av->Registration, USB2Tag_EPRes_InterfaceNr, av->Info.InterfaceNumber,
		USB2Tag_EPRes_EPType, EPATT_Type_Bulk, USB2Tag_EPRes_EPDirection, EPADR_Dir_Out,
		USB2Tag_EPRes_BufferSize, AV_BUFFER_SIZE, TAG_END );

	if ( ( ! av->In ) || ( ! av->Out ) || ( av->In->BufferSize < AV_BUFFER_SIZE ) ||
		( av->Out->BufferSize < AV_BUFFER_SIZE ) || ( ! av->In->EndPointMax ) ||
		( av->Out->EndPointMax <= AV_ALIGNMENT ) || ( AV_BUFFER_SIZE % av->In->EndPointMax ) ||
		( AV_BUFFER_SIZE % av->Out->EndPointMax ) )
	{
		AV_Close( av );

		return ( FALSE );
	}

	return ( TRUE );
}

// --
