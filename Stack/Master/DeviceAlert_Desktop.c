
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"
#include "Master.h"

// --

SEC_CODE void
Master_Show_Device_Alert ( struct USBBase * usbbase, const struct DeviceAlert * alert )
{
	struct USB2DesktopAlert * message;
	struct ExecIFace *		  IExec;
	struct DOSIFace *		  IDOS;
	struct MsgPort *		  port;
	struct Node *			  node;

	BPTR segment;
	U32	 count;

	IExec = usbbase->usb_IExec;
	IDOS  = usbbase->usb_IDOS;

	message = IExec->AllocSysObjectTags ( ASOT_MESSAGE, ASOMSG_Size, sizeof ( *message ), TAG_END );

	if ( ! message )
	{
		return;
	}

	IExec->CopyMem ( alert, &message->Alert, sizeof ( *alert ) );

	// The passive port remains safe even if a desktop call stalls.
	IExec->Forbid ();

	port = IExec->FindPort ( USB2_DESKTOP_ALERT_PORT );

	if ( port )
	{
		count = 0;

		for ( node = port->mp_MsgList.lh_Head; ( node->ln_Succ ) && ( count < USB2_DESKTOP_ALERT_CAPACITY );
			  node = node->ln_Succ )
		{
			count++;
		}

		if ( count < USB2_DESKTOP_ALERT_CAPACITY )
		{
			IExec->PutMsg ( port, &message->Message );

			message = NULL;
		}
	}

	IExec->Permit ();

	if ( port )
	{
		if ( message )
		{
			IExec->FreeSysObject ( ASOT_MESSAGE, message );
		}

		return;
	}

	segment = IDOS->LoadSeg ( USB2_DESKTOP_ALERT_PROGRAM );

	if ( ! segment )
	{
		IExec->DebugPrintF ( "USB2 Notify: could not load %s.\n", USB2_DESKTOP_ALERT_PROGRAM );

		IExec->FreeSysObject ( ASOT_MESSAGE, message );

		return;
	}

	port = IExec->AllocSysObjectTags (		   //
		ASOT_PORT,							   //
		ASOPORT_AllocSig, FALSE,			   //
		ASOPORT_CopyName, TRUE,				   //
		ASOPORT_Action, PA_IGNORE,			   //
		ASOPORT_Public, FALSE,				   //
		ASOPORT_Name, USB2_DESKTOP_ALERT_PORT, //
		TAG_END								   //
	);

	if ( port )
	{
		// AddPort initializes the message list, so queue the first alert afterwards.
		IExec->AddPort ( port );

		IExec->PutMsg ( port, &message->Message );

		// DOS owns the executable after launch. The child owns the port and its messages.
		if ( IDOS->CreateNewProcTags (							 //
				 NP_Cli, TRUE,									 //
				 NP_Name, "USB2 Notifications",					 //
				 NP_Child, FALSE,								 //
				 NP_Seglist, segment,							 //
				 NP_FreeSeglist, TRUE,							 //
				 NP_UserData, port,								 //
				 NP_Arguments, USB2_DESKTOP_ALERT_ARGUMENT "\n", //
				 NP_WindowPtr, (PTR)-1,							 //
				 NP_StackSize, 32768,							 //
				 TAG_END ) )
		{
			return;
		}

		IExec->RemPort ( port );

		while ( ( message = (PTR)IExec->GetMsg ( port ) ) )
		{
			IExec->FreeSysObject ( ASOT_MESSAGE, message );
		}

		IExec->FreeSysObject ( ASOT_PORT, port );
	}
	else
	{
		IExec->FreeSysObject ( ASOT_MESSAGE, message );
	}

	IDOS->UnLoadSeg ( segment );

	IExec->DebugPrintF ( "USB2 Notify: could not start the desktop helper.\n" );
}

// --
