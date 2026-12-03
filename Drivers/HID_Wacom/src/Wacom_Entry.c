
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "inc/Wacom.h"

// --

U32
Wacom_Entry( struct USB2DriverIFace *Self __attribute__((unused)), struct USB2_DriverMessage *msg )
{
	struct WacomTablet tablet;

	U32 result;

	if ( ! Wacom_Probe( msg ) )
	{
		return ( FALSE );
	}

	tablet.USB = msg->IUSB2;
	tablet.Registration = NULL;
	tablet.Interrupt = NULL;
	tablet.InputPort = NULL;
	tablet.Input = NULL;
	tablet.InputIFace = NULL;
	tablet.InterfaceID = msg->Interface->IFC_ID;
	tablet.StackButtons = FALSE;
	tablet.Buttons = 0;
	result = FALSE;

	tablet.InputPort = IExec->AllocSysObjectTags( ASOT_PORT, TAG_END );

	if ( ! tablet.InputPort )
	{
		goto bailout;
	}

	tablet.Input = IExec->AllocSysObjectTags( ASOT_IOREQUEST,
		ASOIOR_Size, sizeof( *tablet.Input ), ASOIOR_ReplyPort, tablet.InputPort, TAG_END );

	if ( ! tablet.Input )
	{
		goto bailout;
	}

	if ( IExec->OpenDevice( INPUTNAME, 0, (PTR) tablet.Input, 0 ) )
	{
		tablet.Input->io_Device = NULL;

		goto bailout;
	}

	tablet.InputIFace = (PTR) IExec->GetInterface( (PTR) tablet.Input->io_Device, "main", 1, NULL );

	if ( ! tablet.InputIFace )
	{
		goto bailout;
	}

	tablet.Registration = tablet.USB->USB2_Reg_RegisterTags( USB2Tag_Reg_DriverMessage, msg,
		USB2Tag_Reg_Title, "QEMU Wacom PenPartner", TAG_END );

	if ( ! tablet.Registration )
	{
		goto bailout;
	}

	tablet.Interrupt = tablet.USB->USB2_EPRes_ObtainTags( tablet.Registration,
		USB2Tag_EPRes_InterfaceNr, 0, USB2Tag_EPRes_EPDirection, EPADR_Dir_In,
		USB2Tag_EPRes_EPType, EPATT_Type_Interrupt, USB2Tag_EPRes_AllowShortPackets, TRUE,
		USB2Tag_EPRes_BufferSize, USB2Val_BufferSize_MaxPacketSize, TAG_END );

	if ( ( ! tablet.Interrupt ) || ( tablet.Interrupt->BufferSize < WACOM_REPORT_SIZE ) ||
		( ! Wacom_Init( &tablet ) ) )
	{
		goto bailout;
	}

	Wacom_Run( &tablet );

	Wacom_Buttons( &tablet, 0 );

	result = TRUE;

bailout:
	if ( tablet.Registration )
	{
		tablet.USB->USB2_Reg_Unregister( tablet.Registration );
	}

	if ( tablet.InputIFace )
	{
		IExec->DropInterface( (PTR) tablet.InputIFace );
	}

	if ( tablet.Input )
	{
		if ( tablet.Input->io_Device )
		{
			IExec->CloseDevice( (PTR) tablet.Input );
		}

		IExec->FreeSysObject( ASOT_IOREQUEST, tablet.Input );
	}

	if ( tablet.InputPort )
	{
		IExec->FreeSysObject( ASOT_PORT, tablet.InputPort );
	}

	return ( result );
}

// --
