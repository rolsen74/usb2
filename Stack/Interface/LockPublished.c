
/*
**      -+- Universal serial bus -+-
** Copyright (c) 2012-2026 by Rene W. Olsen
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

#include "usb2_all.h"

// --

SEC_CODE struct USB2_InterfaceHeader *
Interface_LockPublished ( struct USBBase * usbbase, const struct USB2_Interface * ifc, const USB2_ID * id )
{
	struct USB2_InterfaceHeader * ih;
	struct USB2_InterfaceHeader * found;
	struct USB2_InterfaceGroup *  ig;
	struct USB2_ConfigNode *	  config;
	struct RealFunctionNode *	  fn;
	struct USB2_Node *			  node;

	found = NULL;

	SEMAPHORE_OBTAIN ( &usbbase->usb_Fkt_Semaphore );

	SEMAPHORE_OBTAIN ( &usbbase->usb_LockSemaphore );

	for ( node = usbbase->usb_Fkt_Header.uh_Head; ( node ) && ( ! found ); node = Node_Next ( node ) )
	{
		fn	   = node->un_Data;
		config = ( fn ) ? fn->fkt_Config_Active : NULL;

		if ( ( ! config ) || ( ! fn->fkt_Initialized ) || ( fn->fkt_Detach ) || ( fn->fkt_FreeMe ) )
		{
			continue;
		}

		for ( ig = config->cfg_InterfaceGroups.uh_Head; ( ig ) && ( ! found ); ig = Node_Next ( ig ) )
		{
			for ( ih = ig->ig_Group.uh_Head; ih; ih = Node_Next ( ih ) )
			{
				if ( ( ( &ih->ih_Public == ifc ) || ( ( id ) && ( ih->ih_NotifyID == *id ) ) )
					 && ( INTERFACE_LOCKHEADER ( ih ) == LSTAT_Okay ) )
				{
					found = ih;
					break;
				}
			}
		}
	}

	SEMAPHORE_RELEASE ( &usbbase->usb_LockSemaphore );

	SEMAPHORE_RELEASE ( &usbbase->usb_Fkt_Semaphore );

	return ( found );
}

// --
